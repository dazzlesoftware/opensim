// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "class_array_context_support.inc"

namespace {
std::vector<std::string> globals_for(const std::string &name) {
    std::vector<std::string> names{"values", "arrayAlias", "child", "childAlias", "missingChild", "held"};
    if (name == "interface_nested")
        names.push_back("view");
    names.insert(names.end(), {"alias", "missing", "flat", "total", "result", "calls", "after", "sleeps"});
    return names;
}

void retained_state(LslInstance &vm, const network::Value &expected, const std::string &name,
                    const std::shared_ptr<const LslScriptInstanceTarget> &owner, bool suspended) {
    const auto cp = vm.checkpoint();
    check(cp && owner && cp->script_instance_owner == owner && cp->program_hash == owner->script_source_hash(),
          "Receiving owner/source identity changed");
    const auto names = globals_for(name);
    check(cp->globals.size() == names.size(), "Nested source global inventory differs");
    GraphComparison graph;
    graph.receiving_owner = owner;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto &observed = expected.get("globals").get(names[i]);
        graph.value(cp->globals[i], observed, names[i]);
        exact_class_array_nulls(cp->globals[i], observed, names[i]);
    }
    heap(vm, *cp, expected, "nested interface/delegate arrays");
    const bool interface = name == "interface_nested";
    const auto outer = std::get<Class>(named_reference(*cp, names, "values"));
    const auto child = std::get<Class>(named_reference(*cp, names, "child"));
    check(outer && child && outer->descriptor && child->descriptor &&
              outer->descriptor->canonical_name == (interface ? "Reader[][]" : "Callback[][]") &&
              child->descriptor->canonical_name == (interface ? "Reader[]" : "Callback[]") &&
              outer->descriptor->source_hash == cp->program_hash &&
              child->descriptor->source_hash == cp->program_hash && outer->descriptor->array_rank == 1 &&
              child->descriptor->array_rank == 1 && outer->instance_arrays[3].size() == 1 &&
              child->instance_arrays[3].size() == 1 && std::get<std::int32_t>(outer->instance_arrays[3][0]) == 3 &&
              std::get<std::int32_t>(child->instance_arrays[3][0]) == 2,
          "Nested source descriptor/dimension shape differs");
    check(std::get<Class>(named_reference(*cp, names, "arrayAlias")) == outer &&
              std::get<Class>(named_reference(*cp, names, "childAlias")) == child,
          "Nested global array aliases split");
    const auto outer_cells = std::get<Array>(outer->instance_arrays[5].at(0));
    const auto child_cells = std::get<Array>(child->instance_arrays[5].at(0));
    check(outer_cells && child_cells && outer_cells->kind == LslFixedArrayKind::Object &&
              child_cells->kind == LslFixedArrayKind::Object && lsl_fixed_array_size(outer_cells) == 3 &&
              lsl_fixed_array_size(child_cells) == 2 && std::get<Class>(lsl_fixed_array_get(outer_cells, 0)) == child &&
              std::get<Class>(lsl_fixed_array_get(outer_cells, 1)) == child &&
              std::holds_alternative<LslNullObject>(lsl_fixed_array_get(outer_cells, 2)) &&
              std::holds_alternative<LslNullObject>(lsl_fixed_array_get(child_cells, 0)),
          "Nested shared child/default-null backing cells differ");
    check(identity_pointer(lsl_fixed_array_get(child_cells, 1)) ==
              identity_pointer(named_reference(*cp, names, "alias")),
          "Child element/global alias identity differs");
    if (interface) {
        const auto table = std::get<std::shared_ptr<const LslInterfaceTable>>(lsl_fixed_array_get(child_cells, 1));
        check(table && table->methods.size() == 1 &&
                  std::get<std::shared_ptr<const LslInterfaceTable>>(named_reference(*cp, names, "view")) == table &&
                  table->methods[0] && table->methods[0]->source_method == "Item.Read()" &&
                  table->methods[0]->target == std::get<Class>(named_reference(*cp, names, "held")),
              "Nested interface table/method/class-target identity differs");
    } else {
        const auto node = std::get<std::shared_ptr<const LslScriptDelegate>>(lsl_fixed_array_get(child_cells, 1));
        check(node && node->target == owner && !node->receiving_instance && node->source_method == "Work(integer)" &&
                  node->delegate_signature == "integer(integer)" && node->delegate_type_name == "Callback" &&
                  node->program_hash == cp->program_hash && !node->native_function.empty() &&
                  std::get<std::shared_ptr<const LslScriptDelegate>>(named_reference(*cp, names, "held")) == node,
              "Nested global delegate/source/receiving-owner identity differs");
    }
    if (suspended) {
        const auto &frames = expected.get("frames").array;
        check(frames.size() == 1 && frames[0].get("function").text == "default state_entry" &&
                  network::osd_integer(frames[0].get("slots")) == 2 && cp->call_stack.empty(),
              "Original/native Sleep frame inventory differs");
    }
}

#include "route_engine.inc"
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected immutable250 nested reference root");
        const std::filesystem::path root = argv[1];
        verify_manifest(root, "417302661040a1ad82b157244801dee4a95fca7ef5e6c290e57624cea0b124df");
        unsigned passed = 0, fresh = 0;
        for (const auto &platform : {"windows", "linux"})
            for (const auto &name : {"interface_nested", "delegate_nested"}) {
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
        std::cout << "RESULT " << passed << "/16 nested VM routes; " << fresh << "/4 FIRST fresh\n";
        return passed == 16 && fresh == 4 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
