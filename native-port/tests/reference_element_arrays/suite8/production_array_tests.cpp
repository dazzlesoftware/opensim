// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "class_array_context_support.inc"

namespace {
std::vector<std::string> globals_for(const std::string &name) {
    if (name == "interface_ranked_field")
        return {"holder", "arrayAlias", "held",   "view",  "alias", "missing",
                "flat",   "total",      "result", "calls", "after", "sleeps"};
    return {"values",  "arrayAlias", "child", "childAlias", "missingChild", "held", "alias",
            "missing", "result",     "calls", "after",      "sleeps",       "makes"};
}

void retained_state(LslInstance &vm, const network::Value &expected, const std::string &name,
                    const std::shared_ptr<const LslScriptInstanceTarget> &owner, bool suspended) {
    const auto cp = vm.checkpoint();
    check(cp && owner && cp->script_instance_owner == owner && owner->script_source_hash() == cp->program_hash,
          "Receiving instance/source owner differs");
    const auto names = globals_for(name);
    check(cp->globals.size() == names.size(), "Production array global inventory differs");
    GraphComparison graph;
    graph.receiving_owner = owner;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto &observed = expected.get("globals").get(names[i]);
        graph.value(cp->globals[i], observed, names[i]);
        exact_class_array_nulls(cp->globals[i], observed, names[i]);
    }
    heap(vm, *cp, expected, "array production/storage");
    const auto &frames = expected.get("frames").array;
    if (name == "interface_ranked_field") {
        const auto holder = std::get<Class>(named_reference(*cp, names, "holder"));
        const auto array = std::get<Class>(named_reference(*cp, names, "arrayAlias"));
        check(holder && array && holder->descriptor && array->descriptor &&
                  holder->descriptor->canonical_name == "Holder" &&
                  holder->descriptor->source_hash == cp->program_hash &&
                  array->descriptor->canonical_name == "Reader[,]" && array->descriptor->array_rank == 2 &&
                  std::get<Class>(holder->instance_arrays[9].at(0)) == array,
              "Holder field/source/global array alias differs");
        if (suspended)
            check(frames.size() == 1 && frames[0].get("function").text == "default state_entry" &&
                      cp->call_stack.empty(),
                  "Field flow source frame inventory differs");
        return;
    }
    const auto child = std::get<Class>(named_reference(*cp, names, "child"));
    check(child && child->descriptor && child->descriptor->canonical_name == "Callback[]" &&
              std::get<Class>(named_reference(*cp, names, "childAlias")) == child,
          "Suspended producer shared child differs");
    Class outer;
    if (suspended) {
        check(frames.size() == 2 && frames[0].get("function").text == "default state_entry" &&
                  frames[1].get("function").text == "Make()" && cp->call_stack.size() == 1,
              "Suspended Make caller/callee inventory differs");
        check(std::holds_alternative<LslNullObject>(named_reference(*cp, names, "values")) &&
                  std::holds_alternative<LslNullObject>(named_reference(*cp, names, "arrayAlias")),
              "Unassigned caller globals gained an unfinished result");
        for (const auto &value : cp->locals)
            if (const auto array = std::get_if<Class>(&value);
                array && *array && (*array)->descriptor && (*array)->descriptor->canonical_name == "Callback[][]") {
                check(!outer, "Duplicate active Make outer-array roots");
                outer = *array;
            }
        check(bool(outer), "Active Make lost its outer array before return");
        graph.value(LslValue(outer), frames[1].get("slot_values").array.at(0), "Make retained created array");
        exact_class_array_nulls(LslValue(outer), frames[1].get("slot_values").array.at(0), "Make retained array");
        const auto unfinished = [](const LslValue &value) {
            const auto array = std::get_if<Class>(&value);
            return array && *array && (*array)->descriptor && (*array)->descriptor->canonical_name == "Callback[][]";
        };
        check(std::ranges::none_of(cp->call_stack[0].locals, unfinished) &&
                  std::ranges::none_of(cp->call_stack[0].evaluations,
                                       [&](const auto &evaluation) { return unfinished(evaluation.value); }),
              "Caller retained a not-yet-completed Make result");
    } else {
        outer = std::get<Class>(named_reference(*cp, names, "values"));
        check(outer && std::get<Class>(named_reference(*cp, names, "arrayAlias")) == outer,
              "Completed Make result/global alias differs");
    }
    check(outer && outer->descriptor && outer->descriptor->canonical_name == "Callback[][]" &&
              outer->descriptor->source_hash == cp->program_hash && outer->descriptor->array_rank == 1 &&
              outer->arrays_heap_usage == 4,
          "Make result source/outer own ledger differs");
    const auto backing = std::get<Array>(outer->instance_arrays[5].at(0));
    check(backing && lsl_fixed_array_size(backing) == 3 && std::get<Class>(lsl_fixed_array_get(backing, 0)) == child &&
              std::get<Class>(lsl_fixed_array_get(backing, 1)) == child &&
              std::holds_alternative<LslNullObject>(lsl_fixed_array_get(backing, 2)),
          "Make outer shared child/default-null shape differs");
}

#include "route_engine.inc"
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected immutable258 production reference root");
        const std::filesystem::path root = argv[1];
        verify_manifest(root, "2bf54d8b102a2a62c3f46e358500c6a4a05966027b98add3df919160819e6738");
        unsigned passed = 0, fresh = 0;
        for (const auto &platform : {"windows", "linux"})
            for (const auto &name : {"interface_ranked_field", "delegate_nested_suspended_return"}) {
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
        std::cout << "RESULT " << passed << "/16 production VM routes; " << fresh << "/4 FIRST fresh\n";
        return passed == 16 && fresh == 4 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
