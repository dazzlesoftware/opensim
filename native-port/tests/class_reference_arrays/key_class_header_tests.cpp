// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#define main preserved_first_body_main
#include "first_body_baseline.inc"
#undef main
#include <algorithm>
#include "opensim/script/yengine_continuation.hpp"
#include "opensim/framework/identity.hpp"

namespace {
void header_rejections(const std::filesystem::path &folder, const network::Value &row, unsigned &healthy,
                       unsigned &rejected) {
    path(folder, row, 3); // No rejection count before this exact original import wakes.
    ++healthy;
    const auto source = read(folder / "source.lsl");
    const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
    const auto object = decode_yengine_object_code(bytes(read(folder / "original.yobj")));
    const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
    check(object && snapshot, "Original key/header decode failed");
    // This source and its full manifest are pinned above. The single trusted
    // ordinary declaration is Unused { public integer marker; }, never a raw
    // descriptor inferred from mutated input.
    auto descriptor = std::make_shared<LslScriptClassDescriptor>();
    descriptor->source_hash = framework::md5(source);
    descriptor->canonical_name = "Unused";
    descriptor->class_index = 0;
    descriptor->instance_sizes[3] = 1;
    YEngineOrdinaryClassContinuationContext context;
    context.object_source_hash = object->source_hash;
    context.source_hash = descriptor->source_hash;
    context.classes.emplace(object->types.at("Unused").index, descriptor);
    const auto analyzed = analyze_yengine_continuations(*object, {}, context);
    const auto &caller = analyzed.methods.at("default state_entry");
    check(caller.supported, "Source-bound header continuation analysis rejected");
    const YEngineSavedSlot *temporary = nullptr, *heap_slot = nullptr;
    for (const auto &slot : caller.slots) {
        if (slot.role == YEngineSavedRole::Temporary && slot.type == "string") {
            check(!temporary, "Ambiguous key producer temporary");
            temporary = &slot;
        }
        if (slot.role == YEngineSavedRole::Heap)
            heap_slot = &slot;
    }
    check(temporary && heap_slot && temporary->definition_records.size() == 1,
          "Genuine first-body producer slots missing");
    const auto definition = temporary->definition_records.front();
    check(definition >= 6, "Genuine first-body producer prefix missing");
    const auto instance = definition - 5, prologue = definition - 6;
    const auto &records = object->methods.at("default state_entry").records;
    check(records[prologue].kind == YEngineObjectRecordKind::EmitExternalMethod &&
              records[prologue].strings == std::vector<std::string>{"CheckRunStack", "xmrinst"} &&
              records[prologue].location.line == 14 && records[prologue].location.column == 4 &&
              records[instance].location.line == 14 && records[instance].location.column == 4,
          "Genuine original header source positions changed");
    const auto compiled = compile_lsl(source);
    check(bool(compiled), "Original header source rejected");
    const auto reject = [&](const std::string &label, const std::function<void(YEngineObjectCode &)> &mutate) {
        auto changed = *object;
        mutate(changed);
        unsigned apis = 0;
        LslHost host;
        host.heap_limit_bytes = 100000000;
        host.clock_ticks = host.monotonic_ticks = [] { return 638000000000000000LL; };
        host.request_sleep = [&](std::int32_t) { ++apis; };
        LslInstance vm(compiled.program, {}, host);
        const auto before = vm.checkpoint();
        check(before.has_value(), "Header rejection baseline checkpoint absent");
        const auto owner = before->script_instance_owner;
        const auto fingerprint = encode_lsl_checkpoint(*before);
        check(!vm.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, changed),
              "Malformed source/header admitted: " + label);
        const auto after = vm.checkpoint();
        check(after && after->script_instance_owner == owner && encode_lsl_checkpoint(*after) == fingerprint &&
                  apis == 0,
              "Header rejection changed VM/owner or executed API");
        ++rejected;
    };
    reject("CheckRunStack method",
           [&](auto &value) { value.methods.at("default state_entry").records[prologue].strings[0] = "WrongStack"; });
    reject("CheckRunStack owner",
           [&](auto &value) { value.methods.at("default state_entry").records[prologue].strings[1] = "wrongowner"; });
    reject("CheckRunStack source coordinate",
           [&](auto &value) { ++value.methods.at("default state_entry").records[prologue].location.column; });
    reject("first Instance source coordinate",
           [&](auto &value) { ++value.methods.at("default state_entry").records[instance].location.column; });
    reject("first Instance role", [&](auto &value) {
        value.methods.at("default state_entry").records[instance].integers = {heap_slot->number};
    });
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected genuine phase196 first-body class-lowering reference root");
        const std::filesystem::path root = argv[1];
        check(framework::sha256_hex(read(root / "manifest.json")) ==
                  "8113ffe2eafe9e57c68e64bf6464509f0daf989ae6ce6a622d69967b4d70e2d0",
              "Original header reference manifest changed");
        const auto manifest = network::parse_osd_json(read(root / "manifest.json"));
        for (const auto &file : manifest.get("files").array)
            check(framework::sha256_hex(read(root / file.get("path").text)) == file.get("sha256").text,
                  "Published original source/object/state changed");
        const auto proof = network::parse_osd_json(read(root / "verification.json"));
        check(proof.get("observations").array.size() == 2, "Original header proof inventory differs");
        unsigned passed = 0, fresh = 0, healthy = 0, rejected = 0;
        for (auto row : proof.get("observations").array) {
            const auto platform = row.get("platform").text;
            const auto name = row.get("name").text;
            const auto folder = root / platform / name;
            const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
            const auto imported = network::parse_osd_json(read(root / (platform + "-fresh") / name / "metadata.json"));
            check(imported.get("imported_capture").boolean && metadata.get("accepted").boolean &&
                      metadata.get("suspended").boolean && metadata.get("migrated").boolean &&
                      imported.get("source_hash").text == metadata.get("source_hash").text &&
                      read(root / (platform + "-fresh") / name / "source.lsl") == read(folder / "source.lsl") &&
                      network::osd_json(imported.get("initial_exception")) == "null" &&
                      network::osd_json(metadata.get("resume_exception")) == "null" &&
                      network::osd_json(imported.get("initial").get("globals")) ==
                          network::osd_json(metadata.get("final").get("globals")),
                  "Independent original FIRST fresh outcome differs");
            for (const auto field : {"heap_used", "arrays_heap_used", "locals_heap_used"})
                check(imported.get("initial").get(field).kind == network::Value::Kind::Integer &&
                          network::osd_integer(imported.get("initial").get(field)) ==
                              network::osd_integer(metadata.get("final").get(field)),
                      "FIRST fresh ledger differs");
            check(std::ranges::count_if(metadata.get("class_metadata").array,
                                        [](const auto &type) { return type.get("name").text == "Unused"; }) == 1,
                  "Genuine original unused class metadata absent");
            ++fresh;
            // The full manifest above authenticates this file; adapt only the
            // observer row shape required by the unchanged first-body baseline.
            network::Value metadata_hash;
            metadata_hash.kind = network::Value::Kind::String;
            metadata_hash.text = framework::sha256_hex(read(folder / "metadata.json"));
            row.map.emplace("metadataSha256", std::move(metadata_hash));
            for (unsigned route = 0; route < 4; ++route) {
                try {
                    path(folder, row, route);
                    ++passed;
                    std::cout << "PASS " << platform << '/' << route << '\n';
                } catch (const std::exception &error) {
                    std::cout << "FAIL " << platform << '/' << route << ' ' << error.what() << '\n';
                }
            }
            header_rejections(folder, row, healthy, rejected);
        }
        std::cout << "RESULT " << passed << "/8 first-body lowering VM paths; " << fresh << "/2 FIRST fresh; "
                  << healthy << "/2 healthy header imports; " << rejected << "/10 atomic header rejections\n";
        return passed == 8 && fresh == 2 && healthy == 2 && rejected == 10 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
