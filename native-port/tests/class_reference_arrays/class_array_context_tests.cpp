// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "class_array_context_support.inc"

namespace {
void null_element_fault(const std::filesystem::path &folder) {
    const auto original = network::parse_osd_json(read(folder / "metadata.json"));
    check(original.get("accepted").boolean && !original.get("suspended").boolean && !original.get("migrated").boolean &&
              !std::filesystem::exists(folder / "snapshot.bin"),
          "Original normal fault incorrectly represented as a capture");
    check(original.get("initial_exception").get("type").text == "System.NullReferenceException" &&
              original.get("initial_exception").get("message").text ==
                  "Object reference not set to an instance of an object.",
          "Original null-element method fault changed");
    const auto compiled = compile_lsl(read(folder / "source.lsl"));
    check(bool(compiled), "Genuine null-element source rejected");
    unsigned sleeps = 0;
    LslHost host;
    host.clock_ticks = host.monotonic_ticks = [] { return 638000000000000000LL; };
    host.request_sleep = [&](std::int32_t) { ++sleeps; };
    LslInstance vm(compiled.program, LslContext{}, host);
    std::string fault;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = vm.run(1);
        check(result.status != LslRunStatus::Sleeping && result.status != LslRunStatus::Idle,
              "Null-element source slept or completed");
        if (result.status == LslRunStatus::Faulted) {
            fault = result.error;
            break;
        }
    }
    check(fault == "NullReferenceException: Object reference not set to an instance of an object." && sleeps == 0,
          "Null-element method fault or API boundary differs");
    check(!vm.checkpoint(), "Faulted VM unexpectedly exposed a restorable checkpoint");
    const auto view = vm.inspect_state();
    check(view.fault == fault && view.script_instance_owner, "Fault diagnostic unavailable");
    const auto &expected = original.get("initial");
    const std::vector<std::string> names{"values", "result", "after"};
    check(view.globals.size() == names.size(), "Faulted global inventory differs");
    GraphComparison graph;
    for (std::size_t index = 0; index < names.size(); ++index) {
        graph.value(view.globals[index], expected.get("globals").get(names[index]), names[index]);
        exact_class_array_nulls(view.globals[index], expected.get("globals").get(names[index]), names[index]);
    }
    check(view.global_heap_bytes == network::osd_integer(expected.get("arrays_heap_used")) &&
              view.local_heap_bytes == network::osd_integer(expected.get("locals_heap_used")) &&
              view.total_heap_bytes == network::osd_integer(expected.get("heap_used")) &&
              vm.heap_bytes_used() == view.total_heap_bytes,
          "Faulted global/local/total heap differs");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected phase155 reference root");
        const std::filesystem::path root = argv[1];
        verify_manifest(root, "71bc3d3ede267bd5fcb1280fe6d340251c52f81bd557830c4e7b0e543f2b9de4");
        unsigned passed = 0, fresh = 0, faults = 0;
        for (const auto &platform : {"windows", "linux"}) {
            for (const auto &name : {"local_array", "array_parameter", "class_array_field"}) {
                first_fresh(root, platform, name);
                ++fresh;
                const auto folder = root / platform / name;
                const auto original = network::parse_osd_json(read(folder / "metadata.json"));
                for (const auto &stage : {"initial", "after_load"}) {
                    const auto &state = original.get(stage);
                    const auto id = network::osd_integer(state.get("globals").get("arrayAlias").get("reference_id"));
                    unsigned aliases = 0;
                    for (const auto &frame : state.get("frames").array)
                        for (const auto &slot : frame.get("slot_values").array)
                            if (slot.get("type").text == "script_class_reference" &&
                                network::osd_integer(slot.get("reference_id")) == id)
                                ++aliases;
                    const unsigned expected = std::string(name) == "local_array"       ? 1u
                                              : std::string(name) == "array_parameter" ? 2u
                                                                                       : 0u;
                    check(aliases == expected, "Genuine original retained frame/global alias count changed");
                }
                for (unsigned route = 0; route < 4; ++route) {
                    try {
                        class_array_route(folder, original, name, route);
                        ++passed;
                        std::cout << "PASS " << platform << '/' << name << '/' << route << '\n';
                    } catch (const std::exception &error) {
                        std::cout << "FAIL " << platform << '/' << name << '/' << route << ' ' << error.what() << '\n';
                    }
                }
            }
            try {
                null_element_fault(root / platform / "default_null_method");
                ++faults;
                std::cout << "PASS " << platform << "/normal-null-element-fault\n";
            } catch (const std::exception &error) {
                std::cout << "FAIL " << platform << "/normal-null-element-fault " << error.what() << '\n';
            }
        }
        std::cout << "RESULT " << passed << "/24 storage VM paths; " << fresh << "/6 FIRST fresh; " << faults
                  << "/2 normal null-element faults\n";
        return passed == 24 && fresh == 6 && faults == 2 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
