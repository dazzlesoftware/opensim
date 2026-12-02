// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include "opensim/framework/identity.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/script/yengine_continuation.hpp"
#include "opensim/script/yengine_object_code.hpp"
#include <algorithm>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
using namespace utf16_test;

namespace {
using Class = std::shared_ptr<const LslScriptClass>;
using Kind = YEngineObjectRecordKind;

std::span<const std::uint8_t> bytes(const std::string &text) {
    return {reinterpret_cast<const std::uint8_t *>(text.data()), text.size()};
}

LslCheckpoint checkpoint(const LslInstance &instance) {
    const auto saved = instance.checkpoint();
    check(saved.has_value(), "Class parameter receiving checkpoint missing");
    return *saved;
}

std::map<std::string, std::size_t> global_names(const std::string &source) {
    const auto declarations = global_declaration_source(source);
    const std::regex declaration(
        R"(\b(?:integer|float|object|string|key|Box|Leaf|Branch)\s+([A-Za-z_][A-Za-z_0-9]*)\s*;)");
    std::map<std::string, std::size_t> names;
    std::size_t slot = 0;
    for (auto it = std::sregex_iterator(declarations.begin(), declarations.end(), declaration);
         it != std::sregex_iterator(); ++it)
        check(names.emplace((*it)[1].str(), slot++).second, "Duplicate fixture global name");
    return names;
}

void positive_state(const LslCheckpoint &state, const std::map<std::string, std::size_t> &names, bool leaf) {
    check(state.globals.size() == names.size() && state.locals.size() >= 2 && state.call_stack.size() == 1,
          "Unchanged class parameter frame chain missing");
    check(std::get<std::int32_t>(state.globals[names.at("trace")]) == (leaf ? 65 : 56) &&
              std::get<std::int32_t>(state.globals[names.at("calls")]) == 2 &&
              std::get<std::int32_t>(state.globals[names.at("after")]) == 0,
          "Unchanged class parameter import replayed or lost pre-Sleep effects");
    const auto *receiver = std::get_if<Class>(&state.locals[0]);
    const auto *argument = std::get_if<Class>(&state.locals[1]);
    check(receiver && *receiver && argument && *argument &&
              *receiver == std::get<Class>(state.globals[names.at("a")]) &&
              *argument == std::get<Class>(state.globals[names.at(leaf ? "leaf" : "branch")]) &&
              (*argument)->descriptor->canonical_name == (leaf ? "Leaf" : "Branch"),
          "Typed class parameter or receiver did not retain exact global alias");
}

void case_test(const std::filesystem::path &root, const char *platform, bool leaf, const network::Value &proof) {
    const auto case_name = leaf ? "leaf_overload_sleep" : "branch_overload_sleep";
    const auto &cases = proof.get("platforms").get(platform).get("cases").array;
    const auto capture =
        std::ranges::find_if(cases, [&](const auto &row) { return row.get("name").text == case_name; });
    check(capture != cases.end(), "Original typed class parameter proof row missing");
    const auto folder = root / (std::string(platform) + "-final") / case_name;
    const auto source = read(folder / "source.lsl"), object_wire = read(folder / "original.yobj"),
               snapshot_wire = read(folder / "snapshot.bin"), metadata = read(folder / "metadata.json");
    check(framework::sha256_hex(source) == capture->get("sourceSha256").text &&
              framework::sha256_hex(object_wire) == capture->get("objectSha256").text &&
              framework::sha256_hex(snapshot_wire) == capture->get("snapshotSha256").text &&
              framework::sha256_hex(metadata) == capture->get("metadataSha256").text,
          "Original typed class parameter fixture changed");
    const auto original_object = decode_yengine_object_code(bytes(object_wire));
    const auto original = decode_yengine_snapshot(bytes(snapshot_wire));
    check(original_object && original, "Typed class parameter original object/snapshot decode rejected");
    const auto compiled = compile_lsl(source);
    check(bool(compiled), "Typed class parameter native source compile rejected");
    std::int64_t clock = 638000000000000000LL;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    LslInstance receiving(compiled.program, {}, host);
    // Require unchanged positive admission first; rejecting the whole family
    // cannot satisfy any malformed-state assertion below.
    check(receiving.restore_yengine_snapshot(*original, original_object->source_hash, source, *original_object),
          "Unchanged typed class parameter original import rejected");
    const auto names = global_names(source);
    positive_state(checkpoint(receiving), names, leaf);
    const auto fingerprint = encode_lsl_checkpoint(checkpoint(receiving));
    YEngineOrdinaryClassContinuationContext context{original_object->source_hash, framework::md5(source), {}};
    for (const auto &[name, type] : original_object->types)
        if (type.kind == 0) {
            auto descriptor = std::make_shared<LslScriptClassDescriptor>();
            descriptor->canonical_name = name;
            descriptor->source_hash = context.source_hash;
            descriptor->class_index = type.index;
            for (std::size_t lane = 0; lane < 11; ++lane) {
                check(type.instance_sizes[lane] >= 0, "Negative original class lane");
                descriptor->instance_sizes[lane] = static_cast<std::uint32_t>(type.instance_sizes[lane]);
            }
            check(context.classes.emplace(type.index, descriptor).second, "Duplicate class index in fixture");
        }
    const std::string method_name = leaf ? "Box.Pick(Leaf)" : "Box.Pick(Branch)";
    const auto frame =
        std::ranges::find_if(original->managed_frames, [&](const auto &item) { return item.function == method_name; });
    check(frame != original->managed_frames.end(), "Original typed parameter frame missing");
    const auto analyzed = analyze_yengine_continuations(*original_object, {}, context);
    const auto &method = analyzed.methods.at(method_name);
    check(method.supported, "Typed class parameter continuation analysis rejected");
    const auto argument = std::ranges::find_if(method.slots, [](const auto &slot) {
        return slot.role == YEngineSavedRole::Parameter && slot.name == "n" && slot.type == "sdtclobj";
    });
    check(argument != method.slots.end() && argument->restored_class_index,
          "Indexed typed class cast target was not retained");
    const auto expected_type = original_object->types.at(leaf ? "Leaf" : "Branch").index;
    const auto other_type = original_object->types.at(leaf ? "Branch" : "Leaf").index;
    check(*argument->restored_class_index == expected_type && expected_type != other_type,
          "Typed parameter restore class index differs from original source type");
    const auto &records = original_object->methods.at(method_name).records;
    std::optional<std::size_t> cast_call;
    for (std::size_t i = 0; i < records.size(); ++i)
        if (records[i].kind == Kind::EmitExternalMethod &&
            records[i].strings == std::vector<std::string>{"CastClass2Class", "sdtclobj", "object", "int"}) {
            check(!cast_call && i > 0, "Ambiguous typed parameter restore helper");
            cast_call = i;
        }
    check(cast_call && records[*cast_call - 1].kind == Kind::EmitInteger &&
              records[*cast_call - 1].integers == std::vector<std::int32_t>{expected_type},
          "Original typed class index literal provenance changed");
    const auto rejected = [&](const YEngineSnapshot &saved, const YEngineObjectCode &object, const std::string &label) {
        check(!receiving.restore_yengine_snapshot(saved, original_object->source_hash, source, object),
              label + ": malformed class parameter import accepted");
        check(encode_lsl_checkpoint(checkpoint(receiving)) == fingerprint,
              label + ": rejected class parameter import changed receiving state");
        positive_state(checkpoint(receiving), names, leaf);
    };
    {
        auto object = *original_object;
        object.methods.at(method_name).records[*cast_call - 1].integers[0] = other_type;
        const auto analysis = analyze_yengine_continuations(object, {}, context);
        check(analysis.methods.at(method_name).supported,
              "Valid other-class target stopped before source-declared target binding");
        rejected(*original, object, "Known other-class restore target");
    }
    {
        auto object = *original_object;
        object.methods.at(method_name).records[*cast_call - 1].integers[0] = std::numeric_limits<std::int32_t>::max();
        check(!analyze_yengine_continuations(object, {}, context).methods.at(method_name).supported,
              "Unknown restore class target accepted by analyzer");
        rejected(*original, object, "Unknown restore class target");
    }
    {
        auto object = *original_object;
        object.methods.at(method_name).records[*cast_call].strings[0] = "InvalidClassRestore";
        check(!analyze_yengine_continuations(object, {}, context).methods.at(method_name).supported,
              "Wrong class restore helper accepted by analyzer");
        rejected(*original, object, "Wrong class restore helper");
    }
    {
        auto object = *original_object;
        object.methods.at(method_name).records[*cast_call].strings[3] = "double";
        check(!analyze_yengine_continuations(object, {}, context).methods.at(method_name).supported,
              "Wrong class restore helper ABI accepted by analyzer");
        rejected(*original, object, "Wrong class restore helper ABI");
    }
    {
        const auto wrong_global = std::ranges::find_if(
            original_object->globals, [&](const auto &global) { return global.name == (leaf ? "branch" : "leaf"); });
        check(wrong_global != original_object->globals.end() && wrong_global->index >= 0 &&
                  wrong_global->type == "iarSDTClObjs",
              "Wrong-class control global missing");
        const auto &classes = std::get<YEngineManagedArray>(original->managed_globals[9]->value);
        auto saved = *original;
        auto slots = std::make_shared<YEngineManagedValue>(*frame->slots);
        auto &values = std::get<YEngineManagedArray>(slots->value);
        check(argument->index < values.size() && static_cast<std::size_t>(wrong_global->index) < classes.size(),
              "Wrong-class control slot out of range");
        values[argument->index] = classes[wrong_global->index];
        saved.managed_frames[static_cast<std::size_t>(frame - original->managed_frames.begin())].slots = slots;
        rejected(saved, *original_object, "Wrong class parameter payload with valid static target");
    }
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected original overload fixture directory");
        const std::filesystem::path root = argv[1];
        const auto text = read(root / "verification.json");
        check(framework::sha256_hex(text) == "6db83a7297f358234cb7cbb833a0ed0761d1b8a994d6c52a9e1e84ff8df95c20",
              "Original overload proof changed");
        const auto proof = network::parse_osd_json(text);
        check(proof.get("passed").boolean && !proof.get("nativeParityVerified").boolean,
              "Original overload proof scope changed");
        for (const auto platform : {"windows", "linux"})
            for (const bool leaf : {true, false})
                case_test(root, platform, leaf, proof);
        collect_lsl_fixed_arrays();
        collect_yengine_managed_cycles();
        std::cout << "PASS4 unchanged class-parameter imports and20 malformed cast/payload rejections with atomic "
                     "state checks\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
