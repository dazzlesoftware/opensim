// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/script/yengine_object_code.hpp"
#include "opensim/script/yengine_reference_projection.hpp"
#include <algorithm>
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
        R"(\b(?:(?:integer|float|char|vector|rotation|list|string|key|object)(?:\s*\[\s*(?:,\s*)*\])+|integer|float|char|vector|rotation|list|string|key|object|object|string)\s+([A-Za-z_][A-Za-z_0-9]*)\s*(?:=|;))");
    std::vector<std::string> names;
    for (auto it = std::sregex_iterator(source.begin(), source.end(), declaration); it != std::sregex_iterator(); ++it)
        names.push_back((*it)[1].str());
    return names;
}

struct GraphComparison {
    std::map<std::int32_t, const void *> references;
    std::map<const void *, std::int32_t> reverse;

    void reference(std::int32_t id, const void *actual, const std::string &where) {
        check(id > 0 && actual, where + ": invalid reference");
        const auto [forward, inserted] = references.emplace(id, actual);
        check(inserted || forward->second == actual, where + ": original aliases split");
        const auto [backward, new_identity] = reverse.emplace(actual, id);
        check(new_identity || backward->second == id, where + ": distinct original references merged");
    }

    void value(const LslValue &actual, const network::Value &expected, const std::string &where) {
        const auto type = expected.get("type").text;
        const auto unboxed = unbox_lsl_value(actual);
        const LslValue *scalar = &unboxed;
        if (type == "null") {
            check(std::holds_alternative<LslNullObject>(actual) || std::holds_alternative<LslNullString>(actual) ||
                      std::holds_alternative<LslNullList>(actual),
                  where + ": null reference differs");
        } else if (type == "integer") {
            const auto *integer = std::get_if<std::int32_t>(scalar);
            check(integer && *integer == network::osd_integer(expected.get("value")), where + ": Int32 differs");
        } else if (type == "float") {
            const auto *number = std::get_if<double>(scalar);
            check(number &&
                      std::bit_cast<std::uint64_t>(*number) == std::stoull(expected.get("bits").text, nullptr, 16),
                  where + ": binary64 bits differ");
        } else if (type == "char") {
            const auto *character = std::get_if<LslCharacter>(scalar);
            check(character && character->value == network::osd_integer(expected.get("utf16")),
                  where + ": UTF16 character differs");
        } else if (type == "string") {
            const auto units = lsl_string_code_units(actual);
            const auto &expected_units = expected.get("utf16").array;
            check(units && units->size() == expected_units.size(), where + ": string length differs");
            for (std::size_t i = 0; i < expected_units.size(); ++i)
                check((*units)[i] == network::osd_integer(expected_units[i]), where + ": UTF16 unit differs");
        } else if (type == "vector" || type == "rotation") {
            std::vector<double> components;
            if (type == "vector") {
                const auto *value = std::get_if<framework::Vector3d>(scalar);
                check(value, where + ": expected strict SDK Vector3 payload");
                components = {value->x, value->y, value->z};
            } else {
                const auto *value = std::get_if<LslRotation>(scalar);
                check(value, where + ": expected strict SDK Quaternion payload");
                components = {value->x, value->y, value->z, value->w};
            }
            check(components.size() == expected.get("value").array.size(),
                  where + ": aggregate tuple dimensions differ");
            for (std::size_t i = 0; i < components.size(); ++i)
                check(std::bit_cast<std::uint64_t>(components[i]) ==
                          std::stoull(expected.get("value").array[i].get("bits").text, nullptr, 16),
                      where + ": aggregate component binary64 differs");
        } else if (type == "list") {
            const auto *list = std::get_if<std::shared_ptr<const LslList>>(&actual);
            check(list && *list && (*list)->items.size() == expected.get("value").array.size(),
                  where + ": SDK List reference/content inventory differs");
            for (std::size_t i = 0; i < (*list)->items.size(); ++i)
                value((*list)->items[i], expected.get("value").array[i], where + ".data[" + std::to_string(i) + "]");
        } else if (type == "script_class" || type == "script_class_reference") {
            const auto *object = std::get_if<Class>(&actual);
            check(object && *object, where + ": generated class reference missing");
            reference(network::osd_integer(expected.get("reference_id")), object->get(), where);
            if (type == "script_class_reference")
                return;
            const auto &instance = **object;
            check(instance.descriptor && instance.descriptor->canonical_name == expected.get("script_type").text &&
                      instance.descriptor->element_type == expected.get("element_type").text &&
                      instance.descriptor->array_rank == network::osd_integer(expected.get("rank")) &&
                      instance.descriptor->class_index == network::osd_integer(expected.get("class_index")),
                  where + ": generated type descriptor differs");
            if (expected.get("arrays_heap_use").kind == network::Value::Kind::Integer)
                check(instance.arrays_heap_usage == network::osd_integer(expected.get("arrays_heap_use")),
                      where + ": class own heap ledger differs");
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
            const auto element = expected.get("element_type").text;
            const auto expected_kind = element == "System.Double"   ? LslFixedArrayKind::Float
                                       : element == "System.Char"   ? LslFixedArrayKind::Character
                                       : element == "System.Object" ? LslFixedArrayKind::Object
                                                                    : LslFixedArrayKind::Integer;
            check((element == "System.Double" || element == "System.Char" || element == "System.Object" ||
                   element == "System.Int32") &&
                      (*array)->kind == expected_kind,
                  where + ": typed raw backing family differs");
            const auto &items = expected.get("items").array;
            check(lsl_fixed_array_size(*array) == items.size(), where + ": backing length differs");
            for (std::size_t i = 0; i < items.size(); ++i)
                value(lsl_fixed_array_get(*array, i), items[i], where + "[" + std::to_string(i) + "]");
        } else
            throw std::runtime_error(where + ": unreviewed original observation " + type);
    }
};

LslValue reference_root(const LslCheckpoint &checkpoint, const std::vector<std::string> &names, std::string_view path) {
    const auto boundary = path.find_first_of(".[");
    const auto name = path.substr(0, boundary);
    const auto found = std::find(names.begin(), names.end(), name);
    check(found != names.end(), "Unknown original physical reference root " + std::string(path));
    LslValue value = checkpoint.globals.at(static_cast<std::size_t>(found - names.begin()));
    path.remove_prefix(boundary == std::string_view::npos ? path.size() : boundary);
    while (!path.empty()) {
        if (path.starts_with(".obj")) {
            const auto *wrapper = std::get_if<Class>(&value);
            check(wrapper && *wrapper, "Physical reference path expected class");
            value = (*wrapper)->instance_arrays[5].at(0);
            path.remove_prefix(4);
        } else if (path.starts_with(".data[")) {
            path.remove_prefix(6);
            const auto end = path.find(']');
            check(end != std::string_view::npos, "Malformed List physical reference path");
            const auto index = std::stoull(std::string(path.substr(0, end)));
            const auto *list = std::get_if<std::shared_ptr<const LslList>>(&value);
            check(list && *list, "Physical reference path expected List");
            value = (*list)->items.at(index);
            path.remove_prefix(end + 1);
        } else if (path.front() == '[') {
            path.remove_prefix(1);
            const auto end = path.find(']');
            check(end != std::string_view::npos, "Malformed array physical reference path");
            const auto index = std::stoull(std::string(path.substr(0, end)));
            const auto *array = std::get_if<Array>(&value);
            check(array && *array, "Physical reference path expected raw backing array");
            // CLR Array.GetValue freshly boxes primitive array cells for this observer.
            // Object[] and List.Data already store physical references and must retain them.
            const auto primitive = (*array)->kind != LslFixedArrayKind::Object;
            value = lsl_fixed_array_get(*array, index);
            if (primitive)
                value = make_lsl_object_box(std::move(value));
            path.remove_prefix(end + 1);
        } else
            throw std::runtime_error("Unsupported physical reference suffix " + std::string(path));
    }
    return value;
}

const void *identity(const LslValue &value) {
    if (std::holds_alternative<LslNullObject>(value) || std::holds_alternative<LslNullString>(value) ||
        std::holds_alternative<LslNullList>(value))
        return nullptr;
    return std::visit(
        [](const auto &item) -> const void * {
            if constexpr (requires { item.get(); })
                return item.get();
            throw std::runtime_error("Original physical Object identity lacks a native reference carrier");
        },
        value);
}

void reference_pairs(const LslCheckpoint &checkpoint, const std::vector<std::string> &names,
                     const network::Value &expected, const std::string &where) {
    for (const auto &pair : expected.get("object_reference_pairs").array) {
        const auto left_name = pair.get("left").text, right_name = pair.get("right").text;
        const auto left = reference_root(checkpoint, names, left_name);
        const auto right = reference_root(checkpoint, names, right_name);
        const auto observed_identity = [&](const LslValue &value, const std::string &name) {
            try {
                return identity(value);
            } catch (const std::exception &error) {
                throw std::runtime_error(where + ": " + name + " native variant " + std::to_string(value.index()) +
                                         ": " + error.what());
            }
        };
        check((observed_identity(left, left_name) == observed_identity(right, right_name)) ==
                  pair.get("same_reference").boolean,
              where + ": physical alias differs " + left_name + "/" + right_name);
    }
}

void compare(const LslCheckpoint &checkpoint, const std::vector<std::string> &names, const network::Value &expected,
             const std::string &where) {
    const auto &globals = expected.get("globals");
    check(globals.kind == network::Value::Kind::Map && names.size() == checkpoint.globals.size() &&
              globals.map.size() == names.size(),
          where + ": global inventory differs");
    GraphComparison graph;
    for (std::size_t i = 0; i < names.size(); ++i)
        graph.value(checkpoint.globals[i], globals.get(names[i]), where + "." + names[i]);
    reference_pairs(checkpoint, names, expected, where);
}

std::span<const std::uint8_t> bytes(const std::string &value) {
    return {reinterpret_cast<const std::uint8_t *>(value.data()), value.size()};
}

void heap(const LslInstance &instance, const LslCheckpoint &state, const network::Value &expected,
          const std::string &where) {
    if (expected.get("heap_used").kind != network::Value::Kind::Integer)
        return;
    check(state.arrays_heap_usage && state.locals_heap_usage, where + ": imported heap ledgers missing");
    const auto arrays = network::osd_integer(expected.get("arrays_heap_used"));
    const auto locals = network::osd_integer(expected.get("locals_heap_used"));
    check(*state.arrays_heap_usage == arrays && *state.locals_heap_usage == locals,
          where + ": imported global/local heap differs: actual=" + std::to_string(*state.arrays_heap_usage) + "/" +
              std::to_string(*state.locals_heap_usage) + " expected=" + std::to_string(arrays) + "/" +
              std::to_string(locals));
    check(instance.heap_bytes_used() == network::osd_integer(expected.get("heap_used")),
          where + ": imported script heap API differs");
}

std::string native_fault(const network::Value &fault) {
    auto type = fault.get("type").text;
    check(type.starts_with("System."), "Unreviewed original call-location-coercion exception family");
    auto message = fault.get("message").text;
    for (std::size_t at = 0; (at = message.find("\r\n", at)) != std::string::npos;)
        message.replace(at, 2, "\n");
#ifdef _WIN32
    for (std::size_t at = 0; (at = message.find('\n', at)) != std::string::npos; at += 2)
        message.replace(at, 1, "\r\n");
#endif
    return type.substr(7) + ": " + message;
}

std::unique_ptr<LslInstance> restore_native(std::shared_ptr<const LslProgram> program, const LslHost &host,
                                            const LslCheckpoint &state, bool persistent) {
    const auto wire = persistent ? encode_persistent_lsl_checkpoint(state) : encode_lsl_checkpoint(state);
    const auto saved = decode_lsl_checkpoint(wire);
    check(saved && (persistent || encode_lsl_checkpoint(*saved) == wire),
          "Call location coercion checkpoint codec rejected");
    auto instance = std::make_unique<LslInstance>(std::move(program), LslContext{}, host);
    check(instance->restore_checkpoint(*saved), "Call location coercion native checkpoint restore rejected");
    return instance;
}

void resume(LslInstance &instance, std::int64_t &clock, const std::vector<std::string> &names,
            const network::Value &row, bool migrated, unsigned &sleeps, const std::string &where) {
    const auto &stage = row.get(migrated ? "final" : "live_resume");
    const auto &fault = row.get(migrated ? "resume_exception" : "live_resume_exception");
    auto previous = instance.checkpoint();
    check(previous.has_value(), where + ": resume checkpoint missing");
    clock += previous->sleep_remaining + 1;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = instance.run(1);
        if (result.status == LslRunStatus::Faulted) {
            check(fault.kind == network::Value::Kind::Map && result.error == native_fault(fault),
                  where + ": original call location coercion fault differs: " + result.error);
            check(sleeps == 1, where + ": call location coercion arguments replayed Sleep before fault");
            // Compare the last safe state even when source appended/rebound a
            // List before a later conversion fault. Faulted VMs cannot checkpoint.
            compare(*previous, names, stage, where + " before original null-child fault");
            heap(instance, *previous, stage, where + " before original null-child fault");
            return;
        }
        check(result.error.empty() && result.status != LslRunStatus::Sleeping,
              where + ": call location coercion resume faulted or replayed Sleep: " + result.error);
        const auto current = instance.checkpoint();
        check(current.has_value(), where + ": resumed checkpoint missing");
        if (result.status == LslRunStatus::Idle) {
            check(fault.kind != network::Value::Kind::Map,
                  where + ": original call location coercion fault became success");
            compare(*current, names, stage, where + " final");
            heap(instance, *current, stage, where + " final");
            check(instance.run(1).status == LslRunStatus::Idle && sleeps == 1, where + ": entry replayed");
            return;
        }
        previous = current;
    }
    throw std::runtime_error(where + ": call location coercion resume exceeded execution bound");
}

unsigned source_case(const std::filesystem::path &folder, const network::Value &proof_row,
                     std::vector<std::string> &failures) {
    const auto source = read(folder / "source.lsl"), metadata_text = read(folder / "metadata.json");
    const auto snapshot_wire = read(folder / "snapshot.bin"), object_wire = read(folder / "original.yobj");
    check(framework::sha256_hex(source) == proof_row.get("sourceSha256").text &&
              framework::sha256_hex(metadata_text) == proof_row.get("metadataSha256").text &&
              framework::sha256_hex(snapshot_wire) == proof_row.get("snapshotSha256").text &&
              framework::sha256_hex(object_wire) == proof_row.get("objectSha256").text,
          "Original call-location-coercion fixture artifact changed");
    const auto row = network::parse_osd_json(metadata_text);
    const auto snapshot = decode_yengine_snapshot(bytes(snapshot_wire));
    const auto object = decode_yengine_object_code(bytes(object_wire));
    check(snapshot && object && object->source_hash == row.get("source_hash").text && row.get("accepted").boolean &&
              row.get("suspended").boolean && row.get("migrated").boolean,
          "Original call-location-coercion capture/object context rejected");
    const auto prefix = folder.parent_path().filename().string() + "/" + folder.filename().string();
    const auto compiled = compile_lsl(source);
    std::string diagnostics;
    for (const auto &diagnostic : compiled.diagnostics)
        diagnostics += " " + diagnostic.message;
    check(bool(compiled), "Original call-location-coercion source rejected:" + diagnostics);
    const auto names = declarations(source);
    std::int64_t clock = 638000000000000000LL;
    unsigned sleeps = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](std::int32_t) { ++sleeps; };
    auto live = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
    bool suspended = false;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = live->run(1);
        check(result.error.empty(), "Accessor-evaluation source faulted before capture: " + result.error);
        if (result.status == LslRunStatus::Sleeping) {
            suspended = true;
            break;
        }
        check(result.status != LslRunStatus::Idle, "Accessor-evaluation source completed before expected Sleep");
    }
    check(suspended && sleeps == 1, "Accessor-evaluation source did not suspend exactly once");
    const auto captured = live->checkpoint();
    check(captured.has_value(), "Accessor-evaluation source capture missing");
    compare(*captured, names, row.get("initial"), prefix + "/live capture");
    heap(*live, *captured, row.get("initial"), prefix + "/live capture");

    struct Path {
        std::string name;
        bool migrated;
        std::unique_ptr<LslInstance> instance;
    };

    std::vector<Path> paths;
    paths.push_back({"live", false, std::move(live)});
    auto add_path = [&](std::string name, bool migrated, auto &&create) {
        try {
            auto instance = create();
            const auto state = instance->checkpoint();
            check(state.has_value(), prefix + "/" + name + ": capture missing");
            compare(*state, names, row.get(migrated ? "after_load" : "initial"), prefix + "/" + name + " capture");
            heap(*instance, *state, row.get(migrated ? "after_load" : "initial"), prefix + "/" + name + " capture");
            paths.push_back({std::move(name), migrated, std::move(instance)});
        } catch (const std::exception &error) {
            failures.push_back(prefix + "/" + name + ": " + error.what());
        }
    };
    add_path("internal", false, [&] { return restore_native(compiled.program, host, *captured, false); });
    add_path("persistent", true, [&] {
        const auto state = paths[0].instance->persistent_checkpoint();
        check(state.has_value(), "Accessor-evaluation persistent capture missing");
        return restore_native(compiled.program, host, *state, true);
    });
    add_path("original import", true, [&] {
        auto instance = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
        check(instance->restore_yengine_snapshot(*snapshot, row.get("source_hash").text, source, *object),
              "Original call-location-coercion class/frame import rejected");
        return instance;
    });
    unsigned passed = 0;
    for (auto &path : paths) {
        try {
            resume(*path.instance, clock, names, row, path.migrated, sleeps, prefix + "/" + path.name);
            ++passed;
        } catch (const std::exception &error) {
            failures.push_back(prefix + "/" + path.name + ": " + error.what());
        }
    }
    return passed;
}

} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected original call-location-coercion fixture directory");
        const std::filesystem::path root = argv[1];
        const auto text = read(root / "verification.json");
        check(framework::sha256_hex(text) == "bde4566e76280b24c575e8471d7566d009ae9b4b35c455215b9def80cbf17e87",
              "Original call location coercion proof changed");
        const auto proof = network::parse_osd_json(text);
        check(proof.get("passed").boolean && !proof.get("nativeParityVerified").boolean &&
                  framework::sha256_hex(read(root / "Reference.cs")) == proof.get("generatorSha256").text &&
                  framework::sha256_hex(read(root / "verify.py")) == proof.get("verifierSha256").text &&
                  framework::sha256_hex(read(root / "decode.py")) == proof.get("decoderSha256").text &&
                  framework::sha256_hex(read(root / "wire_support.py")) == proof.get("wireSupportSha256").text,
              "Original call-location-coercion evidence scope/provenance changed");
        std::vector<std::string> failures;
        unsigned passed = 0, cases = 0;
        for (const auto platform : {"windows", "linux"}) {
            const auto &rows = proof.get("platforms").get(platform).get("cases").array;
            check(rows.size() == 8, "Original call location coercion source inventory differs");
            for (const auto &row : rows) {
                const auto label = std::string(platform) + "/" + row.get("name").text;
                try {
                    passed += source_case(root / platform / row.get("name").text, row, failures);
                    ++cases;
                } catch (const std::exception &error) {
                    failures.push_back(label + ": " + error.what());
                }
            }
        }
        collect_lsl_fixed_arrays();
        collect_yengine_managed_cycles();
        for (const auto &failure : failures)
            std::cerr << "FAIL " << failure << '\n';
        std::cout << "Verified " << passed
                  << "/64 call location coercion paths from16 actual original captures; "
                     "implicit conversions retain deferred locations; explicit conversions retain values; fields/API "
                     "globals compared.\n";
        return passed == 64 && cases == 16 && failures.empty() ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
