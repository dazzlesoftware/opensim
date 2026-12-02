// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "class_array_context_support.inc"

namespace {
bool is_interface(const std::string &name) {
    return name.starts_with("interface") || name == "source_interface";
}

std::vector<std::string> globals_for(const std::string &name) {
    const bool interface = is_interface(name);
    if (name.ends_with("default_null"))
        return {"values", "result", "calls", "after", "sleeps"};
    std::vector<std::string> names;
    if (!name.ends_with("local"))
        names.push_back("values");
    names.insert(names.end(), {"arrayAlias", "held"});
    if (interface)
        names.push_back("view");
    names.insert(names.end(), {"alias", "missing", "result", "calls", "after"});
    if (name != "source_interface" && name != "named_delegate")
        names.push_back("sleeps");
    return names;
}

void retained_state(LslInstance &vm, const network::Value &expected, const std::string &name,
                    const std::shared_ptr<const LslScriptInstanceTarget> &owner, bool suspended) {
    const auto cp = vm.checkpoint();
    check(cp && owner && cp->script_instance_owner == owner && owner->script_source_hash() == cp->program_hash,
          "Receiving instance/source owner differs");
    const auto names = globals_for(name);
    check(cp->globals.size() == names.size(), "Global inventory differs");
    GraphComparison graph;
    graph.receiving_owner = owner;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto &observed = expected.get("globals").get(names[i]);
        graph.value(cp->globals[i], observed, names[i]);
        exact_class_array_nulls(cp->globals[i], observed, names[i]);
    }
    heap(vm, *cp, expected, "interface/delegate arrays");
    if (!suspended || name == "source_interface" || name == "named_delegate")
        return;
    const auto &frames = expected.get("frames").array;
    const bool parameter = name.ends_with("parameter");
    check(frames.size() == (parameter ? 2 : 1) && cp->call_stack.size() + 1 == frames.size(),
          "Captured frame inventory differs");
    check(frames[0].get("function").text == "default state_entry", "Original caller identity differs");
    if (!parameter) {
        std::vector<LslValue> candidates;
        for (const auto &value : cp->locals)
            if (const auto array = std::get_if<Class>(&value);
                array && *array && (*array)->descriptor && (*array)->descriptor->array_rank == 1)
                candidates.push_back(value);
        check(candidates.size() == 1, "Local array retention differs");
        graph.value(candidates.front(), frames[0].get("slot_values").array.at(1), "retained local");
        return;
    }
    check(frames[1].get("function").text == (is_interface(name) ? "Echo(Reader[])" : "Echo(Callback[])"),
          "Original array parameter signature differs");
    std::map<std::size_t, LslValue> arguments;
    for (const auto &evaluation : cp->call_stack[0].evaluations)
        if (const auto array = std::get_if<Class>(&evaluation.value);
            array && *array && (*array)->descriptor && (*array)->descriptor->array_rank == 1)
            check(arguments.emplace(evaluation.expression, evaluation.value).second, "Duplicate caller argument ID");
    check(arguments.size() == 1 && !cp->locals.empty(), "Caller temp/callee parameter missing");
    graph.value(arguments.begin()->second, frames[0].get("slot_values").array.at(1), "caller retained argument");
    graph.value(cp->locals[0], frames[1].get("slot_values").array.at(0), "callee array parameter");
    check(std::get<Class>(arguments.begin()->second) == std::get<Class>(cp->locals[0]),
          "Caller/callee array alias split");
}

#include "route_engine_override.inc"

void null_fault(const std::filesystem::path &folder, const std::string &name) {
    const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
    check(metadata.get("accepted").boolean && !metadata.get("suspended").boolean && !metadata.get("migrated").boolean &&
              !std::filesystem::exists(folder / "snapshot.bin"),
          "Original null fault was not honestly noncapturing");
    const auto compiled = compile_lsl(read(folder / "source.lsl"));
    check(bool(compiled), "Original null array invocation source rejected");
    unsigned sleeps = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [] { return 638000000000000000LL; };
    host.request_sleep = [&](std::int32_t) { ++sleeps; };
    LslInstance vm(compiled.program, {}, host);
    const auto owner = vm.checkpoint()->script_instance_owner;
    std::string error;
    for (unsigned step = 0; step < 10000 && error.empty(); ++step) {
        const auto result = vm.run(1);
        check(result.status != LslRunStatus::Sleeping && result.status != LslRunStatus::Idle,
              "Null invocation slept or completed");
        error = result.error;
    }
    check(error == native_fault(metadata.get("initial_exception")) && sleeps == 0 && !vm.checkpoint(),
          "Default-null invocation fault/capture/API differs");
    const auto view = vm.inspect_state();
    check(view.script_instance_owner == owner && view.program_hash == owner->script_source_hash() &&
              view.fault == error,
          "Fault observation owner/source differs");
    const auto &expected = metadata.get("initial");
    const auto names = globals_for(name);
    check(view.globals.size() == names.size(), "Fault global inventory differs");
    GraphComparison graph;
    graph.receiving_owner = owner;
    for (std::size_t i = 0; i < names.size(); ++i) {
        graph.value(view.globals[i], expected.get("globals").get(names[i]), names[i]);
        exact_class_array_nulls(view.globals[i], expected.get("globals").get(names[i]), names[i]);
    }
    check(view.global_heap_bytes == network::osd_integer(expected.get("arrays_heap_used")) &&
              view.local_heap_bytes == network::osd_integer(expected.get("locals_heap_used")) &&
              view.total_heap_bytes == network::osd_integer(expected.get("heap_used")),
          "Default-null fault heap ledgers differ");
}
} // namespace
