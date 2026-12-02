// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#define main first_body_baseline_main
#include "first_body_baseline.inc"
#undef main
#include "opensim/script/yengine_continuation.hpp"

int main(int argc, char **argv) {
    try {
        check(first_body_baseline_main(argc, argv) == 0, "Mandatory first-body routes/fresh proof failed");
        const std::filesystem::path root = argv[1];
        const auto proof = network::parse_osd_json(read(root / "verification.json"));
        unsigned healthy = 0, rejected = 0;
        for (const auto &row : proof.get("cases").array) {
            const auto folder = root / row.get("platform").text / row.get("name").text;
            path(folder, row, 3);
            ++healthy;
            const auto source = read(folder / "source.lsl");
            const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
            const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
            const auto object = decode_yengine_object_code(bytes(read(folder / "original.yobj")));
            check(snapshot && object, "First-body fixture decode failed");
            const auto analyzed = analyze_yengine_continuations(*object);
            const auto &caller = analyzed.methods.at("default state_entry");
            const YEngineSavedSlot *temporary = nullptr, *heap = nullptr;
            for (const auto &slot : caller.slots) {
                if (slot.role == YEngineSavedRole::Temporary && slot.type == "string") {
                    check(!temporary, "Ambiguous first-body key temporary");
                    temporary = &slot;
                }
                if (slot.role == YEngineSavedRole::Heap)
                    heap = &slot;
            }
            check(temporary && heap && temporary->definition_records.size() == 1,
                  "Measured first-body temporary/heap absent");
            const auto definition = temporary->definition_records[0];
            check(definition >= 6, "First-body key producer prefix absent");
            const auto instance = definition - 5, prologue = definition - 6;
            const auto &original = object->methods.at("default state_entry").records;
            check(original[prologue].kind == YEngineObjectRecordKind::EmitExternalMethod &&
                      original[prologue].strings == std::vector<std::string>{"CheckRunStack", "xmrinst"},
                  "Measured first-body stack prologue changed");
            const auto compiled = compile_lsl(source);
            check(bool(compiled), "First-body source compile failed");
            const auto reject = [&](const std::string &label, const std::function<void(YEngineObjectCode &)> &mutate) {
                auto changed = *object;
                mutate(changed);
                unsigned sleeps = 0;
                LslHost host;
                host.heap_limit_bytes = 100000000;
                host.clock_ticks = host.monotonic_ticks = [] { return 638000000000000000LL; };
                host.request_sleep = [&](std::int32_t) { ++sleeps; };
                LslInstance vm(compiled.program, {}, host);
                const auto before = vm.checkpoint();
                check(before.has_value(), "First-body rejection baseline absent");
                const auto fingerprint = encode_lsl_checkpoint(*before);
                check(!vm.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, changed),
                      "Malformed first-body prologue admitted: " + label);
                const auto after = vm.checkpoint();
                check(after && after->script_instance_owner == before->script_instance_owner &&
                          encode_lsl_checkpoint(*after) == fingerprint && sleeps == 0,
                      "First-body rejection changed state/owner or executed API: " + label);
                ++rejected;
            };
            reject("prologue method", [&](auto &changed) {
                changed.methods.at("default state_entry").records[prologue].strings[0] = "WrongStack";
            });
            reject("prologue owning type", [&](auto &changed) {
                changed.methods.at("default state_entry").records[prologue].strings[1] = "wrongowner";
            });
            reject("prologue coordinate", [&](auto &changed) {
                ++changed.methods.at("default state_entry").records[prologue].location.column;
            });
            reject("first Instance coordinate", [&](auto &changed) {
                ++changed.methods.at("default state_entry").records[instance].location.column;
            });
            reject("first Instance wrong role", [&](auto &changed) {
                changed.methods.at("default state_entry").records[instance].integers = {heap->number};
            });
        }
        check(healthy == 2 && rejected == 10, "First-body controls incomplete");
        std::cout << "RESULT " << healthy << "/2 healthy original imports; " << rejected
                  << "/10 atomic-owner prologue rejections\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
