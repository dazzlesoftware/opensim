// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "class_array_context_support.inc"

namespace {
std::vector<std::string> globals_for(const std::string &name) {
    if (name == "ordinary_nested")
        return {"values",  "arrayAlias", "child", "childAlias", "missingChild", "held",  "alias",
                "missing", "flat",       "total", "result",     "calls",        "after", "sleeps"};
    if (name == "interface_rank2")
        return {"values", "arrayAlias", "held",   "view",  "alias", "missing",
                "flat",   "total",      "result", "calls", "after", "sleeps"};
    return {"values", "arrayAlias", "held", "alias", "missing", "flat", "total", "result", "calls", "after", "sleeps"};
}

void retained_state(LslInstance &vm, const network::Value &expected, const std::string &name,
                    const std::shared_ptr<const LslScriptInstanceTarget> &owner, bool suspended) {
    const auto cp = vm.checkpoint();
    check(cp && owner && cp->script_instance_owner == owner && cp->program_hash == owner->script_source_hash(),
          "Receiving instance/source owner differs");
    const auto names = globals_for(name);
    check(cp->globals.size() == names.size(), "Ranked reference global inventory differs");
    GraphComparison graph;
    graph.receiving_owner = owner;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto &observed = expected.get("globals").get(names[i]);
        graph.value(cp->globals[i], observed, names[i]);
        exact_class_array_nulls(cp->globals[i], observed, names[i]);
    }
    heap(vm, *cp, expected, "ranked/nested reference arrays");
    const auto outer = std::get<Class>(named_reference(*cp, names, "values"));
    check(outer && outer->descriptor && outer->descriptor->source_hash == cp->program_hash &&
              std::get<Class>(named_reference(*cp, names, "arrayAlias")) == outer,
          "Outer array source/alias identity differs");
    const bool nested = name == "ordinary_nested";
    const auto backing = std::get<Array>(outer->instance_arrays[5].at(0));
    check(backing && backing->kind == LslFixedArrayKind::Object && lsl_fixed_array_size(backing) == (nested ? 3u : 6u),
          "Physical Object backing shape differs");
    if (nested) {
        const auto child = std::get<Class>(named_reference(*cp, names, "child"));
        check(outer->descriptor->canonical_name == "Item[][]" && outer->descriptor->array_rank == 1 && child &&
                  child->descriptor && child->descriptor->canonical_name == "Item[]" &&
                  child->descriptor->source_hash == cp->program_hash && child->descriptor->array_rank == 1 &&
                  std::get<Class>(named_reference(*cp, names, "childAlias")) == child &&
                  std::get<Class>(lsl_fixed_array_get(backing, 0)) == child &&
                  std::get<Class>(lsl_fixed_array_get(backing, 1)) == child &&
                  std::holds_alternative<LslNullObject>(lsl_fixed_array_get(backing, 2)),
              "Nested shared child/default-null identity differs");
        const auto cells = std::get<Array>(child->instance_arrays[5].at(0));
        check(cells && lsl_fixed_array_size(cells) == 2 &&
                  std::holds_alternative<LslNullObject>(lsl_fixed_array_get(cells, 0)) &&
                  std::get<Class>(lsl_fixed_array_get(cells, 1)) ==
                      std::get<Class>(named_reference(*cp, names, "held")) &&
                  std::get<Class>(named_reference(*cp, names, "held")) ==
                      std::get<Class>(named_reference(*cp, names, "alias")),
              "Nested element/default-null aliases differ");
    } else {
        check(outer->descriptor->array_rank == 2 && outer->instance_arrays[3].size() == 2 &&
                  std::get<std::int32_t>(outer->instance_arrays[3][0]) == 2 &&
                  std::get<std::int32_t>(outer->instance_arrays[3][1]) == 3,
              "Rank-two dimension vector differs");
        for (std::size_t i = 0; i < 5; ++i)
            check(std::holds_alternative<LslNullObject>(lsl_fixed_array_get(backing, i)),
                  "Rank-two default-null cell differs");
        check(identity_pointer(lsl_fixed_array_get(backing, 5)) ==
                  identity_pointer(named_reference(*cp, names, "alias")),
              "Rank-two stored element alias differs");
    }
    if (suspended) {
        const auto &frames = expected.get("frames").array;
        check(frames.size() == 1 && frames[0].get("function").text == "default state_entry" &&
                  network::osd_integer(frames[0].get("slots")) == 2 && cp->call_stack.empty(),
              "Source Sleep caller frame inventory differs");
        check(std::ranges::none_of(cp->locals, [](const auto &value) { return std::holds_alternative<Class>(value); }),
              "Unexpected retained local array root");
    }
}

#include "route_engine.inc"
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected immutable239 ranked/nested reference root");
        const std::filesystem::path root = argv[1];
        verify_manifest(root, "747942888dbaebeb047b21341cb6e547bb55f9d7f751eaf18dc0fd5aa078f031");
        unsigned passed = 0, fresh = 0;
        for (const auto &platform : {"windows", "linux"})
            for (const auto &name : {"ordinary_rank2", "interface_rank2", "delegate_rank2", "ordinary_nested"}) {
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
        std::cout << "RESULT " << passed << "/32 ranked/nested VM routes; " << fresh << "/8 FIRST fresh\n";
        return passed == 32 && fresh == 8 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
