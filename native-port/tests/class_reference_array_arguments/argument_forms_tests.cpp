// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "class_array_context_support.inc"
#include <set>

namespace {
std::vector<std::string> globals_for(const std::string &name) {
    if (name == "caller_local_argument")
        return {"arrayAlias", "elementAlias", "result", "calls", "after"};
    if (name == "holder_field_argument")
        return {"holder", "arrayAlias", "elementAlias", "result", "calls", "after"};
    return {"left", "right", "firstAlias", "secondAlias", "result", "calls", "after"};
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
    const auto &frames = expected.get("frames").array;
    const bool two = name.starts_with("two_");
    const std::size_t count = two ? 2 : 1;
    check(frames.size() == 2 && frames[0].get("function").text == "default state_entry" &&
              frames[1].get("function").text == (two ? "Echo(Item[],Item[])" : "Echo(Item[])"),
          "Original caller/callee inventory differs");
    std::vector<network::Value> caller_values, parameter_values;
    for (const auto &value : frames[0].get("slot_values").array)
        if (value.get("type").text == "script_class" || value.get("type").text == "script_class_reference")
            caller_values.push_back(value);
    for (const auto &value : frames[1].get("slot_values").array)
        if (value.get("type").text == "script_class" || value.get("type").text == "script_class_reference")
            parameter_values.push_back(value);
    check(caller_values.size() == count && parameter_values.size() == count,
          "Original retained argument slot inventory differs");
    std::map<std::size_t, LslValue> journals;
    for (const auto &frame : cp->call_stack)
        for (const auto &value : frame.evaluations) {
            const auto object = std::get_if<Class>(&value.value);
            if (object && *object && (*object)->descriptor && (*object)->descriptor->array_rank == 1 &&
                (*object)->descriptor->canonical_name == "Item[]")
                check(journals.emplace(value.expression, value.value).second,
                      "Duplicate retained source argument expression ID");
        }
    check(journals.size() == count && cp->locals.size() >= count,
          "Native caller retained argument or active parameter inventory differs");
    std::vector<Class> caller;
    std::size_t index = 0;
    for (const auto &[expression, value] : journals) {
        graph.value(value, caller_values[index], "caller retained argument " + std::to_string(index));
        exact_class_array_nulls(value, caller_values[index], "caller retained argument");
        graph.value(cp->locals[index], parameter_values[index], "callee parameter " + std::to_string(index));
        exact_class_array_nulls(cp->locals[index], parameter_values[index], "callee parameter");
        const auto array = std::get<Class>(value);
        check(std::get<Class>(cp->locals[index]) == array, "Caller/callee argument alias split");
        const auto global = named_reference(*cp, names, two ? (index == 0 ? "left" : "right") : "arrayAlias");
        check(std::get<Class>(global) == array, "Retained argument/global alias split");
        caller.push_back(array);
        ++index;
    }
    if (two)
        check((caller[0] == caller[1]) == (name == "two_aliased_arguments"),
              "Two arguments incorrectly merged or separated");
    if (name == "holder_field_argument") {
        const auto holder = std::get<Class>(named_reference(*cp, names, "holder"));
        check(holder && holder->instance_arrays[9].size() == 1 &&
                  std::get<Class>(holder->instance_arrays[9][0]) == caller[0],
              "Holder field/global/caller/callee aliases split");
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
        check(argc == 2, "Expected genuine phase187 argument-forms reference root");
        const std::filesystem::path root = argv[1];
        verify_manifest(root, "2bce6f4338822a658cee14b1a2695560c891707429cfd236cd9afa6fed825418");
        unsigned passed = 0, fresh = 0;
        for (const auto &platform : {"windows", "linux"})
            for (const auto &name : {"caller_local_argument", "holder_field_argument", "two_distinct_arguments",
                                     "two_aliased_arguments"}) {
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
