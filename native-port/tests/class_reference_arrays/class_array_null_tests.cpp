// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#define main preserved_array_graph_baseline_main
#include "baseline_array_graph.inc"
#undef main
#include "opensim/script/lsl_script_delegate.hpp"

namespace {
void verify_manifest(const std::filesystem::path &root, std::string_view expected) {
    check(framework::sha256_hex(read(root / "manifest.json")) == expected, "Frozen manifest changed");
    const auto manifest = network::parse_osd_json(read(root / "manifest.json"));
    check(!manifest.get("files").array.empty(), "Manifest inventory missing");
    for (const auto &file : manifest.get("files").array) {
        const std::filesystem::path relative = file.get("path").text;
        check(!relative.is_absolute() && relative.generic_string().find("..") == std::string::npos,
              "Unsafe manifest path");
        check(framework::sha256_hex(read(root / relative)) == file.get("sha256").text,
              "Published source, raw object or metadata changed: " + relative.string());
    }
}

std::vector<std::string> array_globals(const std::string &name) {
    if (name == "primitive_control")
        return {"values", "arrayAlias", "zero", "result", "calls", "after"};
    return {"values", "arrayAlias", "held", "alias", "missing", "result", "calls", "after"};
}

// Keep the frozen generic comparator unchanged. This additional traversal
// enforces the CLR null carrier required by these ordinary-class fixtures.
void exact_class_array_nulls(const LslValue &actual, const network::Value &expected, const std::string &where) {
    const auto type = expected.get("type").text;
    if (type == "null") {
        check(std::holds_alternative<LslNullObject>(actual),
              where + ": ordinary-class/Object cell null is not NullObject");
    } else if (type == "script_class") {
        const auto object = std::get<Class>(actual);
        check(bool(object), where + ": class reference missing");
        constexpr std::array<std::string_view, 11> lanes{"iarArrays",  "iarChars",     "iarFloats",     "iarIntegers",
                                                         "iarLists",   "iarObjects",   "iarRotations",  "iarStrings",
                                                         "iarVectors", "iarSDTClObjs", "iarSDTIntfObjs"};
        for (std::size_t lane = 0; lane < lanes.size(); ++lane) {
            const auto &items = expected.get("instance_fields").get(std::string(lanes[lane])).array;
            check(items.size() == object->instance_arrays[lane].size(), where + ": physical lane differs");
            for (std::size_t cell = 0; cell < items.size(); ++cell)
                exact_class_array_nulls(object->instance_arrays[lane][cell], items[cell],
                                        where + ".lane" + std::to_string(lane));
        }
    } else if (type == "clr_array") {
        const auto array = std::get<Array>(actual);
        const auto &items = expected.get("items").array;
        check(array && lsl_fixed_array_size(array) == items.size(), where + ": backing size differs");
        for (std::size_t cell = 0; cell < items.size(); ++cell)
            exact_class_array_nulls(lsl_fixed_array_get(array, cell), items[cell],
                                    where + "[" + std::to_string(cell) + "]");
    }
}

void class_array_state(LslInstance &vm, const network::Value &expected, const std::vector<std::string> &names,
                       const std::string &label) {
    const auto cp = vm.checkpoint();
    check(cp.has_value(), label + ": healthy checkpoint unavailable");
    compare(*cp, names, expected, label);
    for (std::size_t global = 0; global < names.size(); ++global)
        exact_class_array_nulls(cp->globals.at(global), expected.get("globals").get(names[global]),
                                label + "." + names[global]);
    heap(vm, *cp, expected, label);
    check(cp->script_instance_owner && cp->program_hash == cp->script_instance_owner->script_source_hash(),
          label + ": receiving VM owner/source identity missing");
}

void class_array_route(const std::filesystem::path &folder, const network::Value &metadata, const std::string &name,
                       unsigned route) {
    const auto source = read(folder / "source.lsl");
    const auto compiled = compile_lsl(source);
    check(bool(compiled.program), "Genuine class-array source rejected");
    const auto names = array_globals(name);
    std::int64_t clock = 638000000000000000LL;
    unsigned sleeps = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](std::int32_t) { ++sleeps; };
    auto vm = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
    if (route == 3) {
        const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
        const auto object = decode_yengine_object_code(bytes(read(folder / "original.yobj")));
        check(snapshot && object, "Genuine original snapshot/YOBJ decode rejected");
        check(vm->restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *object),
              "Original class-array source-bound import rejected");
        check(sleeps == 0, "Original import executed a source API");
    } else {
        bool captured = false;
        for (unsigned step = 0; step < 10000; ++step) {
            const auto result = vm->run(1);
            check(result.error.empty(), "Capture fault: " + result.error);
            if (result.status == LslRunStatus::Sleeping) {
                captured = true;
                break;
            }
            check(result.status != LslRunStatus::Idle, "Source finished before genuine Sleep");
        }
        check(captured && sleeps == 1, "Missing or replayed source Sleep");
        class_array_state(*vm, metadata.get("initial"), names, "native capture");
        if (route == 1 || route == 2) {
            const auto cp = route == 1 ? vm->checkpoint() : vm->persistent_checkpoint();
            check(cp.has_value(), "Source checkpoint unavailable");
            const auto wire = route == 1 ? encode_lsl_checkpoint(*cp) : encode_persistent_lsl_checkpoint(*cp);
            const auto decoded = decode_lsl_checkpoint(wire);
            check(decoded.has_value(), "Class-array checkpoint decode rejected");
            if (route == 1)
                check(encode_lsl_checkpoint(*decoded) == wire, "Internal graph codec changed structure");
            const auto owner = cp->script_instance_owner;
            vm = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
            check(vm->restore_checkpoint(*decoded), "Class-array source-bound native restore rejected");
            check(vm->checkpoint()->script_instance_owner != owner, "Restore retained donor VM owner");
        }
    }
    class_array_state(*vm, metadata.get(route >= 2 ? "after_load" : "initial"), names, "admitted state");
    const auto old_sleeps = sleeps;
    clock += 100000000;
    bool idle = false;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = vm->run(1);
        check(result.error.empty(), "Wake fault: " + result.error);
        check(result.status != LslRunStatus::Sleeping && sleeps == old_sleeps, "Source call/Sleep replayed");
        if (result.status == LslRunStatus::Idle) {
            idle = true;
            break;
        }
    }
    check(idle, "Terminal execution bound");
    class_array_state(*vm, metadata.get(route >= 2 ? "final" : "live_resume"), names, "terminal state");
    check(vm->run(1).status == LslRunStatus::Idle && sleeps == old_sleeps, "Completed event replayed");
}

void first_fresh(const std::filesystem::path &root, const std::string &platform, const std::string &name) {
    const auto folder = root / platform / name;
    const auto primary = network::parse_osd_json(read(folder / "metadata.json"));
    const auto fresh_folder = root / (platform + "-fresh") / name;
    const auto fresh = network::parse_osd_json(read(fresh_folder / "metadata.json"));
    check(fresh.get("imported_capture").boolean && primary.get("accepted").boolean &&
              primary.get("suspended").boolean && primary.get("migrated").boolean &&
              fresh.get("source_hash").text == primary.get("source_hash").text &&
              read(fresh_folder / "source.lsl") == read(folder / "source.lsl") &&
              network::osd_json(fresh.get("initial_exception")) == "null" &&
              network::osd_json(primary.get("resume_exception")) == "null" &&
              network::osd_json(fresh.get("initial").get("globals")) ==
                  network::osd_json(primary.get("final").get("globals")),
          "Independent original FIRST fresh outcome differs");
    for (const auto key : {"heap_used", "arrays_heap_used", "locals_heap_used"})
        check(fresh.get("initial").get(key).kind == network::Value::Kind::Integer &&
                  primary.get("final").get(key).kind == network::Value::Kind::Integer &&
                  network::osd_integer(fresh.get("initial").get(key)) ==
                      network::osd_integer(primary.get("final").get(key)),
              "FIRST fresh heap ledger differs");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 3, "Expected phase148 and phase150 reference roots");
        const std::filesystem::path baseline = argv[1], names = argv[2];
        verify_manifest(baseline, "b15557a86a2da0217b39083909db6f1b09781a3d7c726e09b0933d0bfc220a53");
        verify_manifest(names, "0e936d7089e7a5cd02c01247604d51acef8f916053cdc52a4182da9a2bb77eb8");
        unsigned passed = 0, fresh = 0, rejects = 0;
        for (const auto &platform : {"windows", "linux"}) {
            for (const auto &name : {"primitive_control", "ordinary_class", "second_class_name"}) {
                const auto root = std::string(name) == "second_class_name" ? names : baseline;
                first_fresh(root, platform, name);
                ++fresh;
                const auto folder = root / platform / name;
                const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
                for (unsigned route = 0; route < 4; ++route) {
                    try {
                        class_array_route(folder, metadata, name, route);
                        ++passed;
                        std::cout << "PASS " << platform << '/' << name << '/' << route << '\n';
                    } catch (const std::exception &error) {
                        std::cout << "FAIL " << platform << '/' << name << '/' << route << ' ' << error.what() << '\n';
                    }
                }
            }
            const auto folder = names / platform / "incompatible_element";
            const auto observations = network::parse_osd_json(read(names / platform / "metadata.json"));
            const auto rejected_row = std::ranges::find_if(
                observations.array, [](const auto &row) { return row.get("name").text == "incompatible_element"; });
            check(rejected_row != observations.array.end(), "Original rejection observation missing");
            const auto &rejected = *rejected_row;
            check(!rejected.get("accepted").boolean &&
                      rejected.get("diagnostics").array.at(0).text == "illegal to cast from Other to Gadget",
                  "Original incompatible element rejection changed");
            check(!compile_lsl(read(folder / "source.lsl")).program, "Unrelated class element assignment admitted");
            ++rejects;
        }
        std::cout << "RESULT " << passed << "/24 VM paths; " << fresh << "/6 FIRST fresh; " << rejects
                  << "/2 incompatible assignments\n";
        return passed == 24 && fresh == 6 && rejects == 2 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
