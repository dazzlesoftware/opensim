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

YEngineObjectRecord &conversion(YEngineObjectCode &object) {
    YEngineObjectRecord *found = nullptr;
    for (auto &record : object.methods.at("default state_entry").records)
        if (record.kind == YEngineObjectRecordKind::EmitExternalMethod &&
            record.strings == std::vector<std::string>{"IntegerToString", "typecast", "int"}) {
            check(!found, "Ambiguous original inline conversion");
            found = &record;
        }
    check(found != nullptr, "Missing original inline conversion");
    return *found;
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected original inheritance layout fixture root");
        unsigned positives = 0, rejections = 0;
        for (const auto *platform : {"windows", "linux"}) {
            const auto folder = std::filesystem::path(argv[1]) / platform / "derived_string_sleep_hides_base";
            const auto source = read(folder / "source.lsl");
            const auto snapshot_wire = read(folder / "snapshot.bin");
            const auto object_wire = read(folder / "original.yobj");
            const auto original = decode_yengine_object_code(bytes(object_wire));
            const auto snapshot = decode_yengine_snapshot(bytes(snapshot_wire));
            const auto compiled = compile_lsl(source);
            check(original && snapshot && bool(compiled), "Original inline conversion fixture rejected");
            LslHost host;
            host.heap_limit_bytes = 100000000;
            host.clock_ticks = host.monotonic_ticks = [] { return std::int64_t{638000000000000000LL}; };
            LslInstance instance(compiled.program, LslContext{}, host);
            check(instance.restore_yengine_snapshot(*snapshot, original->source_hash, source, *original),
                  "Unchanged inline conversion import rejected");
            ++positives;
            const auto before = instance.checkpoint();
            check(before.has_value(), "Receiving checkpoint missing");
            const auto fingerprint = encode_lsl_checkpoint(*before);
            using Mutation = std::function<void(YEngineObjectRecord &)>;
            const auto reject = [&](const Mutation &mutate) {
                auto altered = *original;
                mutate(conversion(altered));
                check(!instance.restore_yengine_snapshot(*snapshot, original->source_hash, source, altered),
                      "Malformed inline conversion was admitted");
                const auto after = instance.checkpoint();
                check(after && encode_lsl_checkpoint(*after) == fingerprint,
                      "Rejected inline conversion mutated receiver state");
                ++rejections;
            };
            reject([](auto &record) { record.strings[0] = "UnknownToString"; });
            reject([](auto &record) { record.strings[1] = "xmrinst"; });
            reject([](auto &record) { record.strings[2] = "double"; });
            reject([](auto &record) { record.strings.push_back("int"); });
            reject([](auto &record) { record.opcode = 0x6f; });
        }
        check(positives == 2 && rejections == 10, "Inline conversion control inventory changed");
        std::cout << "Inline conversion continuation: 2 valid imports, 10 atomic malformed-state rejections\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
