// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
// Derived diagnostic contexts exercise admission/projection, not source lowering
// or suspended virtual-call frame execution.
#include "yengine_utf16_test_support.hpp"
#include "opensim/framework/identity.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/script/yengine_continuation.hpp"
#include "opensim/script/yengine_reference_projection.hpp"
#include <algorithm>
#include <functional>
#include <iostream>
#include <set>

using namespace utf16_test;

namespace {
using Descriptor = std::shared_ptr<const LslScriptClassDescriptor>;
using Context = YEngineOrdinaryClassContinuationContext;

Context derive(const YEngineObjectCode &code, const std::string &source) {
    Context result{code.source_hash, framework::md5(source), {}};
    std::map<std::string, std::shared_ptr<LslScriptClassDescriptor>> values;
    for (const auto &[name, type] : code.types) {
        if (type.kind != 0)
            continue;
        auto value = std::make_shared<LslScriptClassDescriptor>();
        value->canonical_name = name;
        value->source_hash = result.source_hash;
        value->class_index = type.index + 100; // Original/native indices need not equal.
        for (std::size_t lane = 0; lane < 11; ++lane)
            value->instance_sizes[lane] = type.instance_sizes[lane];
        values.emplace(name, value);
        result.classes.emplace(type.index, value);
    }
    std::set<std::string> active, complete;
    const auto bind = [&](auto &&self, const std::string &name) -> void {
        if (complete.contains(name))
            return;
        check(active.insert(name).second, "Original fixture hierarchy cycle");
        const auto &type = code.types.at(name);
        auto &value = *values.at(name);
        if (!type.base_type.empty()) {
            self(self, type.base_type);
            const auto &parent = *values.at(type.base_type);
            value.base_types.push_back({parent.canonical_name, parent.class_index});
            value.base_types.insert(value.base_types.end(), parent.base_types.begin(), parent.base_types.end());
            value.virtual_slots = parent.virtual_slots;
        }
        value.virtual_slots.resize(type.virtual_methods);
        for (const auto &binding : type.bindings)
            value.virtual_slots.at(binding.virtual_index) = {name, binding.method,
                                                             "diagnostic-native:" + binding.method, binding.signature};
        active.erase(name);
        complete.insert(name);
    };
    for (const auto &[name, value] : values)
        bind(bind, name);
    return result;
}

Context clone(const Context &context) {
    auto result = context;
    for (auto &[index, value] : result.classes)
        value = std::make_shared<LslScriptClassDescriptor>(*value);
    return result;
}

void admission(const YEngineObjectCode &code, const Context &context, bool expected) {
    const auto result = analyze_yengine_continuations(code, {}, context);
    check(!code.methods.empty() && result.methods.size() == code.methods.size(), "Method inventory changed");
    for (const auto &[name, method] : code.methods) {
        check(result.methods.contains(name), "Missing analyzed method");
        const auto &analysis = result.methods.at(name);
        check(analysis.supported == expected, name + " unexpected admission: " + analysis.error);
    }
}

void projected_graph(const YEngineSnapshot &snapshot, const Context &context) {
    YEngineReferenceProjection references(YEngineScriptClassProjectionContext{context.classes, {}});
    std::set<const YEngineManagedValue *> seen;
    unsigned classes = 0;
    const auto visit = [&](auto &&self, const YEngineManagedRef &raw) -> void {
        if (!raw || !seen.insert(raw.get()).second)
            return;
        if (raw->kind == YEngineManagedValue::Kind::ScriptClass) {
            auto result = references.project(raw, YEngineReferenceType::ScriptClass);
            check(bool(result), "Original hierarchy graph projection rejected");
            const auto value = std::get<std::shared_ptr<const LslScriptClass>>(*result);
            check(value && valid_lsl_script_class_storage(*value), "Projected hierarchy storage invalid");
            auto repeated = references.project(raw, YEngineReferenceType::Object);
            check(repeated.has_value() && std::get<std::shared_ptr<const LslScriptClass>>(*repeated) == value,
                  "Projected hierarchy alias split");
            ++classes;
        }
        if (const auto *items = std::get_if<YEngineManagedArray>(&raw->value)) {
            for (const auto &child : *items)
                self(self, child);
        } else if (const auto *child = std::get_if<YEngineManagedRef>(&raw->value)) {
            self(self, *child);
        } else if (const auto *instance = std::get_if<YEngineManagedScriptClass>(&raw->value)) {
            for (const auto &lane : instance->instance_arrays)
                self(self, lane);
        }
    };
    for (const auto &global : snapshot.managed_globals)
        visit(visit, global);
    for (const auto &frame : snapshot.managed_frames)
        visit(visit, frame.slots);
    check(classes != 0, "Missing actual hierarchy graph definitions");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected frozen inheritance reference root");
        const std::filesystem::path root = argv[1];
        const auto proof = read(root / "verification.json");
        check(framework::sha256_hex(proof) == "c868a1b6cce0b2995fd8e8ece7b4dc85e5725b994dfdf68edf58a7537ad03b0f",
              "Original inheritance proof changed");
        const auto inventory = network::parse_osd_json(proof);
        unsigned cases = 0, negatives = 0;
        for (const auto &row : inventory.get("cases").array) {
            const auto platform = row.get("platform").text;
            if (platform != "windows-final" && platform != "linux-final")
                continue;
            const auto folder = root / platform / row.get("name").text;
            const auto source = read(folder / "source.lsl");
            const auto object_bytes = read(folder / "original.yobj");
            const auto snapshot_bytes = read(folder / "snapshot.bin");
            check(framework::sha256_hex(source) == row.get("sourceSha256").text &&
                      framework::sha256_hex(object_bytes) == row.get("objectSha256").text &&
                      framework::sha256_hex(snapshot_bytes) == row.get("snapshotSha256").text,
                  "Frozen original inheritance capture changed");
            auto object = decode_yengine_object_code(
                {reinterpret_cast<const std::uint8_t *>(object_bytes.data()), object_bytes.size()});
            auto snapshot = decode_yengine_snapshot(
                {reinterpret_cast<const std::uint8_t *>(snapshot_bytes.data()), snapshot_bytes.size()});
            check(object.has_value() && snapshot.has_value(), "Original inheritance capture/object rejected");
            const auto context = derive(*object, source);
            admission(*object, context, true);
            projected_graph(*snapshot, context);
            admission(*object, {}, false);
            ++negatives;
            auto bad = clone(context);
            auto derived =
                std::ranges::find_if(bad.classes, [](const auto &entry) { return !entry.second->base_types.empty(); });
            check(derived != bad.classes.end(), "Fixture lacks derived context");
            std::const_pointer_cast<LslScriptClassDescriptor>(derived->second)->base_types[0].class_index += 500;
            admission(*object, bad, false);
            ++negatives;
            bad = clone(context);
            derived =
                std::ranges::find_if(bad.classes, [](const auto &entry) { return !entry.second->base_types.empty(); });
            std::const_pointer_cast<LslScriptClassDescriptor>(derived->second)->base_types[0].canonical_name =
                "Missing";
            admission(*object, bad, false);
            ++negatives;
            auto changed = *object;
            auto type =
                std::ranges::find_if(changed.types, [](const auto &entry) { return !entry.second.base_type.empty(); });
            type->second.base_type = "WrongBase";
            admission(changed, context, false);
            ++negatives;
            if (!type->second.bindings.empty()) {
                changed = *object;
                type = std::ranges::find_if(changed.types,
                                            [](const auto &entry) { return !entry.second.base_type.empty(); });
                type->second.bindings[0].method = "Base.Unrelated()";
                admission(changed, context, false);
                ++negatives;
                changed = *object;
                type = std::ranges::find_if(changed.types,
                                            [](const auto &entry) { return !entry.second.base_type.empty(); });
                type->second.bindings[0].signature = "float()";
                admission(changed, context, false);
                ++negatives;
            }
            ++cases;
        }
        check(cases == 12 && negatives == 56, "Hierarchy fixture/control inventory changed");
        collect_lsl_fixed_arrays();
        collect_yengine_managed_cycles();
        std::cout
            << "Validated12 derived original hierarchy contexts and56 rejection controls; no frame execution claim\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
