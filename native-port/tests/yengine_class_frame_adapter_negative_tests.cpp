// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/yengine_object_code.hpp"
#include <functional>
#include <iostream>

using namespace utf16_test;
using namespace opensim::script;

namespace {
std::span<const std::uint8_t> bytes(const std::string &text) {
    return {reinterpret_cast<const std::uint8_t *>(text.data()), text.size()};
}

// Relative opcode indices deliberately exclude declaration records, matching
// the original writer's portable records rather than disassembly offsets.
YEngineObjectRecord &preceding(YEngineObjectCode &object, bool virtual_call, unsigned distance) {
    auto &method = object.methods.at(virtual_call ? "default state_entry" : "Derived.$ctor(integer)");
    for (std::size_t i = 0; i < method.records.size(); ++i) {
        const auto &record = method.records[i];
        const bool match = virtual_call
                               ? record.kind == YEngineObjectRecordKind::EmitExternalMethod &&
                                     record.strings == std::vector<std::string>{"Invoke", "sdt$$anondel$integer()"}
                               : record.kind == YEngineObjectRecordKind::EmitInternalMethod &&
                                     record.strings == std::vector<std::string>{"Base.$ctor(integer)"};
        if (!match)
            continue;
        while (distance) {
            check(i > 0, "Missing original call producer");
            --i;
            if (method.records[i].opcode)
                --distance;
        }
        return method.records[i];
    }
    throw std::runtime_error("Original call producer not found");
}

void integer(YEngineObjectRecord &record, std::int32_t value) {
    record.kind = YEngineObjectRecordKind::EmitInteger;
    record.opcode = 0x20;
    record.integers = {value};
    record.strings.clear();
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected phase51 original inheritance fixture root");
        unsigned passed = 0;
        for (const auto *platform : {"windows-final", "linux-final"})
            for (bool virtual_call : {false, true}) {
                const auto folder = std::filesystem::path(argv[1]) / platform /
                                    (virtual_call ? "virtual_method_sleep" : "base_constructor_sleep");
                const auto source = read(folder / "source.lsl");
                const auto snapshot_wire = read(folder / "snapshot.bin");
                const auto object_wire = read(folder / "original.yobj");
                const auto original = decode_yengine_object_code(bytes(object_wire));
                check(original.has_value(), "Original object fixture rejected");
                const auto compiled = compile_lsl(source);
                check(bool(compiled), "Original inheritance source rejected");
                using Mutation = std::function<void(YEngineObjectCode &, YEngineSnapshot &)>;
                const auto run = [&](std::string_view name, bool accepted, const Mutation &mutate) {
                    auto object = *original;
                    auto snapshot = decode_yengine_snapshot(bytes(snapshot_wire));
                    check(snapshot.has_value(), "Original snapshot fixture rejected");
                    mutate(object, *snapshot);
                    LslHost host;
                    host.heap_limit_bytes = 100000000;
                    host.clock_ticks = host.monotonic_ticks = [] { return std::int64_t{638000000000000000LL}; };
                    LslInstance instance(compiled.program, LslContext{}, host);
                    check(instance.restore_yengine_snapshot(*snapshot, original->source_hash, source, object) ==
                              accepted,
                          std::string(platform) + "/" + std::string(name) + ": admission differed");
                    ++passed;
                };
                run("unmodified original", true, [](auto &, auto &) {});
                if (virtual_call) {
                    run("virtual slot", false, [](auto &o, auto &) { integer(preceding(o, true, 3), 1); });
                    run("virtual receiver global", false, [](auto &o, auto &) { integer(preceding(o, true, 6), 0); });
                    run("virtual cast signature", false,
                        [](auto &o, auto &) { preceding(o, true, 1).strings = {"sdt$$anondel$void()"}; });
                    run("virtual Invoke opcode", false, [](auto &o, auto &) { preceding(o, true, 0).opcode = 0x28; });
                    run("virtual Invoke declaring type", false,
                        [](auto &o, auto &) { preceding(o, true, 0).strings = {"Invoke", "sdt$$anondel$void()"}; });
                    run("virtual receiver field", false,
                        [](auto &o, auto &) { preceding(o, true, 4).strings[1] = "sdtcClass"; });
                    run("virtual source binding", false,
                        [](auto &o, auto &) { o.types.at("Derived").bindings.at(0).method = "Base.Step()"; });
                    run("virtual captured target", false, [](auto &, auto &s) {
                        check(s.managed_frames.back().function == "Derived.Step()", "Unexpected original target");
                        s.managed_frames.back().function = "Base.Step()";
                    });
                } else {
                    run("parent ctor receiver", false, [](auto &o, auto &) { preceding(o, false, 2).opcode = 0x03; });
                    run("parent ctor argument producer", false,
                        [](auto &o, auto &) { integer(preceding(o, false, 1), 0); });
                    run("parent ctor direct callee", false,
                        [](auto &o, auto &) { preceding(o, false, 0).strings = {"Derived.$ctor(integer)"}; });
                    run("parent ctor class ABI", false, [](auto &o, auto &) {
                        o.methods.at("Derived.$ctor(integer)").arguments.at(0).type = "xmrsuper";
                    });
                    run("parent ctor ancestry", false,
                        [](auto &o, auto &) { o.types.at("Derived").base_type.clear(); });
                }
            }
        check(passed == 30, "Unexpected class frame admission check count");
        std::cout << "Class frame adapter admission: " << passed << "/30\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
