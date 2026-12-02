// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "class_array_context_support.inc"
#include <set>

namespace {
std::vector<std::string> globals_for(const std::string &name) {
    std::vector<std::string> names{"made", "seen", "result", "after"};
    if (name.starts_with("all_roots_")) {
        names.push_back("values");
        names.push_back("arrayAlias");
    }
    return names;
}

void retained_state(LslInstance &vm, const network::Value &expected, const std::string &name,
                    const std::shared_ptr<const LslScriptInstanceTarget> &owner, bool suspended) {
    const auto cp = vm.checkpoint();
    check(cp && cp->script_instance_owner == owner && owner && owner->script_source_hash() == cp->program_hash,
          "Receiving owner/source identity changed");
    const auto names = globals_for(name);
    check(cp->globals.size() == names.size(), "Global inventory differs");
    GraphComparison graph;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto &value = expected.get("globals").get(names[i]);
        graph.value(cp->globals[i], value, names[i]);
        exact_class_array_nulls(cp->globals[i], value, names[i]);
    }
    heap(vm, *cp, expected, "retained argument");
    if (!suspended)
        return;
    std::set<Class> retained;
    const auto collect = [&](const LslValue &value) {
        const auto object = std::get_if<Class>(&value);
        if (object && *object && (*object)->descriptor && (*object)->descriptor->canonical_name == "Item[]" &&
            std::get<std::int32_t>((*object)->instance_arrays[3][0]) == 1)
            retained.insert(*object);
    };
    for (const auto &frame : cp->call_stack) {
        for (const auto &value : frame.locals)
            collect(value);
        for (const auto &value : frame.evaluations)
            collect(value.value);
        if (frame.capture_point)
            for (const auto &value : frame.capture_point->evaluations)
                collect(value.value);
    }
    check(retained.size() == 1, "Caller does not retain one distinct original array graph");
    const auto &frames = expected.get("frames").array;
    check(frames.size() == 2 && frames[0].get("function").text == "default state_entry" &&
              frames[1].get("function").text == "Echo(Item[])",
          "Original caller/callee inventory differs");
    const auto &caller = frames[0].get("slot_values").array.at(1);
    const auto &parameter = frames[1].get("slot_values").array.at(0);
    graph.value(LslValue(*retained.begin()), caller, "caller retained argument");
    exact_class_array_nulls(LslValue(*retained.begin()), caller, "caller retained argument");
    check(!cp->locals.empty(), "Active parameter storage absent");
    graph.value(cp->locals[0], parameter, "callee current parameter");
    exact_class_array_nulls(cp->locals[0], parameter, "callee current parameter");
    if (name == "ephemeral_retained")
        check(std::get<Class>(cp->locals[0]) == *retained.begin(), "Retained parameter aliases split");
    if (name == "all_roots_rebound")
        check(std::get<Class>(cp->locals[0]) != *retained.begin() &&
                  std::get<Class>(cp->globals[4]) == std::get<Class>(cp->locals[0]) &&
                  std::get<Class>(cp->globals[5]) == std::get<Class>(cp->locals[0]),
              "Old argument and replacement graph merged or aliases split");
}

void route(const std::filesystem::path &folder, const std::string &name, unsigned mode) {
    const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
    const auto source = read(folder / "source.lsl");
    const auto compiled = compile_lsl(source);
    check(bool(compiled), "Genuine retention source rejected");
    std::int64_t clock = 638000000000000000LL;
    unsigned sleeps = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](std::int32_t) { ++sleeps; };
    auto vm = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
    auto owner = vm->checkpoint()->script_instance_owner;
    if (mode == 3) {
        const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
        const auto object = decode_yengine_object_code(bytes(read(folder / "original.yobj")));
        check(snapshot && object &&
                  vm->restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *object),
              "Original source-bound retention import rejected");
        check(sleeps == 0, "Import executed source API");
    } else {
        bool captured = false;
        for (unsigned step = 0; step < 10000; ++step) {
            const auto result = vm->run(1);
            check(result.error.empty() && result.status != LslRunStatus::Idle, "Source failed before Sleep");
            if (result.status == LslRunStatus::Sleeping) {
                captured = true;
                break;
            }
        }
        check(captured && sleeps == 1, "Missing/replayed source Sleep");
        retained_state(*vm, metadata.get("initial"), name, owner, true);
        if (mode == 1 || mode == 2) {
            const auto cp = mode == 1 ? vm->checkpoint() : vm->persistent_checkpoint();
            check(cp.has_value(), "Retained graph checkpoint unavailable");
            const auto wire = mode == 1 ? encode_lsl_checkpoint(*cp) : encode_persistent_lsl_checkpoint(*cp);
            const auto decoded = decode_lsl_checkpoint(wire);
            check(decoded.has_value(), "Retained graph checkpoint decode failed");
            if (mode == 1)
                check(encode_lsl_checkpoint(*decoded) == wire, "Internal graph bytes changed");
            vm = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
            const auto receiving = vm->checkpoint()->script_instance_owner;
            check(receiving != owner && vm->restore_checkpoint(*decoded), "Receiving restore failed");
            owner = receiving;
        }
    }
    retained_state(*vm, metadata.get(mode >= 2 ? "after_load" : "initial"), name, owner, true);
    const auto previous_sleeps = sleeps;
    clock += 100000000;
    bool idle = false;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = vm->run(1);
        check(result.error.empty() && result.status != LslRunStatus::Sleeping && sleeps == previous_sleeps,
              "Resume fault or replayed Sleep");
        if (result.status == LslRunStatus::Idle) {
            idle = true;
            break;
        }
    }
    check(idle, "Resume execution bound");
    retained_state(*vm, metadata.get(mode >= 2 ? "final" : "live_resume"), name, owner, false);
    check(vm->run(1).status == LslRunStatus::Idle && sleeps == previous_sleeps, "Completed source replayed");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected genuine phase175 retention reference root");
        const std::filesystem::path root = argv[1];
        verify_manifest(root, "8b6164ac6ad24d2a23fa813c68ebea8afb00d09c5437d1c14fec876856285ac0");
        unsigned passed = 0, fresh = 0;
        for (const auto &platform : {"windows", "linux"})
            for (const auto &name :
                 {"ephemeral_retained", "ephemeral_cleared", "all_roots_cleared", "all_roots_rebound"}) {
                first_fresh(root, platform, name);
                ++fresh;
                for (unsigned mode = 0; mode < 4; ++mode) {
                    try {
                        route(root / platform / name, name, mode);
                        ++passed;
                        std::cout << "PASS " << platform << '/' << name << '/' << mode << '\n';
                    } catch (const std::exception &error) {
                        std::cout << "FAIL " << platform << '/' << name << '/' << mode << ' ' << error.what() << '\n';
                    }
                }
            }
        std::cout << "RESULT " << passed << "/32 retained-argument VM paths; " << fresh << "/8 FIRST fresh\n";
        return passed == 32 && fresh == 8 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
