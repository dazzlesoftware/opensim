// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "semantic_support.inc"

namespace {
void context_controls() {
    const YEngineManagedRef raw_null = std::make_shared<YEngineManagedValue>();
    check(raw_null && raw_null->kind == YEngineManagedValue::Kind::Null &&
              std::holds_alternative<std::monostate>(raw_null->value),
          "Context probe must use a real managed Null node");
    const auto projects_null = [&](YEngineReferenceProjection projection) {
        const auto result = projection.project(raw_null, YEngineReferenceType::Object);
        return result && std::holds_alternative<LslNullObject>(*result);
    };
    check(supported_lsl_generated_array_descriptor("integer[]", "integer", 1) &&
              !supported_lsl_generated_array_descriptor("Reader[]", "Reader", 1) &&
              !supported_lsl_generated_array_descriptor("Callback[]", "Callback", 1),
          "Contextless primitive-only authority changed");
    YEngineReferenceProjection empty;
    check(projects_null(empty), "Empty-map old null behavior changed");
    const std::string hash(32, 'a');
    auto declaration = std::make_shared<LslDelegateTypeDescriptor>();
    declaration->source_hash = hash;
    declaration->canonical_name = "Callback";
    declaration->delegate_signature = "integer(integer)";
    YEngineScriptClassProjectionContext good;
    good.script_source_hash = hash;
    good.source_delegate_types.emplace("Callback", declaration);
    good.delegate_types.emplace("Callback", declaration->delegate_signature);
    check(projects_null(YEngineReferenceProjection(good)), "Healthy source descriptor context rejected");
    auto unused = good;
    unused.delegate_types.clear();
    check(projects_null(YEngineReferenceProjection(unused)),
          "Unused source alias incorrectly required a raw declaration");
    for (unsigned mutation = 0; mutation < 7; ++mutation) {
        auto context = good;
        auto changed = std::make_shared<LslDelegateTypeDescriptor>(*declaration);
        context.source_delegate_types["Callback"] = changed;
        if (mutation == 0)
            context.script_source_hash = "bad";
        else if (mutation == 1)
            changed->source_hash = std::string(32, 'b');
        else if (mutation == 2)
            changed->canonical_name = "Other";
        else if (mutation == 3)
            changed->delegate_signature.clear();
        else if (mutation == 4)
            context.source_delegate_types["Callback"].reset();
        else if (mutation == 5)
            context.delegate_types["Callback"] = "string(integer)";
        else {
            context.source_delegate_types.clear();
            changed->canonical_name = "Callback[]";
            context.source_delegate_types.emplace("Callback[]", changed);
        }
        check(!YEngineReferenceProjection(context).project(raw_null, YEngineReferenceType::Object),
              "Malformed source descriptor context admitted");
    }
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 4, "Expected immutable148, immutable227 and235 controls roots");
        const std::filesystem::path baseline = argv[1], contexts = argv[2], controls = argv[3];
        verify_manifest(baseline, "b15557a86a2da0217b39083909db6f1b09781a3d7c726e09b0933d0bfc220a53");
        verify_manifest(contexts, "5409103c032beb71d8d5d2e72371ef3702cc1871488770a736aeeb9f462d1616");
        const auto inventory_bytes = read(controls / "inventory.json");
        check(framework::sha256_hex(inventory_bytes) ==
                  "c1f9666803614f6e41e2b856a37e895e8d141b1b3362107eaa02d97ac2422691",
              "Frozen wire inventory changed");
        const auto inventory = network::parse_osd_json(inventory_bytes);
        std::set<std::string> healthy;
        unsigned negatives = 0;
        for (const auto &row : inventory.get("cases").array) {
            const auto &root = row.get("reference").text == "148" ? baseline : contexts;
            const auto platform = row.get("platform").text, name = row.get("name").text;
            const auto folder = root / platform / name;
            if (healthy.insert(row.get("reference").text + "/" + platform + "/" + name).second) {
                first_fresh(root, platform, name);
                route(folder, name, 3);
            }
            const auto payload = read(controls / row.get("path").text);
            check(framework::sha256_hex(payload) == row.get("sha256").text, "Real wire mutant changed");
            const auto object = decode_yengine_object_code(bytes(payload));
            check(object.has_value(), "Serialized negative failed public decode");
            const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
            const auto source = read(folder / "source.lsl");
            const auto compiled = compile_lsl(source);
            const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
            check(bool(compiled) && snapshot, "Healthy source/snapshot changed");
            unsigned apis = 0;
            LslHost host;
            host.heap_limit_bytes = 100000000;
            host.clock_ticks = host.monotonic_ticks = [] { return 638000000000000000LL; };
            host.request_sleep = [&](std::int32_t) { ++apis; };
            LslInstance vm(compiled.program, {}, host);
            const auto before = vm.checkpoint();
            check(before.has_value(), "Atomic baseline checkpoint missing");
            const auto owner = before->script_instance_owner;
            const auto fingerprint = encode_lsl_checkpoint(*before);
            check(!vm.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *object),
                  "Malformed source array admitted: " + row.get("label").text);
            const auto after = vm.checkpoint();
            check(after && after->script_instance_owner == owner && encode_lsl_checkpoint(*after) == fingerprint &&
                      apis == 0,
                  "Rejected source array changed bytes/actual owner or executed API");
            ++negatives;
        }
        context_controls();
        std::cout << "RESULT " << healthy.size() << "/12 healthy FIRST-fresh/import groups; " << negatives
                  << "/116 real-wire atomic rejections; context controls passed\n";
        return healthy.size() == 12 && negatives == 116 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
