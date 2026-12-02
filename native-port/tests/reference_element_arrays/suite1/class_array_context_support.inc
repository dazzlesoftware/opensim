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
    if (name == "local_array")
        return {"arrayAlias", "held", "alias", "missing", "result", "calls", "after"};
    if (name == "class_array_field")
        return {"holder", "arrayAlias", "held", "alias", "missing", "result", "calls", "after"};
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
    } else if (type == "clr_array" && expected.get("clr").text != "System.Delegate[]") {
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
    if (names.front() != "holder" && network::osd_integer(expected.get("globals").get("after").get("value")) == 0) {
        const auto pointer = std::get<Class>(named_reference(*cp, names, "arrayAlias"));
        const auto same = [&](const LslValue &value) {
            const auto object = std::get_if<Class>(&value);
            return object && *object == pointer;
        };
        check(std::ranges::any_of(cp->locals, same),
              label + ": active local/parameter array no longer aliases global array");
        if (names.front() == "values") {
            const auto caller_alias = [&](const auto &frame) {
                if (std::ranges::any_of(frame.locals, same))
                    return true;
                if (std::ranges::any_of(frame.evaluations, [&](const auto &value) { return same(value.value); }))
                    return true;
                return frame.capture_point && std::ranges::any_of(frame.capture_point->evaluations,
                                                                  [&](const auto &value) { return same(value.value); });
            };
            check(std::ranges::any_of(cp->call_stack, caller_alias),
                  label + ": caller's retained array argument no longer aliases active parameter/global");
        }
    }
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
