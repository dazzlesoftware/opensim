// Copyright (c) Contributors, http://opensimulator.org/

// BSD license: native-port/LICENSE.txt.

// Isolated unbuilt acceptance draft. Carrier identity controls remain separately tracked.

#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_script_delegate.hpp"

#include <iostream>

#include <memory>

using namespace utf16_test;

namespace {

std::span<const std::uint8_t> bytes(const std::string &s) {

    return {reinterpret_cast<const std::uint8_t *>(s.data()), s.size()};
}

using Delegate = std::shared_ptr<const LslScriptDelegate>;

void native_delegate_identity(const LslCheckpoint &cp, const std::vector<std::string> &names) {
    unsigned delegates = 0;
    const auto inspect = [&](const LslValue &value) {
        const auto pointer = std::get_if<Delegate>(&value);
        if (!pointer || !*pointer)
            return;
        const auto &d = **pointer;
        check(valid_lsl_script_delegate(d) && !d.receiving_instance && d.target &&
                  d.target == cp.script_instance_owner && d.target->script_source_hash() == d.program_hash &&
                  d.program_hash == cp.program_hash && d.source_method == "Work(integer)" &&
                  d.delegate_type_name == "Callback" && d.delegate_signature == "integer(integer)" &&
                  !d.native_function.empty(),
              "Delegate does not bind exact helper/current strong VM owner");
        ++delegates;
    };
    for (const auto &value : cp.globals)
        inspect(value);
    for (const auto &value : cp.locals)
        inspect(value);
    for (const auto &frame : cp.call_stack)
        for (const auto &value : frame.locals)
            inspect(value);
    if (cp.active_event)
        check(delegates != 0, "Suspended delegate value missing from source storage");
    if (names.size() == 5) {
        const auto held = std::get_if<Delegate>(&cp.globals.at(0));
        const auto alias = std::get_if<Delegate>(&cp.globals.at(1));
        check(held && alias && *held && *held == *alias && (*held)->target == (*alias)->target &&
                  same_lsl_script_delegate(**held, **alias),
              "Measured assignment alias lost node/target identity");
    }
}

void state(const LslInstance &vm, const LslCheckpoint &cp, const network::Value &expected,

           const std::vector<std::string> &names) {

    check(cp.globals.size() == names.size(), "Delegate global cardinality differs");
    native_delegate_identity(cp, names);

    for (std::size_t i = 0; i < names.size(); ++i) {

        const auto &value = expected.get("globals").get(names[i]);

        if (value.get("type").text == "integer") {

            const auto cell = std::get_if<std::int32_t>(&cp.globals[i]);

            check(cell && *cell == network::osd_integer(value.get("value")),
                  "Delegate scalar state differs: " + names[i]);
        }
    }

    check(cp.arrays_heap_usage && cp.locals_heap_usage &&

              *cp.arrays_heap_usage == network::osd_integer(expected.get("arrays_heap_used")) &&

              *cp.locals_heap_usage == network::osd_integer(expected.get("locals_heap_used")) &&

              vm.heap_bytes_used() == network::osd_integer(expected.get("heap_used")),

          "Delegate fixed global/local/total heap differs");
}

void raw_delegates(const YEngineSnapshot &snapshot) {

    std::set<const YEngineManagedValue *> seen;

    unsigned count = 0;

    std::function<void(const YEngineManagedRef &)> visit = [&](const auto &ref) {
        if (!ref || !seen.insert(ref.get()).second)
            return;

        if (ref->kind == YEngineManagedValue::Kind::Delegate) {

            const auto &d = std::get<YEngineManagedDelegate>(ref->value);

            check(d.method == "Work(integer)" && d.delegate_type == "Callback" && d.target &&

                      d.target->kind == YEngineManagedValue::Kind::Instance,

                  "Original global-function delegate method/signature/instance target differs");

            ++count;

        } else if (const auto a = std::get_if<YEngineManagedArray>(&ref->value)) {

            for (const auto &child : *a)
                visit(child);

        } else if (const auto child = std::get_if<YEngineManagedRef>(&ref->value))
            visit(*child);
    };

    for (const auto &lane : snapshot.managed_globals)
        visit(lane);

    for (const auto &frame : snapshot.managed_frames)
        visit(frame.slots);

    check(count == 1, "Original single delegate node cardinality differs");
    if (snapshot.managed_globals[5]) {
        const auto &cells = std::get<YEngineManagedArray>(snapshot.managed_globals[5]->value);
        if (cells.size() == 2)
            check(cells[0] == cells[1], "Original alias globals did not share the same raw delegate node");
    }
}

unsigned run_case(const std::filesystem::path &folder, const network::Value &entry) {

    const auto source = read(folder / "source.lsl"), metadata = read(folder / "metadata.json");

    const auto wire = read(folder / "snapshot.bin"), code_wire = read(folder / "original.yobj");

    check(framework::sha256_hex(source) == entry.get("sourceSha256").text &&

              framework::sha256_hex(metadata) == entry.get("metadataSha256").text &&

              framework::sha256_hex(wire) == entry.get("snapshotSha256").text &&

              framework::sha256_hex(code_wire) == entry.get("objectSha256").text,
          "Original proof artifact changed");

    const auto original = network::parse_osd_json(metadata);

    const auto snapshot = decode_yengine_snapshot(bytes(wire));

    const auto object = decode_yengine_object_code(bytes(code_wire));

    check(snapshot && object && original.get("accepted").boolean && original.get("suspended").boolean &&

              original.get("migrated").boolean && object->source_hash == original.get("source_hash").text,

          "Original capture context rejected");

    raw_delegates(*snapshot);

    const auto compiled = compile_lsl(source);

    check(bool(compiled), "Required named delegate source rejected");

    const bool alias_case = entry.get("name").text == "same_declared_alias";
    const bool global = entry.get("name").text == "named_global";

    const std::vector<std::string> names = alias_case
                                               ? std::vector<std::string>{"held", "alias", "calls", "result", "after"}
                                           : global ? std::vector<std::string>{"held", "calls", "result", "after"}

                                                    : std::vector<std::string>{"calls", "result", "after"};

    std::int64_t clock = 638000000000000000LL;

    unsigned sleeps = 0;

    LslHost host;

    host.heap_limit_bytes = 100000000;

    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };

    host.request_sleep = [&](std::int32_t) { ++sleeps; };

    auto live = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);

    std::optional<LslCheckpoint> captured;

    for (unsigned step = 0; step < 10000; ++step) {

        const auto result = live->run(1);

        check(result.error.empty(), "Delegate execution fault before Sleep: " + result.error);

        if (result.status == LslRunStatus::Sleeping) {
            captured = live->checkpoint();
            break;
        }

        check(result.status != LslRunStatus::Idle, "Delegate failed to suspend");
    }

    check(captured && sleeps == 1, "Delegate Sleep capture missing/replayed");

    state(*live, *captured, original.get("initial"), names);
    const auto owner = captured->script_instance_owner;
    check(owner && live->checkpoint()->script_instance_owner == owner,
          "Repeated checkpoint changed actual VM identity");

    const auto internal_wire = encode_lsl_checkpoint(*captured);

    const auto persistent = live->persistent_checkpoint();

    check(persistent.has_value(), "Delegate persistent capture missing");

    const auto persistent_wire = encode_persistent_lsl_checkpoint(*persistent);

    auto internal_cp = decode_lsl_checkpoint(internal_wire), external_cp = decode_lsl_checkpoint(persistent_wire);

    check(internal_cp && external_cp && encode_lsl_checkpoint(*internal_cp) == internal_wire,

          "Delegate checkpoint codec lost internal structure");

    std::vector<std::unique_ptr<LslInstance>> paths;

    paths.push_back(std::move(live));

    for (const auto *cp : {&*internal_cp, &*external_cp}) {

        auto vm = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);

        check(vm->restore_checkpoint(*cp), "Delegate native restore rejected");

        paths.push_back(std::move(vm));
    }

    auto imported = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);

    check(imported->restore_yengine_snapshot(*snapshot, original.get("source_hash").text, source, *object),

          "Original delegate source-bound import rejected");

    paths.push_back(std::move(imported));

    for (std::size_t path = 0; path < paths.size(); ++path) {

        auto &vm = *paths[path];

        auto cp = vm.checkpoint();

        check(cp.has_value(), "Restored delegate capture missing");
        check(cp->script_instance_owner &&
                  (path == 0 ? cp->script_instance_owner == owner : cp->script_instance_owner != owner),
              "Receiving restore retained the old VM owner or live checkpoint fabricated a new owner");

        state(vm, *cp, original.get(path >= 2 ? "after_load" : "initial"), names);

        const auto sleep_count = sleeps;

        clock += 100000000;

        bool idle = false;

        for (unsigned step = 0; step < 10000; ++step) {

            const auto result = vm.run(1);

            check(result.error.empty(), "Delegate resume fault: " + result.error);

            check(result.status != LslRunStatus::Sleeping && sleeps == sleep_count, "Delegate replayed Sleep/body");

            if (result.status == LslRunStatus::Idle) {
                idle = true;
                break;
            }
        }

        check(idle, "Delegate resume execution bound");

        cp = vm.checkpoint();

        check(cp.has_value(), "Delegate terminal checkpoint missing");

        state(vm, *cp, original.get(path >= 2 ? "final" : "live_resume"), names);

        check(vm.run(1).status == LslRunStatus::Idle && sleeps == sleep_count, "Delegate event entry replayed");
    }

    return 4;
}

} // namespace

int main(int argc, char **argv) {

    try {

        check(argc == 3, "Expected frozen phase72 and phase73-alias original fixture roots");

        const std::filesystem::path root = argv[1];

        const auto text = read(root / "verification.json");

        check(framework::sha256_hex(text) == "5cef8882a72785afd25bec8992707b25f996d58aed19e3b6f5d0919e1d5e5acd",

              "Original delegate authority changed");

        const auto proof = network::parse_osd_json(text);

        unsigned paths = 0, fresh = 0;

        for (const auto &entry : proof.get("cases").array) {

            const auto platform = entry.get("platform").text, name = entry.get("name").text;

            paths += run_case(root / platform / name, entry);

            const auto imported_text = read(root / (platform + "-fresh") / name / "metadata.json");

            check(framework::sha256_hex(imported_text) == entry.get("freshMetadataSha256").text,

                  "Fresh original delegate import changed");

            const auto original = network::parse_osd_json(read(root / platform / name / "metadata.json"));

            const auto imported = network::parse_osd_json(imported_text);

            check(imported.get("imported_capture").boolean && imported.get("accepted").boolean &&

                      network::osd_json(imported.get("final").get("globals")) ==

                          network::osd_json(original.get("final").get("globals")),

                  "Fresh original delegate terminal globals differ");

            ++fresh;
        }

        check(paths == 16 && fresh == 4, "Missing phase72 delegate paths/fresh original imports");
        const std::filesystem::path alias_root = argv[2];
        const auto alias_text = read(alias_root / "verification.json");
        check(framework::sha256_hex(alias_text) == "6a31e6eeb92abdb9f0acaed309dac71608e7ee597ad8d5870959820f9e4136af",
              "Original delegate alias authority changed");
        const auto manifest_text = read(alias_root / "manifest.json");
        check(framework::sha256_hex(manifest_text) ==
                  "38c5599f4c2ab88105eecc6497e27e356149d44837e365217522a87a41333c78",
              "Original delegate alias fixture manifest changed");
        const auto manifest = network::parse_osd_json(manifest_text);
        for (const auto &[name, hash] : manifest.get("files").map)
            check(framework::sha256_hex(read(alias_root / name)) == hash.text,
                  "Alias fixture artifact changed: " + name);
        const auto aliases = network::parse_osd_json(alias_text);
        unsigned alias_paths = 0, alias_fresh = 0, rejections = 0;
        std::set<std::string> unique_rejected_sources;
        for (const auto &row : aliases.get("cases").array) {
            const auto platform = row.get("platform").text;
            const auto folder = alias_root / platform / "same_declared_alias";
            const auto key = platform + "/same_declared_alias/";
            auto entry = network::Value::object({{"name", network::Value("same_declared_alias")},
                                                 {"sourceSha256", manifest.get("files").get(key + "source.lsl")},
                                                 {"metadataSha256", manifest.get("files").get(key + "metadata.json")},
                                                 {"snapshotSha256", manifest.get("files").get(key + "snapshot.bin")},
                                                 {"objectSha256", manifest.get("files").get(key + "original.yobj")}});
            alias_paths += run_case(folder, entry);
            const auto original = network::parse_osd_json(read(folder / "metadata.json"));
            const auto imported =
                network::parse_osd_json(read(alias_root / (platform + "-fresh") / "same_declared_alias/metadata.json"));
            check(imported.get("imported_capture").boolean &&
                      network::osd_json(imported.get("final").get("globals")) ==
                          network::osd_json(original.get("final").get("globals")) &&
                      network::osd_json(imported.get("final").get("object_reference_pairs")) ==
                          network::osd_json(original.get("final").get("object_reference_pairs")),
                  "Fresh original assignment alias state differs");
            ++alias_fresh;
        }
        for (const auto &control : aliases.get("rejections").array) {
            auto relative = control.get("metadata").text;
            std::replace(relative.begin(), relative.end(), '\\', '/');
            const auto metadata_path = alias_root / relative;
            const auto source = read(metadata_path.parent_path() / control.get("name").text / "source.lsl");
            const auto compiled = compile_lsl(source);
            check(!compiled, "Original different-named delegate conversion rejection became accepted");
            check(compiled.diagnostics.size() == 1 &&
                      compiled.diagnostics.front().message == "illegal to cast from Callback to Other",
                  "Different-named delegate rejection diagnostic differs from original");
            unique_rejected_sources.insert(framework::sha256_hex(source));
            ++rejections;
        }
        check(alias_paths == 8 && alias_fresh == 2 && rejections == 6 && unique_rejected_sources.size() == 3,
              "Missing assignment alias executions or measured compiler rejection observations");

        std::cout << "PASS phase72:16 executions/4 fresh; phase73-alias:8 executions/2 fresh; 6 rejection "
                     "observations/3 distinct sources\n";

    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0; // Imported main needs an explicit success return after macro renaming.
}
