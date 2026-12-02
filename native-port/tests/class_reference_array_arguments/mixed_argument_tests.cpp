// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "class_array_context_support.inc"
#include <set>

namespace {
std::vector<std::string> globals_for(const std::string &name) {
    if (name == "mixed_local_global")
        return {"globalArray", "localAlias", "firstAlias", "secondAlias", "result", "calls", "after"};
    if (name == "global_holder_field")
        return {"globalArray", "holder", "fieldAlias", "firstAlias", "secondAlias", "result", "calls", "after"};
    if (name == "three_distinct_globals")
        return {"firstArray", "secondArray", "thirdArray", "firstAlias", "secondAlias",
                "thirdAlias", "result",      "calls",      "after"};
    return {"values", "arrayAlias", "elementAlias", "result", "calls", "after"};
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
    heap(vm, *cp, expected, "mixed retained arguments");
    if (!suspended)
        return;
    const bool forwarded = name == "forwarded_parameter";
    const std::size_t count = forwarded ? 1 : name == "three_distinct_globals" ? 3 : 2;
    const auto &frames = expected.get("frames").array;
    check(frames.size() == (forwarded ? 3 : 2) && cp->call_stack.size() + 1 == frames.size(),
          "Caller/callee frame count differs");
    check(frames.front().get("function").text == "default state_entry" &&
              frames.back().get("function").text == (forwarded    ? "Leaf(Item[])"
                                                     : count == 3 ? "Echo(Item[],Item[],Item[])"
                                                                  : "Echo(Item[],Item[])"),
          "Original source frame identities differ");
    if (forwarded)
        check(frames[1].get("function").text == "Forward(Item[])", "Forward frame missing");
    for (std::size_t f = 0; f < frames.size(); ++f) {
        std::vector<network::Value> original;
        for (const auto &value : frames[f].get("slot_values").array)
            if (value.get("type").text == "script_class" || value.get("type").text == "script_class_reference")
                original.push_back(value);
        const auto parameter_count = f == 0 ? 0 : count;
        const bool caller = f + 1 < frames.size();
        check(original.size() == parameter_count + (caller ? count : 0), "Original parameter/temp inventory differs");
        const auto &locals = caller ? cp->call_stack[f].locals : cp->locals;
        check(locals.size() >= parameter_count, "Native parameter slots missing");
        for (std::size_t p = 0; p < parameter_count; ++p) {
            graph.value(locals[p], original[p], "frame parameter");
            exact_class_array_nulls(locals[p], original[p], "frame parameter");
        }
        if (!caller)
            continue;
        std::map<std::size_t, LslValue> journals;
        for (const auto &evaluation : cp->call_stack[f].evaluations) {
            const auto array = std::get_if<Class>(&evaluation.value);
            if (array && *array && (*array)->descriptor && (*array)->descriptor->canonical_name == "Item[]")
                check(journals.emplace(evaluation.expression, evaluation.value).second, "Duplicate argument journal");
        }
        check(journals.size() == count, "Caller retained argument count differs");
        std::size_t p = 0;
        for (const auto &[expression, value] : journals) {
            graph.value(value, original[parameter_count + p], "caller retained argument");
            exact_class_array_nulls(value, original[parameter_count + p], "caller retained argument");
            ++p;
        }
    }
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
        check(argc == 2, "Expected genuine phase211 mixed-arguments reference root");
        const std::filesystem::path root = argv[1];
        verify_manifest(root, "e1001ecf9788403650f27ec8ec43c84241c70e8eedea133f374c7c7857fcd7cf");
        unsigned passed = 0, fresh = 0;
        for (const auto &platform : {"windows", "linux"})
            for (const auto &name :
                 {"mixed_local_global", "global_holder_field", "three_distinct_globals", "forwarded_parameter"}) {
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
        std::cout << "RESULT " << passed << "/32 class-array argument-form VM paths; " << fresh << "/8 FIRST fresh\n";
        return passed == 32 && fresh == 8 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
