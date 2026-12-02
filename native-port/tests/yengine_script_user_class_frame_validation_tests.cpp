// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include "opensim/framework/identity.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/script/yengine_continuation.hpp"
#include "opensim/script/yengine_object_code.hpp"
#include <algorithm>
#include <iostream>
#include <memory>
using namespace utf16_test;

namespace {
using Class = std::shared_ptr<const LslScriptClass>;

std::span<const std::uint8_t> bytes(const std::string &value) {
    return {reinterpret_cast<const std::uint8_t *>(value.data()), value.size()};
}

LslCheckpoint checkpoint(const LslInstance &instance) {
    const auto result = instance.checkpoint();
    check(result.has_value(), "Receiving checkpoint missing");
    return *result;
}

std::size_t previous_opcode(const YEngineObjectMethod &method, std::size_t from) {
    while (from) {
        --from;
        if (method.records[from].opcode)
            return from;
    }
    throw std::runtime_error("Missing preceding opcode");
}

const YEngineSavedSlot &unique_slot(const YEngineMethodContinuation &method, YEngineSavedRole role,
                                    std::string_view type, std::string_view name = {}) {
    const YEngineSavedSlot *found = nullptr;
    for (const auto &slot : method.slots)
        if (slot.role == role && slot.type == type && (name.empty() || slot.name == name)) {
            check(!found, "Ambiguous original slot provenance");
            found = &slot;
        }
    check(found, "Original saved slot absent");
    return *found;
}

void positive_state(const LslCheckpoint &state) {
    check(state.globals.size() == 4 && std::get<std::int32_t>(state.globals[0]) == 1 &&
              std::holds_alternative<LslNullObject>(state.globals[1]) && state.call_stack.size() == 2 &&
              state.locals.size() >= 2,
          "Positive constructor import did not remain at captured stage");
    const auto *receiver = std::get_if<Class>(&state.locals[0]);
    check(receiver && *receiver, "Positive constructor receiver missing");
    const auto &factory = state.call_stack.back();
    const Class *allocated = nullptr;
    for (const auto &value : factory.locals)
        if (const auto *object = std::get_if<Class>(&value); object && *object) {
            check(!allocated, "Ambiguous native factory class root");
            allocated = object;
        }
    check(allocated && *allocated == *receiver && std::get<std::int32_t>((*receiver)->instance_arrays[3].at(0)) == 4,
          "Positive factory/ctor roots lost exact alias or partially initialized fields");
}

void case_test(const std::filesystem::path &root, const char *platform, const network::Value &proof) {
    const auto &cases = proof.get("platforms").get(platform).get("cases").array;
    const auto capture =
        std::ranges::find_if(cases, [](const auto &r) { return r.get("name").text == "class_constructor_sleep"; });
    check(capture != cases.end(), "Original constructor proof row missing");
    const auto folder = root / platform / "class_constructor_sleep";
    const auto source = read(folder / "source.lsl"), object_bytes = read(folder / "original.yobj"),
               snapshot_bytes = read(folder / "snapshot.bin"), metadata = read(folder / "metadata.json");
    check(framework::sha256_hex(source) == capture->get("sourceSha256").text &&
              framework::sha256_hex(object_bytes) == capture->get("originalObjectSha256").text &&
              framework::sha256_hex(snapshot_bytes) == capture->get("snapshotSha256").text &&
              framework::sha256_hex(metadata) == capture->get("metadataSha256").text,
          "Original constructor provenance changed");
    const auto original_object = decode_yengine_object_code(bytes(object_bytes));
    const auto original = decode_yengine_snapshot(bytes(snapshot_bytes));
    check(original_object && original, "Original constructor decode failed");
    const auto compiled = compile_lsl(source);
    check(bool(compiled), "Original constructor native source compile failed");
    std::int64_t clock = 638000000000000000LL;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    LslInstance receiving(compiled.program, {}, host);
    // An unchanged original capture must succeed before any negative result can
    // count; a still-unsupported import family cannot make these tests pass.
    check(receiving.restore_yengine_snapshot(*original, original_object->source_hash, source, *original_object),
          "Unchanged original constructor import rejected");
    positive_state(checkpoint(receiving));
    const auto fingerprint = encode_lsl_checkpoint(checkpoint(receiving));
    // Metadata-derived analyzer context is used only to locate original saved
    // roles/records; the actual import uses the source-compiled runtime context.
    YEngineOrdinaryClassContinuationContext context{original_object->source_hash, framework::md5(source), {}};
    for (const auto &[name, type] : original_object->types)
        if (type.kind == 0) {
            auto descriptor = std::make_shared<LslScriptClassDescriptor>();
            descriptor->source_hash = context.source_hash;
            descriptor->canonical_name = name;
            descriptor->class_index = type.index;
            for (std::size_t lane = 0; lane < 11; ++lane) {
                check(type.instance_sizes[lane] >= 0, "Negative original class shape");
                descriptor->instance_sizes[lane] = static_cast<std::uint32_t>(type.instance_sizes[lane]);
            }
            context.classes.emplace(type.index, descriptor);
        }
    const auto analyzed = analyze_yengine_continuations(*original_object, {}, context);
    const auto factory_frame = std::ranges::find_if(
        original->managed_frames, [](const auto &f) { return f.function.find(".$new(") != std::string::npos; });
    const auto ctor_frame = std::ranges::find_if(
        original->managed_frames, [](const auto &f) { return f.function.find(".$ctor(") != std::string::npos; });
    check(factory_frame != original->managed_frames.end() && ctor_frame != original->managed_frames.end(),
          "Original constructor frame chain missing");
    const auto factory_name = factory_frame->function, ctor_name = ctor_frame->function;
    const auto &factory_analysis = analyzed.methods.at(factory_name);
    check(factory_analysis.supported, "Original factory analysis rejected");
    const auto &object_slot = unique_slot(factory_analysis, YEngineSavedRole::Local, "sdtclobj", "$objptr");
    const auto &argument_temp = unique_slot(factory_analysis, YEngineSavedRole::Temporary, "int");
    const auto &call = factory_analysis.calls.at(factory_frame->call_no);
    const auto &method = original_object->methods.at(factory_name);
    check(call.kind == YEngineContinuationKind::InternalCall && call.callee == ctor_name,
          "Original factory pending callee differs");
    check(call.resume_record < method.records.size() &&
              method.records[call.resume_record].kind == YEngineObjectRecordKind::EmitLocal &&
              method.records[call.resume_record].integers == std::vector<std::int32_t>{object_slot.number},
          "Original allocated receiver load differs");
    std::vector<std::size_t> allocated_definitions, temp_definitions;
    for (auto def : object_slot.definition_records)
        if (def < call.label_record)
            allocated_definitions.push_back(def);
    for (auto def : argument_temp.definition_records)
        if (def < call.label_record)
            temp_definitions.push_back(def);
    check(allocated_definitions.size() == 1 && temp_definitions.size() == 1,
          "Original allocation/argument stores differ");
    const auto allocation = previous_opcode(method, allocated_definitions[0]),
               class_index_record = previous_opcode(method, allocation);
    check(method.records[allocation].kind == YEngineObjectRecordKind::EmitConstructor &&
              method.records[class_index_record].kind == YEngineObjectRecordKind::EmitInteger &&
              method.records[class_index_record].integers.size() == 1,
          "Original allocation class-index provenance differs");
    auto rejected = [&](const YEngineSnapshot &snapshot, const YEngineObjectCode &object, const std::string &label) {
        check(!receiving.restore_yengine_snapshot(snapshot, original_object->source_hash, source, object),
              label + ": malformed import accepted");
        check(encode_lsl_checkpoint(checkpoint(receiving)) == fingerprint,
              label + ": rejected import changed receiving checkpoint");
        positive_state(checkpoint(receiving));
    };
    auto still_analyzes = [&](const YEngineObjectCode &object) {
        const auto result = analyze_yengine_continuations(object, {}, context);
        check(result.methods.at(factory_name).supported, "Derived mutation stopped before factory provenance guard");
    };
    {
        auto changed = *original_object;
        changed.methods.at(factory_name).records[call.resume_record].integers[0] = argument_temp.number;
        still_analyzes(changed);
        rejected(*original, changed, "ctor receiver loads argument temp instead of allocated object");
    }
    {
        auto changed = *original_object;
        auto &index = changed.methods.at(factory_name).records[class_index_record].integers[0];
        const auto different = std::ranges::find_if(
            changed.types, [&](const auto &p) { return p.second.index >= 0 && p.second.index != index; });
        check(different != changed.types.end(), "No distinct original class/delegate index for negative control");
        index = different->second.index;
        still_analyzes(changed);
        rejected(*original, changed, "allocation class index differs from captured objptr");
    }
    {
        auto changed = *original_object;
        changed.methods.at(factory_name).records[temp_definitions[0]].integers[0] = object_slot.number;
        still_analyzes(changed);
        const auto result = analyze_yengine_continuations(changed, {}, context);
        const auto &slot = unique_slot(result.methods.at(factory_name), YEngineSavedRole::Local, "sdtclobj", "$objptr");
        check(std::ranges::count_if(slot.definition_records, [&](auto d) { return d < call.label_record; }) == 2,
              "Second allocated-local definition not exercised");
        rejected(*original, changed, "allocated local assigned again from nonallocation value");
    }
    {
        const auto &ctor_analysis = analyzed.methods.at(ctor_name);
        const auto &instance_slot = unique_slot(ctor_analysis, YEngineSavedRole::Instance, "xmrsuper");
        const auto *factory_slots = std::get_if<YEngineManagedArray>(&factory_frame->slots->value);
        check(factory_slots && object_slot.index < factory_slots->size(), "Original factory payload missing");
        const auto &wrapper = factory_slots->at(object_slot.index);
        check(wrapper && wrapper->kind == YEngineManagedValue::Kind::ScriptClass,
              "Original factory root is not a class");
        auto changed = *original;
        const auto position = static_cast<std::size_t>(ctor_frame - original->managed_frames.begin());
        auto slots = std::make_shared<YEngineManagedValue>(*ctor_frame->slots);
        auto &values = std::get<YEngineManagedArray>(slots->value);
        check(instance_slot.index < values.size(), "Original ctor Instance slot missing");
        values[instance_slot.index] = wrapper;
        changed.managed_frames[position].slots = slots;
        rejected(changed, *original_object, "class wrapper substituted for runtime Instance marker");
    }
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected original basics fixture directory");
        const std::filesystem::path root = argv[1];
        const auto text = read(root / "verification.json");
        check(framework::sha256_hex(text) == "56841b21384541f6f165c24f012c3220ec924fab4fe1befc9b6242c90b6e9ae0",
              "Original basics proof changed");
        const auto proof = network::parse_osd_json(text);
        check(proof.get("passed").boolean && !proof.get("nativeParityVerified").boolean,
              "Original proof scope changed");
        for (const auto platform : {"windows", "linux"})
            case_test(root, platform, proof);
        collect_lsl_fixed_arrays();
        collect_yengine_managed_cycles();
        std::cout << "PASS2 unchanged constructor imports,8 derived malformed frame/provenance rejections with atomic "
                     "checkpoint checks\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
