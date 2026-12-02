// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "class_array_context_support.inc"
#include "opensim/script/yengine_continuation.hpp"

namespace {
using Context = YEngineScriptClassProjectionContext;
using Continuation = YEngineOrdinaryClassContinuationContext;

struct Fixture {
    Context projection;
    Continuation continuation;
    YEngineObjectCode object;
    YEngineManagedRef raw;
    std::vector<std::int32_t> allowed;
    std::int32_t outer = -1, child = -1, leaf = -1;
};

Fixture fixture(const std::filesystem::path &folder) {
    const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
    const auto object = decode_yengine_object_code(bytes(read(folder / "original.yobj")));
    const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
    check(object && snapshot, "Genuine nested object/snapshot changed");
    Fixture result;
    result.object = *object;
    result.projection.script_source_hash = metadata.get("source_hash").text;
    result.continuation.source_hash = result.projection.script_source_hash;
    result.continuation.object_source_hash = object->source_hash;
    std::int32_t native_index = 900;
    for (const auto &name : {"Item", "Item[]", "Item[][]"}) {
        const auto &original = object->types.at(name);
        auto descriptor = std::make_shared<LslScriptClassDescriptor>();
        if (original.array_rank)
            *descriptor = *make_lsl_script_array_descriptor(result.continuation.source_hash, original.element_type,
                                                            original.array_rank);
        else {
            descriptor->canonical_name = name;
            descriptor->source_hash = result.continuation.source_hash;
            for (std::size_t lane = 0; lane < 11; ++lane)
                descriptor->instance_sizes[lane] = original.instance_sizes[lane];
        }
        descriptor->class_index = native_index++;
        check(descriptor->class_index != original.index, "Owner-index permutation control collapsed");
        result.projection.classes.emplace(original.index, descriptor);
        if (original.array_rank) {
            result.continuation.generated_arrays.emplace(original.index, descriptor);
            result.allowed.push_back(original.index);
            (std::string(name) == "Item[]" ? result.child : result.outer) = original.index;
        } else {
            result.leaf = original.index;
            result.continuation.classes.emplace(original.index, descriptor);
        }
    }
    const auto global = std::ranges::find_if(object->globals, [](const auto &entry) { return entry.name == "values"; });
    check(global != object->globals.end() && global->type == "iarSDTClObjs" && global->index >= 0,
          "Genuine values source global mapping differs");
    const auto lane = snapshot->managed_globals[9];
    check(lane && lane->kind == YEngineManagedValue::Kind::Array, "Genuine class global lane missing");
    result.raw = std::get<YEngineManagedArray>(lane->value).at(static_cast<std::size_t>(global->index));
    check(result.raw && result.raw->kind == YEngineManagedValue::Kind::ScriptClass,
          "Projection closure probe must use a real wrapper");
    return result;
}

bool continuation_accepts(const Fixture &value) {
    const auto metadata = analyze_yengine_continuations(value.object, value.allowed, value.continuation);
    return metadata.methods.at("default state_entry").supported;
}

void healthy(const Fixture &value) {
    const YEngineManagedRef raw_null = std::make_shared<YEngineManagedValue>();
    YEngineReferenceProjection projection(value.projection);
    const auto null = projection.project(raw_null, YEngineReferenceType::Object);
    check(null && std::holds_alternative<LslNullObject>(*null), "Healthy constructor rejected a real managed Null");
    const auto projected = projection.project(value.raw, YEngineReferenceType::ScriptClass);
    check(projected && std::holds_alternative<Class>(*projected), "Healthy actual nested wrapper rejected");
    const auto outer = std::get<Class>(*projected);
    check(outer && outer->descriptor == value.projection.classes.at(value.outer),
          "Original/native index translation lost trusted descriptor identity");
    const auto backing = std::get<Array>(outer->instance_arrays[5].at(0));
    check(std::get<Class>(lsl_fixed_array_get(backing, 0)) == std::get<Class>(lsl_fixed_array_get(backing, 1)) &&
              std::holds_alternative<LslNullObject>(lsl_fixed_array_get(backing, 2)),
          "Real wrapper projection changed shared child or default null");
    check(continuation_accepts(value), "Healthy source generated-array context rejected");
    check(supported_lsl_generated_array_child_descriptor(*value.projection.classes.at(value.outer),
                                                         *value.projection.classes.at(value.child)),
          "Healthy same-source child edge rejected");
}

void mutate_child(Fixture &value, unsigned mutation) {
    auto child = std::make_shared<LslScriptClassDescriptor>(*value.projection.classes.at(value.child));
    if (mutation == 0) {
        value.projection.classes.erase(value.child);
        value.continuation.generated_arrays.erase(value.child);
        return;
    }
    if (mutation == 1) {
        value.projection.classes.erase(value.leaf);
        value.continuation.classes.erase(value.leaf);
        return;
    }
    if (mutation == 2)
        child->source_hash = std::string(32, 'b');
    else if (mutation == 3)
        child->canonical_name = "Other[]";
    else if (mutation == 4)
        child->array_rank = 2;
    else if (mutation == 5)
        child->instance_sizes[5] = 2;
    else if (mutation == 6) {
        child->element_type = child->canonical_name;
    } else if (mutation == 7) {
        auto duplicate = std::make_shared<LslScriptClassDescriptor>(*child);
        duplicate->class_index += 100;
        value.projection.classes.emplace(10000, duplicate);
        value.continuation.generated_arrays.emplace(10000, duplicate);
        value.allowed.push_back(10000);
        return;
    }
    value.projection.classes[value.child] = child;
    value.continuation.generated_arrays[value.child] = child;
}

void delegate_context_controls() {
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
        check(argc == 2, "Expected immutable239 reference root");
        const std::filesystem::path root = argv[1];
        verify_manifest(root, "747942888dbaebeb047b21341cb6e547bb55f9d7f751eaf18dc0fd5aa078f031");
        check(supported_lsl_generated_array_descriptor("integer[,]", "integer", 2) &&
                  supported_lsl_generated_array_descriptor("integer[][]", "integer[]", 1) &&
                  !supported_lsl_generated_array_descriptor("Item[][]", "Item[]", 1),
              "Contextless primitive-only ranked behavior changed");
        delegate_context_controls();
        unsigned negatives = 0;
        for (const auto &platform : {"windows", "linux"}) {
            const auto original = fixture(root / platform / "ordinary_nested");
            healthy(original);
            for (unsigned mutation = 0; mutation < 8; ++mutation) {
                healthy(original);
                auto changed = original;
                mutate_child(changed, mutation);
                check(!YEngineReferenceProjection(changed.projection)
                           .project(changed.raw, YEngineReferenceType::ScriptClass),
                      "Malformed closure admitted actual wrapper");
                check(!continuation_accepts(changed), "Malformed generated registry admitted continuation");
                ++negatives;
            }
            for (const bool extra : {false, true}) {
                healthy(original);
                auto changed = original;
                if (extra)
                    changed.allowed.push_back(10000);
                else
                    changed.allowed.pop_back();
                check(!continuation_accepts(changed), "Generated registry/allowlist mismatch admitted");
                ++negatives;
            }
        }
        std::cout << "RESULT 2 genuine wrapper/index-permutation positives; " << negatives
                  << "/20 registry negatives; primitive-only controls passed\n";
        return negatives == 20 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
