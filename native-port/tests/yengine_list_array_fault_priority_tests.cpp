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

struct GraphComparison {
    bool compare_cells = true;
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
            check(instance.descriptor->class_index == network::osd_integer(expected.get("class_index")) &&
                      instance.arrays_heap_usage == network::osd_integer(expected.get("arrays_heap_use")),
                  where + ": generated class index/own heap ledger differs");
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

Class wrapper(char family) {
    const auto element = family == 'C' ? "char" : family == 'F' ? "float" : "integer";
    auto descriptor =
        std::make_shared<LslScriptClassDescriptor>(*make_lsl_script_array_descriptor("List2Array-test", element, 1));
    descriptor->class_index = 0;
    const std::array<std::int32_t, 1> lengths{3};
    auto value = std::get<Class>(make_lsl_script_array(descriptor, lengths));
    if (family == 'O')
        lsl_script_class_store_field(value, 5, 0, make_lsl_fixed_array(LslFixedArrayKind::Object, 3));
    return value;
}

LslValue payload(const std::string &name, const Class &target) {
    if (name == "null")
        return LslNullObject{};
    if (name == "raw_char")
        return make_lsl_object_box(LslCharacter{65});
    if (name == "raw_int")
        return make_lsl_object_box(std::int32_t{7});
    if (name == "raw_single")
        return make_lsl_object_box(LslRawSingle{1.5f});
    if (name == "raw_double")
        return make_lsl_object_box(2.5);
    if (name == "raw_bool")
        return make_lsl_object_box(LslRawBoolean{true});
    if (name == "raw_string")
        return make_lsl_reference_string(u"raw");
    if (name == "sdk_int")
        return make_lsl_object_box(LslBoxedInteger{9});
    if (name == "sdk_float")
        return make_lsl_object_box(LslBoxedFloat{3.5});
    if (name == "sdk_string")
        return make_lsl_object_box(LslBoxedString{"sdk"});
    if (name == "sdk_null_string")
        return make_lsl_object_box(LslBoxedNullString{});
    if (name == "sdk_key")
        return make_lsl_object_box(LslBoxedKey{"11111111-2222-3333-4444-555555555555"});
    if (name == "vector")
        return make_lsl_object_box(framework::Vector3d{1, 2, 3});
    if (name == "rotation")
        return make_lsl_object_box(LslRotation{0, 0, 0, 1});
    if (name == "list")
        return std::make_shared<const LslList>(LslList{{make_lsl_object_box(LslBoxedInteger{5})}});
    if (name == "class")
        return target;
    throw std::runtime_error("Unknown backend source payload: " + name);
}

void direct_case(const network::Value &row) {
    const auto family = row.get("family").text.at(0);
    const auto target = wrapper(family);
    const auto name = row.get("label").text;
    const auto source_value = payload(name, target);
    const LslValue source = std::make_shared<const LslList>(LslList{{source_value}});
    const auto backing = row.get("backing").text;
    if (backing == "null")
        lsl_script_class_store_field(target, 5, 0, LslNullObject{});
    else if (backing == "wrong")
        lsl_script_class_store_field(target, 5, 0, make_lsl_reference_string(u"wrong"));
    {
        GraphComparison graph;
        graph.value(target->instance_arrays[5][0], row.get("before"), "prepared backing");
    }
    check(target->arrays_heap_usage == network::osd_integer(row.get("own_before")), "Prepared own ledger differs");
    std::string error;
    try {
        lsl_list_to_script_array(source, network::osd_integer(row.get("source_start")), target,
                                 network::osd_integer(row.get("destination_start")),
                                 network::osd_integer(row.get("count")));
    } catch (const std::exception &e) {
        error = e.what();
    }
    const auto &expected = row.get("error");
    if (expected.kind == network::Value::Kind::Map) {
        auto type = expected.get("type").text;
        check(type.starts_with("System."), "Unexpected original exception type");
        type.erase(0, 7);
        check(error == type + ": " + expected.get("message").text, "Exact fault priority differs: " + error);
    } else
        check(error.empty(), "Unexpected fault: " + error);
    {
        GraphComparison graph;
        graph.value(target->instance_arrays[5][0], row.get("after"), "retained backing");
    }
    check(target->arrays_heap_usage == network::osd_integer(row.get("own_after")), "Helper changed cached own ledger");
    // The backend's cached global ledger is recorded as an invariant. This direct
    // native helper has no VM/global heap counter or admission callback to change.
    check(network::osd_integer(row.get("global_before")) == network::osd_integer(row.get("global_after")),
          "Original global invariant changed");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected original fault-priority fixture directory");
        const std::filesystem::path root = argv[1];
        const auto proof_text = read(root / "verification.json");
        check(framework::sha256_hex(proof_text) == "723b0ba2574e279cccda1ec0fb903d7949d44e41212d0240f9cb9fa1d4218d14",
              "Fault-priority proof changed");
        const auto proof = network::parse_osd_json(proof_text);
        check(proof.get("passed").boolean && !proof.get("nativeParityVerified").boolean,
              "Original proof scope changed");
        check(framework::sha256_hex(read(root / "Reference.cs")) == proof.get("generatorSha256").text &&
                  framework::sha256_hex(read(root / "verify.py")) == proof.get("verifierSha256").text,
              "Oracle provenance changed");
        unsigned checked = 0;
        std::vector<std::string> failures;
        for (const auto platform : {"windows", "linux"}) {
            const auto &inventory = proof.get("platforms").get(platform);
            check(network::osd_integer(inventory.get("directObservations")) == 864 &&
                      inventory.get("cases").array.size() == 4,
                  "Fault-priority case inventory changed");
            for (const auto &capture : inventory.get("cases").array) {
                const auto folder = root / platform / capture.get("name").text;
                for (const auto &[name, digest] : capture.get("files").map)
                    check(framework::sha256_hex(read(folder / name)) == digest.text,
                          "Original fixture file changed: " + name);
                const auto rows = network::parse_osd_json(read(folder / "direct-helper-observations.json"));
                check(rows.array.size() == 216, "Fault-priority matrix changed");
                for (const auto &row : rows.array) {
                    try {
                        direct_case(row);
                        ++checked;
                    } catch (const std::exception &e) {
                        failures.push_back(
                            std::string(platform) + "/" + capture.get("name").text + "/" + row.get("label").text +
                            " src=" + std::to_string(network::osd_integer(row.get("source_start"))) +
                            " dst=" + std::to_string(network::osd_integer(row.get("destination_start"))) +
                            " backing=" + row.get("backing").text +
                            " count=" + std::to_string(network::osd_integer(row.get("count"))) + ": " + e.what());
                    }
                }
            }
        }
        for (const auto &failure : failures)
            std::cerr << failure << "\n";
        check(failures.empty() && checked == 1728, "Fault-priority native checks failed");
        collect_lsl_fixed_arrays();
        std::cout << "PASS 1728 direct List2Array fault-priority rows; original source-generated wrappers, "
                     "backend-injected payloads\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
    return 0;
}
