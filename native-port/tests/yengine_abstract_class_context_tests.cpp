// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
// Diagnostic public contexts derived from pinned ORIGINAL evidence. Native
// parser/source execution and virtual-frame import are tested separately.
#include "yengine_utf16_test_support.hpp"
#include "opensim/framework/identity.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/script/yengine_continuation.hpp"
#include "opensim/script/yengine_reference_projection.hpp"
#include <functional>
#include <iostream>

using namespace utf16_test;

namespace {
using Context = YEngineOrdinaryClassContinuationContext;
using Descriptor = LslScriptClassDescriptor;

std::span<const std::uint8_t> bytes(const std::string &text) {
    return {reinterpret_cast<const std::uint8_t *>(text.data()), text.size()};
}

Context derive(const YEngineObjectCode &object, const std::string &source) {
    Context context{object.source_hash, framework::md5(source), {}};
    const auto &base_type = object.types.at("Base"), &derived_type = object.types.at("Derived");
    check(base_type.kind == 0 && derived_type.kind == 0 && base_type.virtual_methods == 1 &&
              derived_type.virtual_methods == 1 && base_type.bindings.size() == 1 &&
              base_type.bindings[0].method == "Base.Read()" && base_type.bindings[0].signature == "integer()" &&
              !object.methods.contains("Base.Read()"),
          "Original abstract shape changed");
    for (const auto *name : {"Base", "Derived"}) {
        const auto &type = object.types.at(name);
        auto descriptor = std::make_shared<Descriptor>();
        descriptor->source_hash = context.source_hash;
        descriptor->canonical_name = name;
        descriptor->class_index = type.index + 100;
        descriptor->virtual_slots.resize(1);
        for (std::size_t lane = 0; lane < 11; ++lane)
            descriptor->instance_sizes[lane] = type.instance_sizes[lane];
        if (descriptor->canonical_name == "Derived") {
            descriptor->base_types.push_back({"Base", base_type.index + 100});
            descriptor->virtual_slots[0] = {"Derived", "Derived.Read()", "diagnostic:Derived.Read()", "integer()"};
        }
        context.classes.emplace(type.index, std::move(descriptor));
    }
    context.abstract_virtual_declarations[base_type.index].push_back({0, "Base.Read()", "integer()"});
    return context;
}

Context clone(const Context &original) {
    auto context = original;
    for (auto &[index, descriptor] : context.classes)
        descriptor = std::make_shared<Descriptor>(*descriptor);
    return context;
}

Descriptor &edit(Context &context, std::int32_t index) {
    return *std::const_pointer_cast<Descriptor>(context.classes.at(index));
}

YEngineManagedRef first_class(const YEngineSnapshot &snapshot) {
    std::set<const YEngineManagedValue *> seen;
    const auto visit = [&](auto &&self, const YEngineManagedRef &raw) -> YEngineManagedRef {
        if (!raw || !seen.insert(raw.get()).second)
            return {};
        if (raw->kind == YEngineManagedValue::Kind::ScriptClass)
            return raw;
        if (const auto *array = std::get_if<YEngineManagedArray>(&raw->value))
            for (const auto &child : *array)
                if (auto result = self(self, child))
                    return result;
        return {};
    };
    for (const auto &global : snapshot.managed_globals)
        if (auto result = visit(visit, global))
            return result;
    throw std::runtime_error("Original abstract fixture has no actual class object");
}

bool admitted(const YEngineObjectCode &object, const Context &context) {
    const auto analysis = analyze_yengine_continuations(object, {}, context);
    return analysis.methods.at("default state_entry").supported && analysis.methods.at("Derived.Read()").supported;
}

bool projected(const YEngineManagedRef &raw, const Context &context) {
    YEngineScriptClassProjectionContext projection;
    projection.classes = context.classes;
    projection.abstract_virtual_declarations = context.abstract_virtual_declarations;
    YEngineReferenceProjection references(std::move(projection));
    auto result = references.project(raw, YEngineReferenceType::ScriptClass);
    if (!result)
        return false;
    const auto value = std::get<std::shared_ptr<const LslScriptClass>>(*result);
    auto repeated = references.project(raw, YEngineReferenceType::Object);
    check(value && value->descriptor->canonical_name == "Derived" && valid_lsl_script_class_storage(*value) &&
              repeated && std::get<std::shared_ptr<const LslScriptClass>>(*repeated) == value,
          "Derived actual object or alias changed during abstract projection");
    return true;
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected phase54 original abstract/interface evidence directory");
        const std::filesystem::path root = argv[1];
        const auto proof_text = read(root / "verification.json");
        check(framework::sha256_hex(proof_text) == "2cd6b41a46a7c45240b84e9f67654758e7120980c865f1cef05ddd52b5f2d3bd",
              "Original abstract proof changed");
        const auto proof = network::parse_osd_json(proof_text);
        unsigned positives = 0, negatives = 0, projection_negatives = 0;
        for (const auto &row : proof.get("cases").array) {
            if (row.get("name").text != "abstract_method_override")
                continue;
            const auto folder = root / row.get("platform").text / row.get("name").text;
            const auto source = read(folder / "source.lsl"), object_wire = read(folder / "original.yobj"),
                       snapshot_wire = read(folder / "snapshot.bin");
            check(framework::sha256_hex(source) == row.get("sourceSha256").text &&
                      framework::sha256_hex(object_wire) == row.get("objectSha256").text &&
                      framework::sha256_hex(snapshot_wire) == row.get("snapshotSha256").text,
                  "Original abstract fixture changed");
            const auto object = decode_yengine_object_code(bytes(object_wire));
            const auto snapshot = decode_yengine_snapshot(bytes(snapshot_wire));
            check(object && snapshot, "Original abstract fixture decode rejected");
            const auto context = derive(*object, source);
            const auto raw = first_class(*snapshot);
            check(admitted(*object, context) && projected(raw, context), "Trusted abstract context rejected");
            ++positives;
            const auto owner = object->types.at("Base").index;
            using Mutation = std::function<void(Context &, YEngineObjectCode &)>;
            const auto reject = [&](const char *label, bool projection, const Mutation &mutate) {
                auto changed = clone(context);
                auto code = *object;
                mutate(changed, code);
                check(!admitted(code, changed), std::string("Malformed abstract context admitted: ") + label);
                ++negatives;
                if (projection) {
                    check(!projected(raw, changed), std::string("Malformed abstract projection admitted: ") + label);
                    ++projection_negatives;
                }
            };
            reject("missing source authority", true, [](auto &c, auto &) { c.abstract_virtual_declarations.clear(); });
            reject("empty declaration list", true,
                   [&](auto &c, auto &) { c.abstract_virtual_declarations[owner].clear(); });
            reject("native index as original owner", true, [&](auto &c, auto &) {
                const auto entries = c.abstract_virtual_declarations.at(owner);
                c.abstract_virtual_declarations.clear();
                c.abstract_virtual_declarations[owner + 100] = entries;
            });
            reject("wrong slot", true, [&](auto &c, auto &) { c.abstract_virtual_declarations.at(owner)[0].slot = 1; });
            reject("duplicate slot", true, [&](auto &c, auto &) {
                c.abstract_virtual_declarations.at(owner).push_back(c.abstract_virtual_declarations.at(owner)[0]);
            });
            reject("wrong source owner", true, [&](auto &c, auto &) {
                c.abstract_virtual_declarations.at(owner)[0].source_method = "Derived.Read()";
            });
            reject("parameter/signature mismatch", true, [&](auto &c, auto &) {
                c.abstract_virtual_declarations.at(owner)[0].delegate_signature = "integer(integer)";
            });
            reject("partial null slot", true,
                   [&](auto &c, auto &) { edit(c, owner).virtual_slots[0].source_method = "Base.Read()"; });
            reject("concrete slot used as abstract", true, [&](auto &c, auto &) {
                edit(c, owner).virtual_slots[0] = {"Base", "Base.Read()", "forged:helper", "integer()"};
            });
            reject("wrong semantic method", false, [&](auto &c, auto &) {
                c.abstract_virtual_declarations.at(owner)[0].source_method = "Base.Other()";
            });
            reject("executable abstract method", false,
                   [](auto &, auto &o) { o.methods.emplace("Base.Read()", o.methods.at("Derived.Read()")); });
            reject("raw method mismatch", false,
                   [](auto &, auto &o) { o.types.at("Base").bindings[0].method = "Base.Other()"; });
            reject("raw delegate mismatch", false,
                   [](auto &, auto &o) { o.types.at("Base").bindings[0].signature = "float()"; });
            reject("missing raw declaration", false, [](auto &, auto &o) { o.types.at("Base").bindings.clear(); });
            reject("duplicate raw declaration", false,
                   [](auto &, auto &o) { o.types.at("Base").bindings.push_back(o.types.at("Base").bindings[0]); });
            reject("wrong raw virtual count", false, [](auto &, auto &o) { o.types.at("Base").virtual_methods = 0; });
        }
        check(positives == 2 && negatives == 32 && projection_negatives == 18,
              "Unexpected abstract context control inventory");
        std::cout << "Abstract context:2 positives,32 rejection controls,18 projection rejection controls\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
