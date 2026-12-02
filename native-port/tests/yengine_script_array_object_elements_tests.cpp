// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/framework/text.hpp"
#include "opensim/script/yengine_object_code.hpp"
#include <algorithm>
#include <array>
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
        R"(\b(?:integer|float|char|object|string|list|vector|rotation|key)(?:\s*\[\s*(?:,\s*)*\])*\s+([A-Za-z_][A-Za-z_0-9]*)\s*(?:=|;))");
    std::vector<std::string> names;
    for (auto it = std::sregex_iterator(source.begin(), source.end(), declaration); it != std::sregex_iterator(); ++it)
        names.push_back((*it)[1].str());
    return names;
}

struct GraphComparison {
    bool compare_cells = true;
    std::map<std::int32_t, const void *> references;
    std::map<const void *, std::int32_t> reverse;
    std::map<std::string, std::int32_t> native_type_indices, original_type_indices;
    std::map<std::int32_t, std::string> native_index_names, original_index_names;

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

const void *identity_pointer(const LslValue &value) {
    return std::visit(
        [](const auto &item) -> const void * {
            if constexpr (requires { item.get(); })
                return item.get();
            return nullptr;
        },
        value);
}

LslValue named_reference(const LslCheckpoint &checkpoint, const std::vector<std::string> &names,
                         const std::string &name) {
    const auto bracket = name.find('[');
    const auto global_name = name.substr(0, bracket);
    const auto found = std::ranges::find(names, global_name);
    check(found != names.end(), "Original identity global missing: " + name);
    const auto &value = checkpoint.globals.at(static_cast<std::size_t>(found - names.begin()));
    if (bracket == std::string::npos)
        return value;
    const auto array = std::get<Array>(value);
    const auto index = std::stoul(name.substr(bracket + 1));
    return lsl_fixed_array_get(array, index);
}

void compare(const LslCheckpoint &checkpoint, const std::vector<std::string> &names, const network::Value &expected,
             const std::string &where, bool compare_cells = true) {
    const auto &globals = expected.get("globals");
    check(globals.kind == network::Value::Kind::Map && names.size() == checkpoint.globals.size() &&
              globals.map.size() == names.size(),
          where + ": global inventory differs");
    check(checkpoint.arrays_heap_usage && checkpoint.locals_heap_usage &&
              *checkpoint.arrays_heap_usage == network::osd_integer(expected.get("arrays_heap_used")) &&
              *checkpoint.locals_heap_usage == network::osd_integer(expected.get("locals_heap_used")),
          where + ": global/local heap ledger differs");
    GraphComparison graph;
    graph.compare_cells = compare_cells;
    for (std::size_t i = 0; i < names.size(); ++i)
        graph.value(checkpoint.globals[i], globals.get(names[i]), where + "." + names[i]);
    for (const auto &pair : expected.get("object_reference_pairs").array) {
        const auto left = named_reference(checkpoint, names, pair.get("left").text);
        const auto right = named_reference(checkpoint, names, pair.get("right").text);
        const auto lp = identity_pointer(left), rp = identity_pointer(right);
        // These original observations address reference carriers, including boxes.
        // Equal pointerless primitive contents cannot establish CLR identity.
        const bool same = (lp && rp && lp == rp) ||
                          (std::holds_alternative<LslNullObject>(left) && std::holds_alternative<LslNullObject>(right));
        check(same == pair.get("same_reference").boolean,
              where + ": original reference identity differs: " + pair.get("left").text + "/" + pair.get("right").text);
    }
}

std::unique_ptr<LslInstance> restore(std::shared_ptr<const LslProgram> program, const LslHost &host,
                                     const LslCheckpoint &checkpoint, bool persistent) {
    const auto encoded = persistent ? encode_persistent_lsl_checkpoint(checkpoint) : encode_lsl_checkpoint(checkpoint);
    const auto decoded = decode_lsl_checkpoint(encoded);
    auto instance = std::make_unique<LslInstance>(std::move(program), LslContext{}, host);
    check(decoded && instance->restore_checkpoint(*decoded), "Native array checkpoint restore rejected");
    return instance;
}

LslCheckpoint checkpoint(const LslInstance &instance) {
    const auto result = instance.checkpoint();
    check(result.has_value(), "Object-array checkpoint missing");
    return *result;
}

void fault(const std::string &actual, const network::Value &expected) {
    auto type = expected.get("type").text;
    check(type.starts_with("System."), "Unexpected original exception type");
    type.erase(0, 7);
    check(actual == type + ": " + expected.get("message").text, "Object-array exact fault differs: " + actual);
}

void resume(LslInstance &instance, const std::vector<std::string> &names, const network::Value &metadata, bool migrated,
            std::int64_t &clock, unsigned &sleeps, unsigned expected_sleeps) {
    clock += checkpoint(instance).sleep_remaining + 1;
    const auto &expected = metadata.get(migrated ? "final" : "live_resume");
    const auto &expected_fault = metadata.get(migrated ? "resume_exception" : "live_resume_exception");
    constexpr bool partial = false;
    auto previous = instance.checkpoint();
    bool finished = false;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = instance.run(1);
        if (result.status == LslRunStatus::Faulted) {
            check(expected_fault.kind == network::Value::Kind::Map,
                  "Unexpected source Object-array fault: " + result.error);
            fault(result.error, expected_fault);
            check(previous && !instance.checkpoint(), "Faulted VM supplied a checkpoint");
            compare(*previous, names, expected, "Object-array pre-fault state", !partial);
            finished = true;
            break;
        }
        check(result.error.empty() && result.status != LslRunStatus::Sleeping,
              "Object-array replayed Sleep/faulted: " + result.error);
        const auto current = instance.checkpoint();
        check(current.has_value(), "Object-array resumed checkpoint unavailable");
        if (result.status == LslRunStatus::Idle) {
            check(expected_fault.kind != network::Value::Kind::Map, "Original Object-array fault became success");
            compare(*current, names, expected, "Object-array resumed output");
            finished = true;
            break;
        }
        previous = current;
    }
    check(finished && sleeps == expected_sleeps, "Object-array execution bound/Sleep count differs");
}

void source_case(const std::filesystem::path &folder, const network::Value &metadata) {
    const auto source = read(folder / "source.lsl");
    const auto names = declarations(source);
    const auto compiled = compile_lsl(source);
    std::string diagnostics;
    for (const auto &entry : compiled.diagnostics)
        diagnostics += " " + entry.message;
    check(bool(compiled), "Object-array source rejected:" + diagnostics);
    std::int64_t clock = 638000000000000000LL;
    unsigned sleeps = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](std::int32_t) { ++sleeps; };
    auto live = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
    bool paused = false;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = live->run(1);
        check(result.error.empty() && result.status != LslRunStatus::Faulted,
              "Object-array source faulted before capture: " + result.error);
        if (result.status == LslRunStatus::Sleeping) {
            paused = true;
            break;
        }
        check(result.status != LslRunStatus::Idle, "Object-array source completed before Sleep");
    }
    check(paused && sleeps == 1, "Object-array source did not pause exactly once");
    const auto capture = checkpoint(*live);
    compare(capture, names, metadata.get("initial"), "Object-array source capture");
    auto internal = restore(compiled.program, host, capture, false);
    compare(checkpoint(*internal), names, metadata.get("initial"), "Object-array internal reload");
    const auto projected = live->persistent_checkpoint();
    check(projected.has_value(), "Object-array persistent projection missing");
    auto persistent = restore(compiled.program, host, *projected, true);
    compare(checkpoint(*persistent), names, metadata.get("after_load"), "Object-array persistent reload");
    resume(*live, names, metadata, false, clock, sleeps, 1);
    resume(*internal, names, metadata, false, clock, sleeps, 1);
    resume(*persistent, names, metadata, true, clock, sleeps, 1);
    const auto object_bytes = read(folder / "original.yobj"), snapshot_bytes = read(folder / "snapshot.bin");
    const auto object =
        decode_yengine_object_code({reinterpret_cast<const std::uint8_t *>(object_bytes.data()), object_bytes.size()});
    const auto saved =
        decode_yengine_snapshot({reinterpret_cast<const std::uint8_t *>(snapshot_bytes.data()), snapshot_bytes.size()});
    check(object && saved, "Original Object-array object/snapshot rejected");
    unsigned imported_sleeps = 0;
    LslHost import_host = host;
    import_host.request_sleep = [&](std::int32_t) { ++imported_sleeps; };
    LslInstance imported(compiled.program, {}, import_host);
    check(imported.restore_yengine_snapshot(*saved, metadata.get("source_hash").text, source, *object),
          "Original Object-array continuation rejected");
    compare(checkpoint(imported), names, metadata.get("after_load"), "actual Object-array import");
    resume(imported, names, metadata, true, clock, imported_sleeps, 0);
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected original object-array fixture directory");
        const std::filesystem::path root = argv[1];
        const auto text = read(root / "verification.json");
        check(framework::sha256_hex(text) == "ff12a14802dcdf96eb216d068dbd215f9bc6c858e96411dc63f26d81485a81e9",
              "Original object-array proof changed");
        const auto proof = network::parse_osd_json(text);
        check(proof.get("passed").boolean && !proof.get("nativeParityVerified").boolean,
              "Original object-array scope changed");
        for (const auto &[filename, key] :
             std::array<std::pair<const char *, const char *>, 3>{{{"Reference.cs", "generatorSha256"},
                                                                   {"decode.py", "decoderSha256"},
                                                                   {"verify.py", "verifierSha256"}}})
            check(framework::sha256_hex(read(root / filename)) == proof.get(key).text,
                  "Object-array oracle provenance changed");
        unsigned passed = 0;
        std::vector<std::string> failures;
        for (const auto platform : {"windows", "linux"}) {
            const auto &cases = proof.get("platforms").get(platform).get("cases").array;
            check(cases.size() == 8, "Object-array source inventory changed");
            for (const auto &capture : cases) {
                const auto folder = root / platform / capture.get("name").text;
                for (const auto &[filename, digest] : capture.get("files").map)
                    check(framework::sha256_hex(read(folder / filename)) == digest.text,
                          "Original object-array capture changed: " + filename);
                const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
                try {
                    source_case(folder, metadata);
                    ++passed;
                } catch (const std::exception &e) {
                    failures.push_back(std::string(platform) + "/" + capture.get("name").text + ": " + e.what());
                }
            }
        }
        for (const auto &failure : failures)
            std::cerr << failure << "\n";
        check(failures.empty() && passed == 16, "Object-array four-path source parity checks failed");
        collect_lsl_fixed_arrays();
        std::cout << "PASS16 captures x4 native paths; injectedcycle fixture hashes only, no VM cycle claim\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
    return 0;
}
