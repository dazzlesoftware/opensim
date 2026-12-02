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

YEngineObjectRecord &before_invoke(YEngineObjectCode &object, unsigned distance) {
    auto &records = object.methods.at("default state_entry").records;
    for (std::size_t i = 0; i < records.size(); ++i)
        if (records[i].kind == YEngineObjectRecordKind::EmitExternalMethod && records[i].strings.size() >= 2 &&
            records[i].strings[0] == "Invoke") {
            while (distance) {
                check(i > 0, "Missing original virtual producer");
                if (records[--i].opcode)
                    --distance;
            }
            return records[i];
        }
    throw std::runtime_error("Original virtual Invoke not found");
}

void integer(YEngineObjectRecord &record, std::int32_t value) {
    record.kind = YEngineObjectRecordKind::EmitInteger;
    record.opcode = 0x20;
    record.integers = {value};
    record.strings.clear();
}

YEngineObjectRecord &producer_call(YEngineObjectCode &object, const std::string &name) {
    for (auto &record : object.methods.at("default state_entry").records)
        if (record.kind == YEngineObjectRecordKind::EmitInternalMethod &&
            record.strings == std::vector<std::string>{name})
            return record;
    throw std::runtime_error("Original completed producer call not found");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected phase53 original virtual receiver fixture root");
        unsigned passed = 0;
        for (const auto *platform : {"windows-final2", "linux-final3"})
            for (const auto *name :
                 {"global_explicit_arg", "local_explicit_arg", "computed_zero_arg", "computed_explicit_arg"}) {
                const std::string scenario = name;
                const bool argument = scenario != "computed_zero_arg";
                const bool computed = scenario.starts_with("computed");
                const bool global = scenario == "global_explicit_arg";
                const auto folder = std::filesystem::path(argv[1]) / platform / name;
                const auto source = read(folder / "source.lsl");
                const auto snapshot_wire = read(folder / "snapshot.bin");
                const auto object_wire = read(folder / "original.yobj");
                const auto original = decode_yengine_object_code(bytes(object_wire));
                check(original.has_value(), "Original virtual fixture rejected");
                const auto compiled = compile_lsl(source);
                check(bool(compiled), "Original virtual source rejected");
                using Mutation = std::function<void(YEngineObjectCode &, YEngineSnapshot &)>;
                const auto run = [&](std::string_view label, bool expected, const Mutation &mutate) {
                    auto object = *original;
                    auto snapshot = decode_yengine_snapshot(bytes(snapshot_wire));
                    check(snapshot.has_value(), "Original virtual snapshot rejected");
                    mutate(object, *snapshot);
                    LslHost host;
                    host.heap_limit_bytes = 100000000;
                    host.clock_ticks = host.monotonic_ticks = [] { return std::int64_t{638000000000000000LL}; };
                    LslInstance instance(compiled.program, LslContext{}, host);
                    check(instance.restore_yengine_snapshot(*snapshot, original->source_hash, source, object) ==
                              expected,
                          std::string(platform) + "/" + name + "/" + std::string(label) + ": admission differed");
                    ++passed;
                };
                run("unchanged original", true, [](auto &, auto &) {});
                run("slot substitution", false,
                    [&](auto &o, auto &) { integer(before_invoke(o, argument ? 4 : 3), 1); });
                run("receiver load substitution", false, [&](auto &o, auto &) {
                    integer(before_invoke(o, global ? 10 : argument ? 6 : 5), 0);
                });
                run("delegate cast substitution", false,
                    [&](auto &o, auto &) { before_invoke(o, argument ? 2 : 1).strings = {"sdt$$anondel$void()"}; });
                run("Invoke opcode substitution", false, [](auto &o, auto &) { before_invoke(o, 0).opcode = 0x28; });
                run("captured override substitution", false, [&](auto &, auto &s) {
                    check(s.managed_frames.back().function == (argument ? "Derived.Step(integer)" : "Derived.Step()"),
                          "Unexpected captured override");
                    s.managed_frames.back().function = argument ? "Base.Step(integer)" : "Base.Step()";
                });
                if (argument) {
                    run("argument load substitution", false, [](auto &o, auto &) { integer(before_invoke(o, 1), 3); });
                    run("argument source call substitution", false,
                        [](auto &o, auto &) { producer_call(o, "Arg(integer)").strings = {"Receiver()"}; });
                    run("argument source coordinate substitution", false,
                        [](auto &o, auto &) { ++producer_call(o, "Arg(integer)").location.column; });
                }
                if (computed) {
                    run("receiver source call substitution", false,
                        [](auto &o, auto &) { producer_call(o, "Receiver()").strings = {"Derived.$new()"}; });
                    run("receiver source coordinate substitution", false,
                        [](auto &o, auto &) { ++producer_call(o, "Receiver()").location.column; });
                }
            }
        check(passed == 74, "Unexpected virtual receiver admission control inventory");
        std::cout << "Virtual receiver admission " << passed << "/74\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
