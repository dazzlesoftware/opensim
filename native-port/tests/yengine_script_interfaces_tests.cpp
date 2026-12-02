// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/script/lsl_interface_table.hpp"
#include "opensim/framework/text.hpp"
#include "opensim/script/yengine_object_code.hpp"
#include "opensim/script/yengine_reference_projection.hpp"
#include <algorithm>
#include <array>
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
        R"(\b(?:integer|float|char|object|string|key|list|vector|rotation|array|Base|Derived|Box|Other|Reader|Writer|Empty|First|Second)(?:\s*\[\s*(?:,\s*)*\])*\s+([A-Za-z_][A-Za-z_0-9]*)\s*(?:=|;))");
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
            check(std::holds_alternative<LslNullObject>(actual) || std::holds_alternative<LslNullList>(actual) ||
                      is_null_lsl_string(actual),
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
            if (expected.get("clr").text.ends_with("+LSLString"))
                check(std::holds_alternative<LslBoxedString>(raw) || std::holds_alternative<LslBoxedUtf16String>(raw) ||
                          std::holds_alternative<LslBoxedNullString>(raw),
                      where + ": expected SDK LSLString rather than raw String/key payload");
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
            const auto base = expected.get("base_type").text;
            check(base == (instance.descriptor->base_types.empty() ? std::string{}
                                                                   : instance.descriptor->base_types[0].canonical_name),
                  where + ": actual subtype lineage differs");
            const auto &slots = expected.get("virtual_slots").array;
            check(slots.size() == instance.descriptor->virtual_slots.size(), where + ": virtual slot count differs");
            for (std::size_t slot = 0; slot < slots.size(); ++slot) {
                const auto &binding = instance.descriptor->virtual_slots[slot];
                check(slots[slot].get("index").integer == slot &&
                          slots[slot].get("method").text == binding.source_method &&
                          slots[slot].get("target_is_self").boolean && !binding.native_function.empty(),
                      where + ": trusted effective virtual slot differs");
            }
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
            constexpr std::array<std::string_view, 11> lane_names{
                "iarArrays",    "iarChars",   "iarFloats",  "iarIntegers",  "iarLists",      "iarObjects",
                "iarRotations", "iarStrings", "iarVectors", "iarSDTClObjs", "iarSDTIntfObjs"};
            const auto &fields = expected.get("instance_fields");
            check(fields.kind == network::Value::Kind::Map, where + ": original field-lane observation missing");
            for (std::size_t lane = 0; lane < lane_names.size(); ++lane) {
                const auto &observed = fields.get(std::string(lane_names[lane])).array;
                check(instance.instance_arrays[lane].size() == observed.size(),
                      where + ": physical field-lane size differs");
                for (std::size_t index = 0; index < observed.size(); ++index)
                    value(instance.instance_arrays[lane][index], observed[index],
                          where + ".lane" + std::to_string(lane));
            }
        } else if ((type == "clr_array" || type == "array_reference") &&
                   (std::holds_alternative<std::shared_ptr<const LslInterfaceTable>>(actual) ||
                    expected.get("element_type").text == "System.Delegate")) {
            const auto table = std::get<std::shared_ptr<const LslInterfaceTable>>(actual);
            check(bool(table), where + ": interface table missing");
            reference(network::osd_integer(expected.get("reference_id")), table.get(), where);
            if (type == "array_reference")
                return;
            const auto &items = expected.get("items").array;
            check(table->methods.size() == items.size(), where + ": erased delegate table length differs");
            for (std::size_t i = 0; i < items.size(); ++i) {
                const auto &entry = items[i];
                const auto &method = table->methods[i];
                if (entry.get("type").text == "null") {
                    check(!method, where + ": null delegate slot differs");
                    continue;
                }
                check(bool(method), where + ": delegate node missing");
                reference(network::osd_integer(entry.get("reference_id")), method.get(), where + ".delegate");
                if (entry.get("type").text == "delegate_reference")
                    continue;
                check(entry.get("type").text == "delegate" && method->source_method == entry.get("method").text &&
                          method->delegate_signature == entry.get("delegate_type").text &&
                          !method->native_function.empty(),
                      where + ": source-qualified delegate metadata differs");
                value(LslValue{method->target}, entry.get("target"), where + ".target");
            }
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
        } else if (type == "associative")
            throw std::runtime_error(where +
                                     ": REQUIRED pending associative-array field carrier; this case is not skipped");
        else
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
    const auto index = std::stoul(name.substr(bracket + 1));
    if (const auto *instance = std::get_if<Class>(&value)) {
        const std::array<std::int32_t, 1> indices{static_cast<std::int32_t>(index)};
        return lsl_script_array_get(*instance, indices);
    }
    return lsl_fixed_array_get(std::get<Array>(value), index);
}

struct ObservedReference {
    LslValue value = LslNullObject{};
    std::shared_ptr<const LslInterfaceDelegate> delegate;
    bool delegate_slot = false;

    const void *pointer() const {
        return delegate_slot ? delegate.get() : identity_pointer(value);
    }

    bool is_null() const {
        return delegate_slot ? !delegate : std::holds_alternative<LslNullObject>(value) || is_null_lsl_string(value);
    }
};

ObservedReference observed_reference(const LslCheckpoint &checkpoint, const std::vector<std::string> &names,
                                     const std::string &name) {
    const auto bracket = name.find('[');
    if (bracket != std::string::npos) {
        const auto base = named_reference(checkpoint, names, name.substr(0, bracket));
        if (const auto *table = std::get_if<std::shared_ptr<const LslInterfaceTable>>(&base); table && *table) {
            const auto slot = std::stoul(name.substr(bracket + 1));
            check(slot < (*table)->methods.size(), "Original delegate reference slot missing: " + name);
            return {LslNullObject{}, (*table)->methods[slot], true};
        }
    }
    return {named_reference(checkpoint, names, name), {}, false};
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
        const auto left = observed_reference(checkpoint, names, pair.get("left").text);
        const auto right = observed_reference(checkpoint, names, pair.get("right").text);
        const auto lp = left.pointer(), rp = right.pointer();
        // These original observations address reference carriers, including boxes.
        // Equal pointerless primitive contents cannot establish CLR identity.
        const bool same = (lp && rp && lp == rp) || (left.is_null() && right.is_null());
        check(same == pair.get("same_reference").boolean,
              where + ": original reference identity differs: " + pair.get("left").text + "/" + pair.get("right").text);
        if ((left.delegate_slot || right.delegate_slot) &&
            pair.get("object_equals").kind == network::Value::Kind::Boolean) {
            const bool equals = same || (left.delegate_slot && right.delegate_slot && left.delegate && right.delegate &&
                                         same_lsl_interface_delegate(*left.delegate, *right.delegate));
            check(equals == pair.get("object_equals").boolean,
                  where + ": original delegate semantic equality differs: " + pair.get("left").text + "/" +
                      pair.get("right").text);
        }
    }
}

// Original methods carry an XMRInstAbstract receiver; ordinary instance
// methods/$new/$ctor carry the distinct XMRSDTypeClObj receiver. Compare the
// retained instance graph independently of native interpreter frame numbering.
// Original runtime Instance markers are not class receivers. Validate actual
// retained native class roots against the full original graph without fabricating
// a CLR frame-slot-to-hidden-receiver equivalence.
void retained_class_roots(const LslCheckpoint &state, const network::Value &original,
                          const std::vector<std::string> &names) {
    std::map<const LslScriptClass *, Class> instances;
    std::set<const void *> seen;
    std::function<void(const LslValue &)> visit = [&](const LslValue &value) {
        if (const auto *table = std::get_if<std::shared_ptr<const LslInterfaceTable>>(&value); table && *table) {
            for (const auto &method : (*table)->methods)
                if (method && method->target)
                    visit(LslValue{method->target});
        } else if (const auto *instance = std::get_if<Class>(&value); instance && *instance) {
            instances.emplace(instance->get(), *instance);
            if (!seen.insert(instance->get()).second)
                return;
            for (const auto &lane : (*instance)->instance_arrays)
                for (const auto &field : lane)
                    visit(field);
        } else if (const auto *array = std::get_if<Array>(&value); array && *array) {
            if (!seen.insert(array->get()).second)
                return;
            for (std::size_t i = 0; i < lsl_fixed_array_size(*array); ++i)
                visit(lsl_fixed_array_get(*array, i));
        } else if (const auto *list = std::get_if<std::shared_ptr<const LslList>>(&value); list && *list) {
            if (!seen.insert(list->get()).second)
                return;
            for (const auto &item : (*list)->items)
                visit(item);
        } else if (const auto *box = std::get_if<std::shared_ptr<const LslObjectBox>>(&value); box && *box) {
            if (seen.insert(box->get()).second)
                visit((*box)->value);
        }
    };
    auto evaluations = [&](const auto &values) {
        for (const auto &entry : values)
            visit(entry.value);
    };
    auto frame = [&](const auto &entry) {
        for (const auto &local : entry.locals)
            visit(local);
        evaluations(entry.evaluations);
    };
    for (const auto &global : state.globals)
        visit(global);
    for (const auto &local : state.locals)
        visit(local);
    evaluations(state.evaluations);
    if (state.capture_point)
        evaluations(state.capture_point->evaluations);
    for (const auto &entry : state.call_stack) {
        frame(entry);
        if (entry.capture_point)
            evaluations(entry.capture_point->evaluations);
    }
    for (const auto &entry : state.resume_frames)
        frame(entry);
    std::vector<const network::Value *> definitions;
    bool ordinary_frame = false;
    std::function<void(const network::Value &)> observe = [&](const network::Value &value) {
        if (value.kind == network::Value::Kind::Map) {
            if (value.get("type").text == "script_class")
                definitions.push_back(&value);
            for (const auto &[key, child] : value.map)
                observe(child);
        } else if (value.kind == network::Value::Kind::Array)
            for (const auto &child : value.array)
                observe(child);
    };
    observe(original);
    for (const auto &entry : original.get("frames").array)
        ordinary_frame |= entry.get("function").text.find('.') != std::string::npos;
    check(!ordinary_frame || definitions.empty() || !instances.empty(),
          "Ordinary method/constructor frame lost all retained native class roots");
    GraphComparison graph;
    for (std::size_t index = 0; index < names.size(); ++index)
        graph.value(state.globals[index], original.get("globals").get(names[index]), "retained graph globals");
    for (const auto &[pointer, instance] : instances) {
        bool matched = false;
        for (const auto *definition : definitions) {
            auto candidate = graph;
            try {
                candidate.value(instance, *definition, "retained class frame root");
                graph = std::move(candidate);
                matched = true;
                break;
            } catch (const std::exception &) {
                // Try the next actual original instance, never ignore a root.
            }
        }
        check(matched, "Retained native class root has no matching original graph/identity/physical lanes");
    }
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
    check(type.starts_with("System."), "Unreviewed original ordinary-class exception family");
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
    check(saved && (persistent || encode_lsl_checkpoint(*saved) == wire), "Ordinary class checkpoint codec rejected");
    auto instance = std::make_unique<LslInstance>(std::move(program), LslContext{}, host);
    check(instance->restore_checkpoint(*saved), "Ordinary class native checkpoint restore rejected");
    return instance;
}

const network::Value &cache_observation(const network::Value &proof, std::string_view stage) {
    if (proof.get("cacheStages").kind == network::Value::Kind::Map)
        return proof.get("cacheStages").get(std::string(stage));
    const auto key = stage == "initial"       ? "initialCache"
                     : stage == "after_load"  ? "loadedCache"
                     : stage == "live_resume" ? "liveResumedCache"
                                              : "resumedCache";
    return proof.get(key);
}

void compare_cache(const LslCheckpoint &state, const std::vector<std::string> &names, const network::Value &proof,
                   std::string_view stage, const std::string &where) {
    const auto &expected = cache_observation(proof, stage);
    if (expected.kind != network::Value::Kind::Array)
        return; // Proof explicitly has no cache instrument for this phase.
    for (const auto &row : expected.array) {
        const auto value = named_reference(state, names, row.get("global").text);
        const auto instance = std::get<Class>(value);
        check(instance && instance->descriptor->canonical_name == row.get("class_name").text &&
                  instance->arrays_heap_usage == network::osd_integer(row.get("own_heap")),
              where + ": cached class differs");
        if (row.get("table_cache_is_null").boolean) {
            // Original generated array classes have no interface cache (iDynMeths == null).
            // The native vector represents that absence with no entries.
            check(row.get("tables").kind == network::Value::Kind::Undefined &&
                      instance->descriptor->interface_implementations.empty() && instance->interface_tables.empty(),
                  where + ": absent interface cache differs");
            continue;
        }
        const auto &tables = row.get("tables").array;
        check(!row.get("table_cache_is_null").boolean && instance->interface_tables.size() == tables.size(),
              where + ": eager cache count differs");
        for (std::size_t i = 0; i < tables.size(); ++i) {
            const auto &entry = tables[i];
            const auto &table = instance->interface_tables[i];
            check(entry.get("slot").integer == i && bool(table) != entry.get("is_null").boolean,
                  where + ": cache slot differs");
            if (!table)
                continue;
            check(table->methods.size() == entry.get("length").integer, where + ": cache delegate count differs");
            const auto &methods = entry.get("methods").array;
            const auto &targets = entry.get("target_is_self").array;
            check(methods.size() == table->methods.size() && targets.size() == methods.size(),
                  where + ": cache oracle shape differs");
            for (std::size_t method = 0; method < methods.size(); ++method)
                check(table->methods[method] && table->methods[method]->source_method == methods[method].text &&
                          (table->methods[method]->target == instance) == targets[method].boolean,
                      where + ": effective cache binding/target differs");
            check(lsl_interface_table_object_size(table) == entry.get("size").get("heapSize").integer,
                  where + ": interface payload size differs");
            std::set<std::string> aliases, observed;
            for (const auto &alias : entry.get("aliases").array)
                aliases.insert(alias.text);
            for (const auto &name : names)
                if (identity_pointer(named_reference(state, names, name)) == table.get())
                    observed.insert(name);
            // Original named object-array cell aliases are explicit oracle entries.
            for (const auto &name : aliases)
                if (name.find('[') != std::string::npos &&
                    identity_pointer(named_reference(state, names, name)) == table.get())
                    observed.insert(name);
            check(observed == aliases, where + ": cache/stored alias split differs");
        }
    }
}

void compare_interface_parameters(const LslCheckpoint &state, const std::vector<std::string> &names,
                                  const std::string &case_name) {
    if (case_name != "interface_local_parameter_return")
        return;
    const auto value = named_reference(state, names, "alias");
    check(state.function.starts_with("Echo:") && state.locals.size() == 2 &&
              identity_pointer(state.locals[0]) == identity_pointer(value) &&
              identity_pointer(state.locals[1]) == identity_pointer(value),
          "Load recached interface parameter/local before actual source resume");
}

void resume(LslInstance &instance, std::int64_t &clock, const std::vector<std::string> &names,
            const network::Value &row, const network::Value &proof, bool migrated, unsigned &sleeps,
            const std::string &where) {
    const auto &stage = row.get(migrated ? "final" : "live_resume");
    const auto &fault = row.get(migrated ? "resume_exception" : "live_resume_exception");
    const auto before_sleeps = sleeps;
    auto previous = instance.checkpoint();
    check(previous.has_value(), where + ": resume checkpoint missing");
    clock += previous->sleep_remaining + 1;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = instance.run(1);
        if (result.status == LslRunStatus::Faulted) {
            check(fault.kind == network::Value::Kind::Map && result.error == native_fault(fault),
                  where + ": original ordinary class fault differs: " + result.error);
            check(sleeps == before_sleeps, where + ": interface arguments replayed Sleep before fault");
            // These original faults occur before destination/global mutation.
            // Compare the last successful checkpoint because faulted VMs cannot checkpoint.
            compare(*previous, names, stage, where + " before original ordinary-class fault");
            heap(instance, *previous, stage, where + " before original ordinary-class fault");
            return;
        }
        check(result.error.empty(), where + ": interface resume faulted: " + result.error);
        const auto current = instance.checkpoint();
        check(current.has_value(), where + ": resumed checkpoint missing");
        if (result.status == LslRunStatus::Sleeping) {
            check(fault.kind != network::Value::Kind::Map && !stage.get("frames").array.empty() &&
                      sleeps == before_sleeps + 1,
                  where + ": unexpected/replayed interface Sleep");
            compare(*current, names, stage, where + " next capture");
            heap(instance, *current, stage, where + " next capture");
            compare_cache(*current, names, proof, migrated ? "final" : "live_resume", where + " next capture");
            return;
        }
        if (result.status == LslRunStatus::Idle) {
            check(fault.kind != network::Value::Kind::Map, where + ": original ordinary class fault became success");
            compare(*current, names, stage, where + " final");
            heap(instance, *current, stage, where + " final");
            compare_cache(*current, names, proof, migrated ? "final" : "live_resume", where + " final cache");
            check(instance.run(1).status == LslRunStatus::Idle && sleeps == before_sleeps, where + ": entry replayed");
            return;
        }
        previous = current;
    }
    throw std::runtime_error(where + ": ordinary class resume exceeded execution bound");
}

unsigned source_case(const std::filesystem::path &folder, const network::Value &proof_row,
                     std::vector<std::string> &failures) {
    const auto source = read(folder / "source.lsl"), metadata_text = read(folder / "metadata.json");
    const auto snapshot_wire = read(folder / "snapshot.bin"), object_wire = read(folder / "original.yobj");
    check(framework::sha256_hex(source) == proof_row.get("sourceSha256").text &&
              framework::sha256_hex(metadata_text) == proof_row.get("metadataSha256").text &&
              framework::sha256_hex(snapshot_wire) == proof_row.get("snapshotSha256").text &&
              framework::sha256_hex(object_wire) == proof_row.get("objectSha256").text,
          "Original ordinary-class fixture artifact changed");
    const auto row = network::parse_osd_json(metadata_text);
    const auto snapshot = decode_yengine_snapshot(bytes(snapshot_wire));
    const auto object = decode_yengine_object_code(bytes(object_wire));
    check(snapshot && object && object->source_hash == row.get("source_hash").text && row.get("accepted").boolean &&
              row.get("suspended").boolean && row.get("migrated").boolean,
          "Original ordinary-class capture/object context rejected");
    const auto prefix = folder.parent_path().filename().string() + "/" + folder.filename().string();
    const auto compiled = compile_lsl(source);
    std::string diagnostics;
    for (const auto &diagnostic : compiled.diagnostics)
        diagnostics += " " + diagnostic.message;
    check(bool(compiled), "Original ordinary-class source rejected:" + diagnostics);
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
        check(result.error.empty(), "Inheritance source faulted before capture: " + result.error);
        if (result.status == LslRunStatus::Sleeping) {
            suspended = true;
            break;
        }
        check(result.status != LslRunStatus::Idle, "Inheritance source completed before expected Sleep");
    }
    check(suspended && sleeps == 1, "Inheritance source did not suspend exactly once");
    const auto captured = live->checkpoint();
    check(captured.has_value(), "Inheritance source capture missing");
    compare(*captured, names, row.get("initial"), prefix + "/live capture");

    heap(*live, *captured, row.get("initial"), prefix + "/live capture");
    retained_class_roots(*captured, row.get("initial"), names);
    compare_cache(*captured, names, proof_row, "initial", prefix + " live cache");
    compare_interface_parameters(*captured, names, folder.filename().string());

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
            retained_class_roots(*state, row.get(migrated ? "after_load" : "initial"), names);
            compare_cache(*state, names, proof_row, migrated ? "after_load" : "initial",
                          prefix + "/" + name + " cache");
            compare_interface_parameters(*state, names, folder.filename().string());

            paths.push_back({std::move(name), migrated, std::move(instance)});
        } catch (const std::exception &error) {
            failures.push_back(prefix + "/" + name + ": " + error.what());
        }
    };
    add_path("internal", false, [&] { return restore_native(compiled.program, host, *captured, false); });
    add_path("persistent", true, [&] {
        const auto state = paths[0].instance->persistent_checkpoint();
        check(state.has_value(), "Inheritance persistent capture missing");
        return restore_native(compiled.program, host, *state, true);
    });
    add_path("original import", true, [&] {
        auto instance = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
        check(instance->restore_yengine_snapshot(*snapshot, row.get("source_hash").text, source, *object),
              "Original ordinary-class class/frame import rejected");
        return instance;
    });
    unsigned passed = 0;
    for (auto &path : paths) {
        try {
            resume(*path.instance, clock, names, row, proof_row, path.migrated, sleeps, prefix + "/" + path.name);
            ++passed;
        } catch (const std::exception &error) {
            failures.push_back(prefix + "/" + path.name + ": " + error.what());
        }
    }
    return passed;
}

} // namespace

unsigned initial_fault_case(const std::filesystem::path &folder, const std::string &metadata_hash) {
    const auto metadata = read(folder / "metadata.json");
    check(framework::sha256_hex(metadata) == metadata_hash, "Original initial fault metadata changed");
    const auto row = network::parse_osd_json(metadata);
    const auto source = read(folder / "source.lsl");
    check(framework::sha256_hex(source) == row.get("sha256").get("source.lsl").text && row.get("accepted").boolean &&
              !row.get("suspended").boolean && row.get("initial_exception").kind == network::Value::Kind::Map,
          "Initial interface fault evidence differs");
    const auto compiled = compile_lsl(source);
    check(bool(compiled), "Initial interface fault source rejected");
    std::int64_t clock = 638000000000000000LL;
    unsigned sleeps = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](auto) { ++sleeps; };
    LslInstance instance(compiled.program, LslContext{}, host);
    auto previous = instance.checkpoint();
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = instance.run(1);
        if (result.status == LslRunStatus::Faulted) {
            check(previous && result.error == native_fault(row.get("initial_exception")) && sleeps == 0,
                  "Initial interface fault family/message/effects differ: " + result.error);
            compare(*previous, declarations(source), row.get("initial"), "initial fault globals");
            heap(instance, *previous, row.get("initial"), "initial fault heap");
            return 1;
        }
        check(result.status != LslRunStatus::Idle && result.status != LslRunStatus::Sleeping && result.error.empty(),
              "Initial interface fault became success/suspension");
        previous = instance.checkpoint();
    }
    throw std::runtime_error("Initial interface fault execution bound exceeded");
}

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected combined immutable interface fixture root");
        const std::filesystem::path root = argv[1];
        const std::array<std::pair<std::string_view, std::string_view>, 6> proofs{
            {{"phase54", "2cd6b41a46a7c45240b84e9f67654758e7120980c865f1cef05ddd52b5f2d3bd"},
             {"phase55", "8b821785960781538f63f5a150faa9dd13fab7a3bbfd5a075e80b84a600e5fb1"},
             {"phase57", "21026f85d4be3f982dbd616b4ddbf0b9771fbe6ffb4d1c1c5fcad2bee9ef53c4"},
             {"phase58", "0492e66677dedc4bebedc1470b090b6f04acf0dccccd03d846cf5cbcbe17cfd0"},
             {"phase63", "c4e3d235be027ac55a19d2f8f99f6aee4b4ddf624fb58f83ab16a1c9cde1830f"},
             {"phase64", "d92a68ddcb616da5fca9e528ecac0774f0ee803db26178a7b7338a3f29c03c86"}}};
        unsigned paths = 0, captures = 0, fresh = 0, rejected = 0, initial_faults = 0;
        std::vector<std::string> failures;
        for (const auto &[phase, hash] : proofs) {
            const auto folder = root / std::string(phase);
            const auto proof_text = read(folder / "verification.json");
            check(framework::sha256_hex(proof_text) == hash,
                  "Original interface authority changed: " + std::string(phase));
            const auto proof = network::parse_osd_json(proof_text);
            check(framework::sha256_hex(read(folder / "Reference.cs")) == proof.get("generatorSha256").text,
                  "Original interface generator changed");
            if (proof.get("decoderSha256").kind == network::Value::Kind::String)
                check(framework::sha256_hex(read(folder / "decode.py")) == proof.get("decoderSha256").text,
                      "Original interface decoder changed");
            if (proof.get("verifierSha256").kind == network::Value::Kind::String)
                check(framework::sha256_hex(read(folder / "verify.py")) == proof.get("verifierSha256").text,
                      "Original interface verifier changed");
            std::set<std::pair<std::string, std::string>> seen;
            for (const auto &entry : proof.get("cases").array) {
                const auto platform = entry.get("platform").text, name = entry.get("name").text;
                check((platform == "windows" || platform == "linux") && seen.emplace(platform, name).second,
                      "Unexpected/duplicate primary interface proof record");
                const auto case_folder = folder / platform / name;
                if (entry.get("captured").kind == network::Value::Kind::Boolean && !entry.get("captured").boolean) {
                    initial_faults += initial_fault_case(case_folder, entry.get("metadataSha256").text);
                    initial_faults += initial_fault_case(folder / (platform + "-fresh") / name,
                                                         entry.get("freshMetadataSha256").text);
                    continue;
                }
                ++captures;
                try {
                    paths += source_case(case_folder, entry, failures);
                } catch (const std::exception &error) {
                    failures.push_back(std::string(phase) + "/" + platform + "/" + name + ": " + error.what());
                }
                const auto imported_text = read(folder / (platform + "-fresh") / name / "metadata.json");
                check(framework::sha256_hex(imported_text) == entry.get("freshMetadataSha256").text,
                      "Original fresh interface import record changed");
                const auto imported = network::parse_osd_json(imported_text);
                const auto original = network::parse_osd_json(read(case_folder / "metadata.json"));
                check(imported.get("accepted").boolean && imported.get("imported_capture").boolean,
                      "Original fresh interface import did not execute");
                const auto &expected_fault = original.get("resume_exception");
                const auto &actual_fault = imported.get("initial_exception");
                check((expected_fault.kind == network::Value::Kind::Map) ==
                              (actual_fault.kind == network::Value::Kind::Map) &&
                          (expected_fault.kind != network::Value::Kind::Map ||
                           (expected_fault.get("type").text == actual_fault.get("type").text &&
                            expected_fault.get("message").text == actual_fault.get("message").text)),
                      "Original fresh interface fault outcome differs");
                for (const auto field : {"globals", "heap_used", "heap_left", "arrays_heap_used", "locals_heap_used",
                                         "object_reference_pairs", "frames"})
                    check(network::osd_json(imported.get("initial").get(field)) ==
                              network::osd_json(original.get("final").get(field)),
                          std::string("Original fresh interface final state differs: ") + field);
                ++fresh;
            }
            for (const auto &entry : proof.get("compileFailures").array) {
                const auto source = read(folder / entry.get("platform").text / entry.get("name").text / "source.lsl");
                check(framework::sha256_hex(source) == entry.get("sourceSha256").text &&
                          entry.get("diagnostics").array.size() == 1,
                      "Original interface compiler rejection evidence changed");
                const auto compiled = compile_lsl(source);
                if (compiled || compiled.diagnostics.size() != 1 ||
                    compiled.diagnostics[0].message != entry.get("diagnostics").array[0].text)
                    failures.push_back(std::string(phase) + "/" + entry.get("platform").text + "/" +
                                       entry.get("name").text + ": compiler diagnostic differs");
                else
                    ++rejected;
            }
        }
        collect_lsl_fixed_arrays();
        collect_yengine_managed_cycles();
        std::cout << "Interface source paths " << paths << "/256; captures " << captures << "/64; fresh imports "
                  << fresh << "/64; initial faults " << initial_faults << "/4; compiler rejection controls " << rejected
                  << "/64\n";
        for (const auto &failure : failures)
            std::cerr << "FAIL " << failure << '\n';
        return paths == 256 && captures == 64 && fresh == 64 && initial_faults == 4 && rejected == 64 &&
                       failures.empty()
                   ? 0
                   : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
