// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_script_delegate.hpp"
#include "opensim/script/yengine_reference_projection.hpp"
#include "opensim/script/yengine_continuation.hpp"
#include <algorithm>
#include <iostream>
using namespace utf16_test;

namespace {
using Kind = YEngineManagedValue::Kind;
using Delegate = std::shared_ptr<const LslScriptDelegate>;

std::span<const std::uint8_t> bytes(const std::string &value) {
    return {reinterpret_cast<const std::uint8_t *>(value.data()), value.size()};
}

YEngineManagedRef global(const YEngineSnapshot &snapshot, const YEngineObjectCode &object, std::string_view name) {
    for (const auto &entry : object.globals)
        if (entry.name == name) {
            check(entry.type == "iarObjects", "Delegate escaped original Object global lane");
            return std::get<YEngineManagedArray>(snapshot.managed_globals[5]->value).at(entry.index);
        }
    throw std::runtime_error("Missing delegate global");
}

YEngineManagedRef changed(const YEngineManagedRef &raw, const std::function<void(YEngineManagedDelegate &)> &mutate) {
    auto result = std::make_shared<YEngineManagedValue>(*raw);
    mutate(std::get<YEngineManagedDelegate>(result->value));
    return result;
}

void one(const std::filesystem::path &root, const std::string &platform, const std::string &name,
         std::string_view proof_hash, std::string_view manifest_hash) {
    check(framework::sha256_hex(read(root / "verification.json")) == proof_hash, "Original proof changed");
    check(framework::sha256_hex(read(root / "manifest.json")) == manifest_hash, "Original manifest changed");
    const auto manifest = network::parse_osd_json(read(root / "manifest.json"));
    check(!manifest.get("files").map.empty(), "Original file inventory absent");
    // Keep the parsed owner alive while iterating its map. Both original proof
    // schemas publish exact file hashes here, including fresh-process records.
    for (const auto &[relative, expected] : manifest.get("files").map)
        check(framework::sha256_hex(read(root / relative)) == expected.text, "Original manifest file changed");
    const auto proof = network::parse_osd_json(read(root / "verification.json"));
    const network::Value *row = nullptr;
    for (const auto &candidate : proof.get("cases").array)
        if (candidate.get("platform").text == platform && candidate.get("name").text == name) {
            check(!row, "Ambiguous frozen source proof row");
            row = &candidate;
        }
    check(row, "Missing frozen source proof row");
    const auto folder = root / platform / name;
    const auto wire = read(folder / "snapshot.bin");
    const auto object_wire = read(folder / "original.yobj");
    const auto relative = platform + "/" + name + "/";
    check(framework::sha256_hex(wire) == manifest.get("files").get(relative + "snapshot.bin").text &&
              framework::sha256_hex(object_wire) == manifest.get("files").get(relative + "original.yobj").text,
          "Original fixture bytes changed");
    const auto original = network::parse_osd_json(read(folder / "metadata.json"));
    const auto imported = network::parse_osd_json(read(root / (platform + "-fresh") / name / "metadata.json"));
    check(original.get("accepted").boolean && original.get("suspended").boolean && original.get("migrated").boolean &&
              imported.get("accepted").boolean && imported.get("imported_capture").boolean,
          "Original capture/fresh process import was not executed");
    check(original.get("resume_exception").kind != network::Value::Kind::Map &&
              imported.get("initial_exception").kind != network::Value::Kind::Map,
          "Original healthy fixture/fresh import faulted");
    for (const auto field : {"calls", "result", "after"})
        check(network::osd_integer(original.get("final").get("globals").get(field).get("value")) ==
                  network::osd_integer(imported.get("initial").get("globals").get(field).get("value")),
              "Original independent fresh import outcome differs");
    check(framework::sha256_hex(read(folder / "source.lsl")) ==
              framework::sha256_hex(read(root / (platform + "-fresh") / name / "source.lsl")),
          "Original fresh import source differs");
    const auto snapshot = decode_yengine_snapshot(bytes(wire));
    const auto object = decode_yengine_object_code(bytes(object_wire));
    check(snapshot && object, "Original fixture decode failed");
    YEngineManagedRef raw;
    if (name == "named_local") {
        for (const auto &frame : snapshot->managed_frames)
            if (frame.function == "Echo()")
                raw = std::get<YEngineManagedArray>(frame.slots->value).at(0);
    } else
        raw = global(*snapshot, *object, "held");
    check(raw && raw->kind == Kind::Delegate, "Measured delegate node absent");
    // Inert synthetic helper authority tests the public projection only. The
    // private source-bound context and execution are separate VM-suite checks.
    YEngineScriptClassProjectionContext context;
    context.script_source_hash = std::string(32, 'a');
    context.delegate_types.emplace("Callback", "integer(integer)");
    context.script_delegate_bindings.emplace(
        "Work(integer)", YEngineGlobalDelegateProjectionBinding{"Work(integer)", "integer(integer)", "fixture::Work"});
    YEngineReferenceProjection projection(context);
    const auto first = projection.project(raw, YEngineReferenceType::Delegate);
    const auto boxed = projection.project(raw, YEngineReferenceType::Object);
    check(first && boxed && std::holds_alternative<Delegate>(*first), "Raw global delegate projection failed");
    const auto value = std::get<Delegate>(*first);
    check(value && value == std::get<Delegate>(*boxed) && value->receiving_instance && !value->target &&
              value->native_function.empty() && value->source_method == "Work(integer)" &&
              value->delegate_type_name == "Callback" && value->delegate_signature == "integer(integer)",
          "Projection lost identity or fabricated receiving execution authority");
    if (name == "same_declared_alias") {
        const auto alias = projection.project(global(*snapshot, *object, "alias"), YEngineReferenceType::Delegate);
        check(alias && std::get<Delegate>(*alias) == value, "Original same-node alias split");
    }
    const auto reject = [&](const YEngineManagedRef &input, const YEngineScriptClassProjectionContext &authority) {
        YEngineReferenceProjection invalid(authority);
        check(!invalid.project(input, YEngineReferenceType::Delegate), "Malformed raw delegate admitted");
        check(!invalid.project(raw, YEngineReferenceType::Object), "Failed projector reused partial authority");
    };
    reject(changed(raw, [](auto &d) { d.method = "Missing(integer)"; }), context);
    reject(changed(raw, [](auto &d) { d.delegate_type = "Unknown"; }), context);
    reject(changed(raw, [](auto &d) { d.target = std::make_shared<YEngineManagedValue>(); }), context);
    auto wrong_signature = context;
    wrong_signature.delegate_types["Callback"] = "integer(string)";
    reject(raw, wrong_signature);
    auto wrong_method = context;
    wrong_method.script_delegate_bindings.at("Work(integer)").source_method = "Missing(integer)";
    reject(raw, wrong_method);
    auto no_source = context;
    no_source.script_source_hash.clear();
    reject(raw, no_source);
    auto no_helper = context;
    no_helper.script_delegate_bindings.at("Work(integer)").native_function.clear();
    reject(raw, no_helper);
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 3, "Expected frozen phase72 and phase73 reference roots");
        for (const std::string platform : {"windows", "linux"}) {
            for (const std::string name : {"named_global", "named_local"})
                one(argv[1], platform, name, "5cef8882a72785afd25bec8992707b25f996d58aed19e3b6f5d0919e1d5e5acd",
                    "32247816a1854d717e3a4d044313836401ceddca2dc592b03c1a4d132f9a790c");
            one(argv[2], platform, "same_declared_alias",
                "6a31e6eeb92abdb9f0acaed309dac71608e7ee597ad8d5870959820f9e4136af",
                "38c5599f4c2ab88105eecc6497e27e356149d44837e365217522a87a41333c78");
        }
        std::cout << "PASS6 original raw general-delegate projections,6 original fresh-import proofs and42 "
                     "source/target rejection controls\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
