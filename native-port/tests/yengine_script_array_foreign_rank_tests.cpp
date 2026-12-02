// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/framework/text.hpp"
#include <algorithm>
#include <array>
#include "opensim/script/yengine_object_code.hpp"
#include <functional>
#include <iostream>
#include <map>
#include <memory>

using namespace utf16_test;

namespace {
using Class = std::shared_ptr<const LslScriptClass>;
using Array = std::shared_ptr<const LslFixedArray>;

std::vector<std::string> declarations(std::string source) {
    source = global_declaration_source(std::move(source));
    const std::regex declaration(
        R"(\b(?:integer|float|char|object|string)(?:\s*\[\s*(?:,\s*)*\])*\s+([A-Za-z_][A-Za-z_0-9]*)\s*(?:=|;))");
    std::vector<std::string> names;
    for (auto it = std::sregex_iterator(source.begin(), source.end(), declaration); it != std::sregex_iterator(); ++it)
        names.push_back((*it)[1].str());
    return names;
}

struct GraphComparison {
    std::map<std::int32_t, const void *> references;
    std::map<const void *, std::int32_t> reverse;
    std::map<std::string, std::int32_t> native_type_indices, original_type_indices;
    std::map<std::int32_t, std::string> native_index_names, original_index_names;
    bool compare_cells = true;

    void reference(std::int32_t id, const void *actual, const std::string &where) {
        check(id > 0 && actual, where + ": invalid reference");
        const auto [forward, inserted] = references.emplace(id, actual);
        check(inserted || forward->second == actual, where + ": original aliases split");
        const auto [backward, new_identity] = reverse.emplace(actual, id);
        check(new_identity || backward->second == id, where + ": distinct original references merged");
    }

    void value(const LslValue &actual, const network::Value &expected, const std::string &where) {
        const auto type = expected.get("type").text;
        const auto *box = std::get_if<std::shared_ptr<const LslObjectBox>>(&actual);
        const auto &raw = box && *box ? (*box)->value : actual;
        if (type == "null") {
            check(std::holds_alternative<LslNullObject>(actual) || is_null_lsl_string(actual),
                  where + ": typed null reference differs");
        } else if (type == "integer") {
            if (expected.get("clr").text.ends_with("+LSLInteger")) {
                const auto *integer = std::get_if<LslBoxedInteger>(&raw);
                check(integer && integer->value == network::osd_integer(expected.get("value")),
                      where + ": SDK Int32 differs");
            } else {
                const auto *integer = std::get_if<std::int32_t>(&raw);
                check(integer && *integer == network::osd_integer(expected.get("value")),
                      where + ": raw Int32 differs");
            }
        } else if (type == "char") {
            const auto *character = std::get_if<LslCharacter>(&raw);
            check(character && character->value == network::osd_integer(expected.get("utf16")),
                  where + ": raw UTF16 character differs");
        } else if (type == "float") {
            const auto *number = std::get_if<double>(&raw);
            const auto *sdk = std::get_if<LslBoxedFloat>(&raw);
            const bool expected_sdk = expected.get("clr").text.ends_with("+LSLFloat");
            check(expected_sdk ? bool(sdk) : bool(number), where + ": Double SDK/raw kind differs");
            const auto bits = std::bit_cast<std::uint64_t>(expected_sdk ? sdk->value : *number);
            check(bits == std::stoull(expected.get("bits").text, nullptr, 16), where + ": Double bits differ");
        } else if (type == "single") {
            const auto *single = std::get_if<LslRawSingle>(&raw);
            check(single && std::bit_cast<std::uint32_t>(single->value) ==
                                std::stoull(expected.get("bits").text, nullptr, 16),
                  where + ": Single bits differ");
        } else if (type == "boolean") {
            const auto *boolean = std::get_if<LslRawBoolean>(&raw);
            check(boolean && boolean->value == expected.get("value").boolean, where + ": Boolean differs");
        } else if (type == "key") {
            check(std::holds_alternative<LslBoxedKey>(raw) || std::holds_alternative<LslBoxedUtf16Key>(raw) ||
                      std::holds_alternative<LslBoxedNullKey>(raw),
                  where + ": SDK key was unwrapped");
            check(lsl_string_code_units(raw) == framework::utf16_replacing(expected.get("value").text),
                  where + ": SDK key value differs");
        } else if (type == "vector" || type == "rotation") {
            std::vector<double> components;
            if (type == "vector") {
                const auto value = std::get<framework::Vector3d>(raw);
                components = {value.x, value.y, value.z};
            } else {
                const auto value = std::get<LslRotation>(raw);
                components = {value.x, value.y, value.z, value.w};
            }
            const auto &values = expected.get("value").array;
            check(values.size() == components.size(), where + ": vector/rotation size differs");
            for (std::size_t i = 0; i < values.size(); ++i)
                check(std::bit_cast<std::uint64_t>(components[i]) ==
                          std::stoull(values[i].get("bits").text, nullptr, 16),
                      where + ": vector/rotation bits differ");
        } else if (type == "list") {
            const auto list = std::get<std::shared_ptr<const LslList>>(actual);
            const auto &values = expected.get("value").array;
            check(list && list->items.size() == values.size(), where + ": List differs");
            for (std::size_t i = 0; i < values.size(); ++i)
                value(list->items[i], values[i], where + ".list");
        } else if (type == "string") {
            if (expected.get("clr").text == "System.String")
                check(std::holds_alternative<std::string>(raw) || std::holds_alternative<LslUtf16String>(raw) ||
                          std::holds_alternative<std::shared_ptr<const LslStringReference>>(raw),
                      where + ": SDK String not unwrapped");
            const auto units = lsl_string_code_units(actual);
            const auto &expected_units = expected.get("utf16").array;
            check(units && units->size() == expected_units.size(), where + ": string length differs");
            for (std::size_t i = 0; i < expected_units.size(); ++i)
                check((*units)[i] == network::osd_integer(expected_units[i]), where + ": UTF16 unit differs");
        } else if (type == "script_class" || type == "script_class_reference") {
            const auto *object = std::get_if<Class>(&actual);
            check(object && *object, where + ": generated class reference missing");
            reference(network::osd_integer(expected.get("reference_id")), object->get(), where);
            if (type == "script_class_reference")
                return;
            const auto &instance = **object;
            check(instance.descriptor && instance.descriptor->canonical_name == expected.get("script_type").text &&
                      instance.descriptor->element_type == expected.get("element_type").text &&
                      instance.descriptor->array_rank == network::osd_integer(expected.get("rank")),
                  where + ": generated type descriptor differs");
            // Native Parser and original object code can number equivalent
            // canonical descriptors differently (notably object[][] children).
            // Bridge by canonical name while checking each index table is coherent.
            const auto canonical = instance.descriptor->canonical_name;
            const auto native_index = instance.descriptor->class_index;
            const auto original_index = network::osd_integer(expected.get("class_index"));
            check(native_index >= 0 && original_index >= 0, where + ": generated class index missing");
            const auto [native_entry, native_new] = native_type_indices.emplace(canonical, native_index);
            const auto [original_entry, original_new] = original_type_indices.emplace(canonical, original_index);
            const auto [native_name, native_unique] = native_index_names.emplace(native_index, canonical);
            const auto [original_name, original_unique] = original_index_names.emplace(original_index, canonical);
            check((native_new || native_entry->second == native_index) &&
                      (original_new || original_entry->second == original_index) &&
                      (native_unique || native_name->second == canonical) &&
                      (original_unique || original_name->second == canonical),
                  where + ": canonical generated class index table inconsistent");
            check(instance.arrays_heap_usage == network::osd_integer(expected.get("arrays_heap_use")),
                  where + ": generated own heap ledger differs");
            const auto &dimensions = expected.get("integers").array;
            check(instance.instance_arrays[3].size() == dimensions.size(), where + ": dimension count differs");
            for (std::size_t i = 0; i < dimensions.size(); ++i)
                check(std::get<std::int32_t>(instance.instance_arrays[3][i]) == network::osd_integer(dimensions[i]),
                      where + ": public dimension differs");
            const auto &objects = expected.get("objects").array;
            check(instance.instance_arrays[5].size() == objects.size(), where + ": Object field count differs");
            for (std::size_t i = 0; i < objects.size(); ++i)
                value(instance.instance_arrays[5][i], objects[i], where + ".obj");
        } else if (type == "clr_array" || type == "array_reference") {
            const auto *array = std::get_if<Array>(&actual);
            check(array && *array, where + ": raw backing missing");
            reference(network::osd_integer(expected.get("reference_id")), array->get(), where);
            if (type == "array_reference")
                return;
            const auto family = expected.get("element_type").text;
            const auto expected_kind = family == "System.Char"     ? LslFixedArrayKind::Character
                                       : family == "System.Double" ? LslFixedArrayKind::Float
                                       : family == "System.Object" ? LslFixedArrayKind::Object
                                                                   : LslFixedArrayKind::Integer;
            check((*array)->kind == expected_kind, where + ": raw backing type differs");
            const auto &items = expected.get("items").array;
            check(lsl_fixed_array_size(*array) == items.size(), where + ": backing length differs");
            if (compare_cells)
                for (std::size_t i = 0; i < items.size(); ++i)
                    value(lsl_fixed_array_get(*array, i), items[i], where + "[" + std::to_string(i) + "]");
        } else
            throw std::runtime_error(where + ": unreviewed original observation " + type);
    }
};

void compare(const LslCheckpoint &checkpoint, const std::vector<std::string> &names, const network::Value &expected,
             const std::string &where) {
    const auto &globals = expected.get("globals");
    check(globals.kind == network::Value::Kind::Map && names.size() == checkpoint.globals.size() &&
              globals.map.size() == names.size(),
          where + ": global inventory differs");
    GraphComparison graph;
    for (std::size_t i = 0; i < names.size(); ++i)
        graph.value(checkpoint.globals[i], globals.get(names[i]), where + "." + names[i]);
}

std::span<const std::uint8_t> bytes(const std::string &value) {
    return {reinterpret_cast<const std::uint8_t *>(value.data()), value.size()};
}

LslCheckpoint snapshot(const LslInstance &instance) {
    const auto result = instance.checkpoint();
    check(result.has_value(), "Foreign accessor checkpoint missing");
    return *result;
}

void pause(LslInstance &instance) {
    for (unsigned i = 0; i < 10000; ++i) {
        const auto result = instance.run(1);
        check(result.error.empty(), "Foreign/caller source faulted before injection: " + result.error);
        if (result.status == LslRunStatus::Sleeping)
            return;
        check(result.status != LslRunStatus::Idle, "Foreign/caller source completed before capture");
    }
    throw std::runtime_error("Foreign/caller source failed to pause within bound");
}

void check_stage(const LslCheckpoint &saved, const std::vector<std::string> &names, const network::Value &expected,
                 const std::string &label) {
    compare(saved, names, expected, label);
    check(saved.arrays_heap_usage && saved.locals_heap_usage &&
              *saved.arrays_heap_usage == network::osd_integer(expected.get("arrays_heap_used")) &&
              *saved.locals_heap_usage == network::osd_integer(expected.get("locals_heap_used")),
          label + ": heap ledger differs");
}

void resume(LslInstance &instance, std::int64_t &clock, const std::vector<std::string> &names,
            const network::Value &expected, const network::Value &fault, unsigned &sleeps, const std::string &label) {
    auto previous = snapshot(instance);
    clock += previous.sleep_remaining + 1;
    for (unsigned i = 0; i < 10000; ++i) {
        const auto result = instance.run(1);
        if (result.status == LslRunStatus::Faulted) {
            auto category = fault.get("type").text;
            check(category.starts_with("System."), "Unexpected original fault category");
            category.erase(0, 7);
            check(result.error == category + ": " + fault.get("message").text,
                  label + ": static accessor cast/fault differs: " + result.error);
            check_stage(previous, names, expected, label + " before expected fault");
            check(sleeps == 2, label + ": source Sleep replayed");
            return;
        }
        check(result.error.empty() && result.status != LslRunStatus::Sleeping,
              label + ": source replay/fault: " + result.error);
        const auto current = snapshot(instance);
        if (result.status == LslRunStatus::Idle) {
            check(fault.kind != network::Value::Kind::Map, label + ": required accessor cast became success");
            check_stage(current, names, expected, label + " completed");
            check(instance.run(1).status == LslRunStatus::Idle && sleeps == 2, label + ": entry replayed");
            return;
        }
        previous = current;
    }
    throw std::runtime_error(label + ": execution bound exceeded");
}

std::size_t physical_header(const std::vector<std::uint8_t> &wire, const LslScriptClassDescriptor &descriptor,
                            bool persistent) {
    std::vector<std::uint8_t> header;
    auto u32 = [&](std::uint32_t n) {
        for (unsigned i = 0; i < 4; ++i)
            header.push_back(static_cast<std::uint8_t>(n >> (8 * i)));
    };
    auto string = [&](const std::string &text) {
        u32(static_cast<std::uint32_t>(text.size()));
        header.insert(header.end(), text.begin(), text.end());
    };
    string(descriptor.source_hash);
    string(descriptor.canonical_name);
    string(descriptor.element_type);
    const auto owner = persistent ? framework::Uuid{} : descriptor.type_name_owner;
    const auto bytes = owner.bytes();
    header.insert(header.end(), bytes.begin(), bytes.end());
    u32(static_cast<std::uint32_t>(descriptor.class_index));
    u32(descriptor.array_rank);
    for (auto size : descriptor.instance_sizes)
        u32(size);
    const auto found = std::search(wire.begin(), wire.end(), header.begin(), header.end());
    check(found != wire.end(), "Schema23 class header missing");
    check(std::search(found + 1, wire.end(), header.begin(), header.end()) == wire.end(),
          "Ambiguous schema23 class header");
    return static_cast<std::size_t>(found - wire.begin()) + header.size();
}

void malformed_controls(LslInstance &receiving, const std::vector<std::uint8_t> &wire, bool persistent) {
    const auto state = snapshot(receiving);
    const auto value = std::get<Class>(state.globals.at(0));
    const auto at = physical_header(wire, *value->descriptor, persistent);
    check(at + 44 < wire.size(), "Schema23 physical header truncated");
    auto count = [&](std::size_t lane, std::uint32_t n) {
        auto altered = wire;
        for (unsigned i = 0; i < 4; ++i)
            altered[at + lane * 4 + i] = static_cast<std::uint8_t>(n >> (8 * i));
        return altered;
    };
    for (const auto &altered : {count(0, 1), count(3, 0), count(3, 0xffffffffu), count(5, 2)})
        check(!decode_lsl_checkpoint(altered), "Malformed physical lane count accepted");
    auto truncated = wire;
    truncated.resize(at + 43);
    check(!decode_lsl_checkpoint(truncated), "Truncated physical metadata accepted");
    truncated = wire;
    truncated.pop_back();
    check(!decode_lsl_checkpoint(truncated), "Truncated schema23 payload accepted");
    // Derived corruption controls, not new original captures. Typed and hidden
    // Object roots must reject malformed storage without changing the live VM.
    const auto before = encode_lsl_checkpoint(state);
    for (const auto lane : {std::size_t{0}, std::size_t{3}, std::size_t{5}}) {
        auto bad = state;
        auto corrupted = std::make_shared<LslScriptClass>(*value);
        if (lane == 3)
            corrupted->instance_arrays[lane].clear();
        else
            corrupted->instance_arrays[lane].push_back(std::int32_t{1});
        bad.globals[0] = Class(corrupted);
        check(!receiving.restore_checkpoint(bad), "Malformed class storage admitted through Object root");
        check(encode_lsl_checkpoint(snapshot(receiving)) == before, "Rejected restore changed receiving VM");
    }
}

void case_test(const std::filesystem::path &folder, const network::Value &proof) {
    const auto source = read(folder / "source.lsl");
    const auto foreign_source = read(folder / "foreign-source.lsl");
    const auto metadata_text = read(folder / "metadata.json");
    const auto wire = read(folder / "snapshot.bin");
    const auto object_wire = read(folder / "original.yobj");
    for (const auto &[filename, digest] : proof.get("files").map)
        check(framework::sha256_hex(read(folder / filename)) == digest.text,
              "Foreign-rank evidence changed: " + filename);
    const auto oracle = network::parse_osd_json(metadata_text);
    const auto injection = network::parse_osd_json(read(folder / "foreign-injection.json"));
    check(injection.get("injectedAlias").boolean && injection.get("ownerDifferent").boolean &&
              injection.get("callerCodeDifferent").boolean &&
              network::osd_integer(injection.get("foreignClassIndex")) == 0,
          "Original foreign owner/index provenance changed");
    const auto caller_program = compile_lsl(source);
    const auto owner_program = compile_lsl(foreign_source);
    check(caller_program && owner_program, "Native caller/foreign source rejected");
    const auto names = declarations(source);
    check(names.size() == 8 && names[0] == "foreign" && names[1] == "input", "Caller injection global slots changed");
    std::int64_t clock = 638000000000000000LL;
    unsigned sleeps = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](std::int32_t) { ++sleeps; };
    // The foreign descriptor, backing, cells and ledger all come from an
    // independently compiled/running native source VM, never hand-built data.
    LslInstance owner(owner_program.program, {}, host);
    pause(owner);
    const auto owner_state = snapshot(owner);
    check(owner_state.globals.size() == 1, "Foreign owner global inventory differs");
    const auto wrapper = std::get<Class>(owner_state.globals[0]);
    check(wrapper && wrapper->descriptor->class_index == 0 &&
              wrapper->descriptor->canonical_name == injection.get("foreignType").text,
          "Native foreign owner/index differs from original");
    LslInstance caller(caller_program.program, {}, host);
    pause(caller);
    auto seed = snapshot(caller);
    check(seed.globals.size() == 8 && std::holds_alternative<LslNullObject>(seed.globals[0]),
          "Paused caller Object injection slot is not empty");
    // This is the native equivalent of original PopObject(foreignWrapper):
    // class Object.Size is zero, so no ledger or descriptor needs fabrication.
    seed.globals[0] = wrapper;
    check(caller.restore_checkpoint(seed), "Paused caller rejected actual foreign source wrapper");
    check_stage(snapshot(caller), names, oracle.get("initial"), "native foreign live injection");
    // A persistent transfer resolves the saved class index in the receiving
    // caller's type table, just as actual original MigrateIn does. Capture the
    // unmodified injected VM before live resume can fault or mutate globals.
    const auto internal_wire = encode_lsl_checkpoint(snapshot(caller));
    const auto internal_state = decode_lsl_checkpoint(internal_wire);
    LslInstance internal(caller_program.program, {}, host);
    check(internal_state && internal.restore_checkpoint(*internal_state), "Foreign-rank internal checkpoint rejected");
    check_stage(snapshot(internal), names, oracle.get("initial"), "native internal foreign-rank reload");
    const auto persistent_wire = encode_persistent_lsl_checkpoint(snapshot(caller));
    check(internal_wire.size() > 4 && persistent_wire.size() > 4 && internal_wire[3] == 22 && persistent_wire[3] == 22,
          "Matched foreign owner state changed legacy schema22 selection");
    check(internal_state && encode_lsl_checkpoint(*internal_state) == internal_wire,
          "Matched schema22 roundtrip bytes differ");
    const auto persistent_state = decode_lsl_checkpoint(persistent_wire);
    LslInstance persistent(caller_program.program, {}, host);
    check(persistent_state && persistent.restore_checkpoint(*persistent_state),
          "Native persistent foreign snapshot rejected by receiving caller");
    check_stage(snapshot(persistent), names, oracle.get("after_load"), "native persistent caller-context reload");
    const auto rebound = snapshot(persistent);
    const auto rebound_class = std::get<Class>(rebound.globals[0]);
    check(rebound_class->instance_arrays[3].size() != rebound_class->descriptor->array_rank,
          "Expected foreign physical dimensions lost during caller rebind");
    const auto second_internal_wire = encode_lsl_checkpoint(rebound);
    const auto second_persistent_wire = encode_persistent_lsl_checkpoint(rebound);
    check(second_internal_wire.size() > 4 && second_persistent_wire.size() > 4 && second_internal_wire[3] == 23 &&
              second_persistent_wire[3] == 23,
          "Mismatched receiving state did not select schema23");
    malformed_controls(persistent, second_internal_wire, false);
    malformed_controls(persistent, second_persistent_wire, true);
    const auto second_internal_state = decode_lsl_checkpoint(second_internal_wire);
    const auto second_persistent_state = decode_lsl_checkpoint(second_persistent_wire);
    LslInstance second_internal(caller_program.program, {}, host), second_persistent(caller_program.program, {}, host);
    check(second_internal_state && second_internal.restore_checkpoint(*second_internal_state),
          "Receiving schema23 internal reload rejected");
    check(second_persistent_state && second_persistent.restore_checkpoint(*second_persistent_state),
          "Receiving schema23 persistent reload rejected");
    check_stage(snapshot(second_internal), names, oracle.get("after_load"), "second internal logical/physical state");
    check_stage(snapshot(second_persistent), names, oracle.get("after_load"),
                "second persistent logical/physical state");
    resume(caller, clock, names, oracle.get("live_resume"), oracle.get("live_resume_exception"), sleeps,
           folder.filename().string() + " live owner");
    resume(internal, clock, names, oracle.get("live_resume"), oracle.get("live_resume_exception"), sleeps,
           folder.filename().string() + " internal foreign owner");
    const auto object = decode_yengine_object_code(bytes(object_wire));
    const auto original = decode_yengine_snapshot(bytes(wire));
    check(object && original, "Original foreign caller object/snapshot rejected");
    LslInstance imported(caller_program.program, {}, host);
    check(imported.restore_yengine_snapshot(*original, oracle.get("source_hash").text, source, *object),
          "Original caller-context foreign snapshot import rejected");
    check_stage(snapshot(imported), names, oracle.get("after_load"), "original foreign caller reload");
    resume(imported, clock, names, oracle.get("final"), oracle.get("resume_exception"), sleeps,
           folder.filename().string() + " caller-context import");
    resume(persistent, clock, names, oracle.get("final"), oracle.get("resume_exception"), sleeps,
           folder.filename().string() + " native persistent caller-context transfer");
    resume(second_internal, clock, names, oracle.get("final"), oracle.get("resume_exception"), sleeps,
           folder.filename().string() + " schema23 internal receiving reload");
    resume(second_persistent, clock, names, oracle.get("final"), oracle.get("resume_exception"), sleeps,
           folder.filename().string() + " schema23 persistent receiving reload");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected original foreign rank fixture directory");
        const std::filesystem::path root = argv[1];
        const auto text = read(root / "verification.json");
        check(framework::sha256_hex(text) == "765d3f406189bf3ee092cc9e0978c0e58998b874062484a3818fe503addae525",
              "Original foreign rank proof changed");
        const auto proof = network::parse_osd_json(text);
        check(proof.get("passed").boolean && !proof.get("nativeParityVerified").boolean,
              "Original foreign rank proof scope changed");
        check(framework::sha256_hex(read(root / "Reference.cs")) == proof.get("generatorSha256").text &&
                  framework::sha256_hex(read(root / "decode.py")) == proof.get("decoderSha256").text &&
                  framework::sha256_hex(read(root / "verify.py")) == proof.get("verifierSha256").text,
              "Foreign-rank provenance changed");
        unsigned count = 0;
        std::vector<std::string> failures;
        for (const auto platform : {"windows", "linux"}) {
            const auto &rows = proof.get("platforms").get(platform).get("cases").array;
            check(rows.size() == 12, "Original foreign accessor inventory changed");
            for (const auto &row : rows) {
                const auto label = std::string(platform) + "/" + row.get("name").text;
                try {
                    for (const auto &[filename, digest] : row.get("freshProcessFiles").map)
                        check(framework::sha256_hex(read(root / (std::string(platform) + "-fresh-import") /
                                                         row.get("name").text / filename)) == digest.text,
                              "Fresh-process original evidence changed: " + filename);
                    case_test(root / platform / row.get("name").text, row);
                    ++count;
                } catch (const std::exception &error) {
                    failures.push_back(label + ": " + error.what());
                }
            }
        }
        collect_lsl_fixed_arrays();
        collect_yengine_managed_cycles();
        for (const auto &failure : failures)
            std::cerr << failure << '\n';
        std::cout << "Verified " << count
                  << "/24 original cases through live foreign-owner, original caller-context import and native "
                     "persistent caller-context transfer paths (144 path checks).\n";
        return count == 24 && failures.empty() ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
