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
        R"(\b(?:integer|float|char|object|string|key|list|vector|rotation|array|Base|Derived|Box|Other|Reader|Writer|Empty|First|Second|Holder)(?:\s*\[\s*(?:,\s*)*\])*\s+([A-Za-z_][A-Za-z_0-9]*)\s*(?:=|;))");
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

std::vector<bool> deferred_flags(const LslCheckpoint &state) {
    std::vector<bool> result{state.pending_interface_parameter_restore};
    for (const auto &frame : state.call_stack)
        result.push_back(frame.pending_interface_parameter_restore);
    for (const auto &frame : state.resume_frames)
        result.push_back(frame.pending_interface_parameter_restore);
    for (const auto &context : state.event_contexts) {
        result.push_back(context.pending_interface_parameter_restore);
        for (const auto &frame : context.call_stack)
            result.push_back(frame.pending_interface_parameter_restore);
    }
    return result;
}

void producer_capture_state(const LslCheckpoint &state, const std::vector<std::string> &names,
                            const std::string &case_name) {
    check(state.interface_restore_enabled, "Interface producer source marker lost");
    const auto encoded = encode_lsl_checkpoint(state);
    const auto decoded = decode_lsl_checkpoint(encoded);
    check(decoded && decoded->interface_restore_enabled && deferred_flags(*decoded) == deferred_flags(state),
          "Deferred interface producer flags changed across internal codec");
    if (case_name != "local_receiver")
        return;
    const auto alias = named_reference(state, names, "alias");
    unsigned held = 0;
    const auto inspect = [&](std::string_view function, const std::vector<LslValue> &locals) {
        if (!function.starts_with("Echo"))
            return;
        check(!locals.empty() && identity_pointer(locals[0]) == identity_pointer(alias),
              "Local interface receiver was recached before source frame entry");
        ++held;
    };
    inspect(state.function, state.locals);
    for (const auto &frame : state.call_stack)
        inspect(frame.function, frame.locals);
    for (const auto &frame : state.resume_frames)
        inspect(frame.method, frame.locals);
    check(held > 0, "Captured Echo local receiver frame missing");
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
    auto cache_proof = proof_row;
    auto &cache_stages = cache_proof.map["cacheStages"];
    cache_stages.kind = network::Value::Kind::Map;
    for (const auto *stage : {"initial", "after_load", "live_resume", "final"}) {
        const auto &observed = row.get(stage).get("cached_interfaces");
        check(observed.kind == network::Value::Kind::Array, "Producer oracle cache observation missing");
        cache_stages.map[stage] = observed;
    }
    const auto snapshot = decode_yengine_snapshot(bytes(snapshot_wire));
    const auto object = decode_yengine_object_code(bytes(object_wire));
    check(snapshot && object && object->source_hash == row.get("source_hash").text && row.get("accepted").boolean &&
              row.get("suspended").boolean && row.get("migrated").boolean,
          "Original ordinary-class capture/object context rejected");
    const auto &qualified = proof_row.get("qualifiedFrames").array;
    check(snapshot->managed_frames.size() == qualified.size(), "Original producer frame inventory differs");
    for (std::size_t frame = 0; frame < qualified.size(); ++frame)
        check(snapshot->managed_frames[frame].function == qualified[frame].text,
              "Original exact producer/callee frame identity differs");
    const auto raw_array = [](const YEngineManagedRef &value) -> const YEngineManagedArray & {
        check(value && value->kind == YEngineManagedValue::Kind::Array, "Original producer array missing");
        return std::get<YEngineManagedArray>(value->value);
    };
    const auto raw_alias = raw_array(snapshot->managed_globals[10]).at(0);
    const auto case_name = folder.filename().string();
    if (case_name == "computed_receiver")
        check(raw_array(snapshot->managed_frames[0].slots).at(1) == raw_alias,
              "Original computed receiver temporary lost its alias");
    else if (case_name == "local_receiver")
        check(raw_array(snapshot->managed_frames[1].slots).at(0) == raw_alias,
              "Original local receiver slot lost its alias");
    else if (case_name == "field_receiver") {
        const auto raw_holder = raw_array(snapshot->managed_globals[9]).at(1);
        check(raw_holder->kind == YEngineManagedValue::Kind::ScriptClass &&
                  raw_array(std::get<YEngineManagedScriptClass>(raw_holder->value).instance_arrays.at(10)).at(0) ==
                      raw_alias,
              "Original Holder interface field lost its alias");
    } else if (case_name == "variable_argument") {
        const auto &caller = raw_array(snapshot->managed_frames[0].slots);
        const auto &callee = raw_array(snapshot->managed_frames[1].slots);
        check(caller.at(1)->kind == YEngineManagedValue::Kind::Integer &&
                  callee.at(0)->kind == YEngineManagedValue::Kind::Integer &&
                  std::get<std::int32_t>(caller.at(1)->value) == 3 && std::get<std::int32_t>(callee.at(0)->value) == 3,
              "Original captured caller/callee variable argument differs");
    }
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
    compare_cache(*captured, names, cache_proof, "initial", prefix + " live cache");
    producer_capture_state(*captured, names, folder.filename().string());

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
            compare_cache(*state, names, cache_proof, migrated ? "after_load" : "initial",
                          prefix + "/" + name + " cache");
            producer_capture_state(*state, names, folder.filename().string());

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
            resume(*path.instance, clock, names, row, cache_proof, path.migrated, sleeps, prefix + "/" + path.name);
            ++passed;
        } catch (const std::exception &error) {
            failures.push_back(prefix + "/" + path.name + ": " + error.what());
        }
    }
    return passed;
}

std::uint16_t opcode(const YEngineObjectRecord &record) {
    return record.opcode ? static_cast<std::uint16_t>(*record.opcode) : std::uint16_t{};
}

std::size_t previous_opcode(const YEngineObjectMethod &method, std::size_t index) {
    while (index) {
        --index;
        if (method.records[index].opcode)
            return index;
    }
    throw std::runtime_error("Missing measured previous producer opcode");
}

std::size_t next_opcode(const YEngineObjectMethod &method, std::size_t index) {
    while (index < method.records.size()) {
        if (method.records[index].opcode)
            return index;
        ++index;
    }
    throw std::runtime_error("Missing measured next producer opcode");
}

std::int32_t local_number(const YEngineObjectRecord &record) {
    check(record.kind == YEngineObjectRecordKind::EmitLocal && record.integers.size() == 1,
          "Measured producer local operand missing");
    return record.integers[0];
}

std::size_t invoke_record(const YEngineObjectMethod &method) {
    std::optional<std::size_t> found;
    for (std::size_t index = 0; index < method.records.size(); ++index) {
        const auto &record = method.records[index];
        if (record.kind == YEngineObjectRecordKind::EmitExternalMethod && !record.strings.empty() &&
            record.strings[0] == "Invoke") {
            check(!found, "Measured source unexpectedly has multiple Invoke records");
            found = index;
        }
    }
    check(found.has_value(), "Measured Invoke record missing");
    return *found;
}

void declare_local(YEngineObjectMethod &method, std::int32_t number, std::optional<std::string> name,
                   std::optional<std::string> type) {
    auto &local = method.locals.at(number);
    if (name)
        local.name = *name;
    if (type)
        local.type = *type;
    bool changed = false;
    for (auto &record : method.records)
        if (record.kind == YEngineObjectRecordKind::DeclareLocal &&
            record.integers == std::vector<std::int32_t>{number}) {
            check(!changed, "Duplicate source local declaration");
            record.strings = {local.name, local.type};
            changed = true;
        }
    check(changed, "Measured local declaration record missing");
}

std::size_t last_field(const YEngineObjectMethod &method, std::size_t before, std::string_view field) {
    while (before) {
        --before;
        const auto &record = method.records[before];
        if (record.kind == YEngineObjectRecordKind::EmitField && record.strings.size() == 2 &&
            record.strings[1] == field)
            return before;
    }
    throw std::runtime_error("Measured producer field missing: " + std::string(field));
}

void admission_controls(const std::filesystem::path &folder, unsigned &healthy, unsigned &rejected) {
    const auto source = read(folder / "source.lsl"), wire = read(folder / "snapshot.bin"),
               object_wire = read(folder / "original.yobj");
    const auto snapshot = decode_yengine_snapshot(bytes(wire));
    const auto object = decode_yengine_object_code(bytes(object_wire));
    const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
    check(snapshot && object, "Measured admission inputs no longer decode");
    const auto compiled = compile_lsl(source);
    check(bool(compiled), "Healthy producer source no longer compiles");
    unsigned callbacks = 0;
    std::int64_t clock = 638000000000000000LL;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](std::int32_t) { ++callbacks; };
    LslInstance instance(compiled.program, LslContext{}, host);
    check(instance.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *object),
          "Healthy producer admission must pass before mutation controls");
    const auto state = instance.checkpoint();
    check(state.has_value() && callbacks == 0, "Healthy admission executed source APIs");
    const auto names = declarations(source);
    compare(*state, names, metadata.get("after_load"), "healthy admission source globals");
    heap(instance, *state, metadata.get("after_load"), "healthy admission source heap");
    const auto fingerprint = encode_lsl_checkpoint(*state);
    ++healthy;
    const auto reject = [&](std::string_view label, const std::function<void(YEngineObjectCode &)> &mutate) {
        auto malformed = *object;
        mutate(malformed);
        check(!instance.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, malformed),
              "Mutated source producer admitted: " + std::string(label));
        const auto after = instance.checkpoint();
        check(after && encode_lsl_checkpoint(*after) == fingerprint && callbacks == 0,
              "Rejected producer mutated live state or executed APIs: " + std::string(label));
        ++rejected;
    };
    const auto name = folder.filename().string();
    if (name == "computed_receiver") {
        const auto helper_index = [](const YEngineObjectMethod &method) {
            std::optional<std::size_t> found;
            for (std::size_t index = 0; index < method.records.size(); ++index)
                if (method.records[index].kind == YEngineObjectRecordKind::EmitInternalMethod &&
                    method.records[index].strings == std::vector<std::string>{"Receiver()"}) {
                    check(!found, "Ambiguous measured Receiver helper");
                    found = index;
                }
            check(found.has_value(), "Measured Receiver helper missing");
            return *found;
        };
        reject("computed helper identity", [&](auto &code) {
            auto &m = code.methods.at("default state_entry");
            m.records[helper_index(m)].strings[0] = "MissingReceiver()";
        });
        reject("computed retained role", [&](auto &code) {
            auto &m = code.methods.at("default state_entry");
            const auto store = next_opcode(m, helper_index(m) + 1);
            declare_local(m, local_number(m.records[store]), "held_receiver", {});
        });
        reject("computed retained type", [&](auto &code) {
            auto &m = code.methods.at("default state_entry");
            const auto store = next_opcode(m, helper_index(m) + 1);
            declare_local(m, local_number(m.records[store]), {}, "object");
        });
        reject("computed repeated retained definition", [&](auto &code) {
            auto &m = code.methods.at("default state_entry");
            const auto store_index = next_opcode(m, helper_index(m) + 1);
            auto load = m.records[store_index], store = m.records[store_index];
            check(opcode(store) == 0xfe0e, "Measured computed definition is not stloc");
            load.opcode = static_cast<std::int16_t>(0xfe0c);
            const auto insertion = store_index + 1;
            m.records.insert(m.records.begin() + static_cast<std::ptrdiff_t>(insertion), {load, store});
            for (auto &[label, index] : m.label_records)
                if (index >= insertion)
                    index += 2;
        });
        reject("computed Instance producer role", [&](auto &code) {
            auto &m = code.methods.at("default state_entry");
            const auto call = helper_index(m);
            const auto store = next_opcode(m, call + 1);
            m.records[previous_opcode(m, call)].integers = {local_number(m.records[store])};
        });
    } else if (name == "field_receiver") {
        reject("field physical lane", [&](auto &code) {
            auto &m = code.methods.at("default state_entry");
            m.records[last_field(m, invoke_record(m), "iarSDTIntfObjs")].strings[1] = "iarObjects";
        });
        reject("field physical index", [&](auto &code) {
            auto &m = code.methods.at("default state_entry");
            const auto index = next_opcode(m, last_field(m, invoke_record(m), "iarSDTIntfObjs") + 1);
            check(m.records[index].kind == YEngineObjectRecordKind::EmitInteger,
                  "Measured field index not explicit Int32");
            m.records[index].integers = {1};
        });
        reject("field class global mapping", [&](auto &code) {
            bool changed = false;
            for (auto &global : code.globals)
                if (global.name == "holder") {
                    check(global.type == "iarSDTClObjs" && global.index == 1, "Measured holder global mapping changed");
                    global.index = 0;
                    changed = true;
                }
            check(changed, "Measured holder global absent");
        });
    } else if (name == "variable_argument") {
        reject("integer retained type", [&](auto &code) {
            auto &m = code.methods.at("default state_entry");
            const auto load = previous_opcode(m, invoke_record(m));
            declare_local(m, local_number(m.records[load]), {}, "double");
        });
        reject("integer source global index", [&](auto &code) {
            auto &m = code.methods.at("default state_entry");
            const auto field = last_field(m, invoke_record(m), "iarIntegers");
            const auto index = next_opcode(m, field + 1);
            check(m.records[index].kind == YEngineObjectRecordKind::EmitInteger &&
                      m.records[index].integers == std::vector<std::int32_t>{3},
                  "Measured step producer index changed");
            m.records[index].integers = {2};
        });
        reject("integer source global mapping", [&](auto &code) {
            bool changed = false;
            for (auto &global : code.globals)
                if (global.name == "step") {
                    check(global.type == "iarIntegers" && global.index == 3, "Measured step global mapping changed");
                    global.index = 2;
                    changed = true;
                }
            check(changed, "Measured step global absent");
        });
    } else
        check(name == "local_receiver", "Unknown admission source case");
}

} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected frozen phase68 ORIGINAL producer proof root");
        const std::filesystem::path root = argv[1];
        const auto manifest_text = read(root / "manifest.json");
        check(framework::sha256_hex(manifest_text) ==
                  "7a9cb3e298a4b574f91b33a8aeb9ef6d56cad4e6acf5ed3d696e2a9c72ba2151",
              "Phase68 producer manifest changed");
        const auto manifest = network::parse_osd_json(manifest_text);
        for (const auto &[name, hash] : manifest.get("files").map)
            check(framework::sha256_hex(read(root / name)) == hash.text, "Frozen producer artifact changed: " + name);
        const auto proof_text = read(root / "verification.json");
        check(framework::sha256_hex(proof_text) == "3c9824d790e9afb6f97a76040eb875bc802464433b38a2f396248488e391591f",
              "Phase68 producer proof changed");
        const auto proof = network::parse_osd_json(proof_text);
        check(proof.get("passed").boolean && !proof.get("nativeParityVerified").boolean &&
                  !proof.get("fullParityVerified").boolean && proof.get("sourceCases").integer == 4 &&
                  proof.get("sourceCaptures").integer == 8 && proof.get("freshProcessImports").integer == 8 &&
                  proof.get("cases").array.size() == 16,
              "Phase68 source/fresh inventory changed");
        unsigned captures = 0, fresh = 0, paths = 0, admission_healthy = 0, admission_rejected = 0;
        std::vector<std::string> failures;
        std::map<std::pair<std::string, std::string>, const network::Value *> imports;
        for (const auto &row : proof.get("cases").array)
            if (row.get("freshProcess").boolean) {
                const auto platform = row.get("platform").text;
                check(platform == "windows-fresh" || platform == "linux-fresh",
                      "Unexpected original fresh process label");
                check(imports.emplace(std::pair{platform.substr(0, platform.size() - 6), row.get("name").text}, &row)
                          .second,
                      "Duplicate fresh import proof row");
            }
        for (const auto &row : proof.get("cases").array) {
            if (row.get("freshProcess").boolean)
                continue;
            const auto platform = row.get("platform").text, name = row.get("name").text;
            check(platform == "windows" || platform == "linux", "Unexpected original capture platform");
            check(name == "local_receiver" || name == "computed_receiver" || name == "field_receiver" ||
                      name == "variable_argument",
                  "Unexpected producer source case");
            ++captures;
            try {
                const auto metadata = network::parse_osd_json(read(root / platform / name / "metadata.json"));
                const auto &initial = metadata.get("initial").get("globals"),
                           &final = metadata.get("final").get("globals");
                check(network::osd_integer(initial.get("bodyCalls").get("value")) == 1 &&
                          network::osd_integer(final.get("bodyCalls").get("value")) == 1,
                      "Original method body replay oracle changed");
                check(network::osd_integer(initial.get("receivers").get("value")) ==
                              (name == "computed_receiver" ? 1 : 0) &&
                          network::osd_integer(final.get("receivers").get("value")) ==
                              (name == "computed_receiver" ? 1 : 0) &&
                          network::osd_integer(final.get("trace").get("value")) ==
                              (name == "computed_receiver" ? 8 : 0),
                      "Original computed receiver replay oracle changed");
                check(network::osd_integer(final.get("result").get("value")) == (name == "variable_argument" ? 9 : 7) &&
                          network::osd_integer(final.get("after").get("value")) == 1,
                      "Original producer terminal oracle changed");
                const auto found = imports.find({platform, name});
                check(found != imports.end(), "Original fresh import row missing");
                const auto imported_text = read(root / (platform + "-fresh") / name / "metadata.json");
                check(framework::sha256_hex(imported_text) == found->second->get("metadataSha256").text,
                      "Original fresh import metadata changed");
                const auto imported = network::parse_osd_json(imported_text);
                check(imported.get("accepted").boolean && imported.get("imported_capture").boolean &&
                          !imported.get("suspended").boolean &&
                          imported.get("initial_exception").kind != network::Value::Kind::Map,
                      "Actual original fresh producer import failed");
                for (const auto field : {"globals", "heap_used", "heap_left", "arrays_heap_used", "locals_heap_used",
                                         "object_reference_pairs", "frames"})
                    check(network::osd_json(imported.get("initial").get(field)) ==
                              network::osd_json(metadata.get("final").get(field)),
                          "Original fresh producer graph/heap differs");
                ++fresh;
                paths += source_case(root / platform / name, row, failures);
                admission_controls(root / platform / name, admission_healthy, admission_rejected);
            } catch (const std::exception &error) {
                failures.push_back(platform + "/" + name + ": " + error.what());
            }
        }
        collect_lsl_fixed_arrays();
        collect_yengine_managed_cycles();
        std::cout << "Verified " << paths
                  << "/32 phase68 producer live/internal/persistent/original VM paths, captures " << captures
                  << "/8 and original fresh imports " << fresh << "/8\n";
        for (const auto &failure : failures)
            std::cerr << "FAIL " << failure << '\n';
        std::cout << "Producer admission controls " << admission_healthy << "/8 healthy and " << admission_rejected
                  << "/22 raw YOBJ source rejections\n";
        return paths == 32 && captures == 8 && fresh == 8 && admission_healthy == 8 && admission_rejected == 22 &&
                       failures.empty()
                   ? 0
                   : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
