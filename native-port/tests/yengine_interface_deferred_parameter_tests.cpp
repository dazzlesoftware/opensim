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
        R"(\b(?:integer|float|char|object|string|key|list|vector|rotation|array|Base|Derived|Box|Reader|First|Second|Empty)(?:\s*\[\s*(?:,\s*)*\])*\s+([A-Za-z_][A-Za-z_0-9]*)\s*(?:=|;))");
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

    void delegate(const std::shared_ptr<const LslInterfaceDelegate> &actual, const network::Value &expected,
                  const std::string &where) {
        if (expected.get("type").text == "null") {
            check(!actual, where + ": null delegate differs");
            return;
        }
        check(bool(actual), where + ": delegate missing");
        reference(network::osd_integer(expected.get("reference_id")), actual.get(), where);
        if (expected.get("type").text == "delegate_reference")
            return;
        check(expected.get("type").text == "delegate" && actual->source_method == expected.get("method").text &&
                  actual->delegate_signature == expected.get("delegate_type").text &&
                  (actual->marker_interface_dummy ? actual->native_function.empty() : !actual->native_function.empty()),
              where + ": exact source-bound delegate differs");
        value(actual->target, expected.get("target"), where + ".target");
    }

    void value(const LslValue &actual, const network::Value &expected, const std::string &where) {
        const auto type = expected.get("type").text;
        const auto *box = std::get_if<std::shared_ptr<const LslObjectBox>>(&actual);
        const auto &raw = box && *box ? (*box)->value : actual;
        if (const auto *table = std::get_if<std::shared_ptr<const LslInterfaceTable>>(&raw); table && *table) {
            check(type == "clr_array" || type == "array_reference", where + ": original interface array kind differs");
            reference(network::osd_integer(expected.get("reference_id")), table->get(), where);
            if (type == "array_reference")
                return;
            check(expected.get("element_type").text == "System.Delegate",
                  where + ": original table element ABI differs");
            const auto &items = expected.get("items").array;
            check(items.size() == (*table)->methods.size(), where + ": interface slot count differs");
            for (std::size_t slot = 0; slot < items.size(); ++slot)
                delegate((*table)->methods[slot], items[slot], where + ".delegate" + std::to_string(slot));
            return;
        }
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
    const auto array = std::get<Array>(value);
    const auto index = std::stoul(name.substr(bracket + 1));
    return lsl_fixed_array_get(array, index);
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
        if (const auto *instance = std::get_if<Class>(&value); instance && *instance) {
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
    check(!ordinary_frame || !instances.empty(),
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

using Table = std::shared_ptr<const LslInterfaceTable>;

Table table_value(const LslValue &value) {
    const auto raw = unbox_lsl_value(value);
    if (const auto *table = std::get_if<Table>(&raw))
        return *table;
    return {};
}

const LslValue &global_value(const LslCheckpoint &state, const std::vector<std::string> &names,
                             const std::string &name) {
    const auto found = std::ranges::find(names, name);
    check(found != names.end(), "Missing source global " + name);
    return state.globals.at(static_cast<std::size_t>(found - names.begin()));
}

void caches(const LslCheckpoint &state, const std::vector<std::string> &names, const network::Value &expected,
            const std::string &where) {
    for (const auto &observation : expected.get("cached_interfaces").array) {
        const auto object = std::get<Class>(global_value(state, names, observation.get("global").text));
        check(object && object->arrays_heap_usage == network::osd_integer(observation.get("own_heap")),
              where + ": class own ledger differs");
        const auto &tables = observation.get("tables").array;
        check(object->interface_tables.size() == tables.size(), where + ": eager cache slot inventory differs");
        for (std::size_t slot = 0; slot < tables.size(); ++slot) {
            const auto &actual = object->interface_tables[slot];
            const auto &row = tables[slot];
            check(actual && actual->methods.size() == static_cast<std::size_t>(network::osd_integer(row.get("length"))),
                  where + ": cache table length differs");
            std::vector<std::string> aliases;
            for (std::size_t i = 0; i < names.size(); ++i)
                if (table_value(state.globals[i]) == actual)
                    aliases.push_back(names[i]);
            std::vector<std::string> expected_aliases;
            for (const auto &alias : row.get("aliases").array)
                expected_aliases.push_back(alias.text);
            std::ranges::sort(aliases);
            std::ranges::sort(expected_aliases);
            check(aliases == expected_aliases, where + ": imported table/cache identity differs");
            for (std::size_t method = 0; method < actual->methods.size(); ++method) {
                check(actual->methods[method] &&
                          actual->methods[method]->source_method == row.get("methods").array.at(method).text &&
                          actual->methods[method]->target == object,
                      where + ": cache delegate source/target differs");
            }
        }
    }
}

void stage(LslInstance &instance, const std::vector<std::string> &names, const network::Value &expected,
           const std::string &where) {
    const auto state = instance.checkpoint();
    check(state.has_value(), where + ": checkpoint missing");
    check(state->interface_restore_enabled, where + ": interface-only/null source checkpoint marker lost");
    compare(*state, names, expected, where);
    heap(instance, *state, expected, where);
    caches(*state, names, expected, where);
}

void parameter_alias(const LslCheckpoint &state, const std::vector<std::string> &names, bool local,
                     const std::string &where) {
    check(state.pending_interface_parameter_restore, where + ": real Sleep parameter conversion not pending");
    check(!state.locals.empty(), where + ": active Echo parameter missing");
    const auto &alias = global_value(state, names, "alias");
    if (std::holds_alternative<LslNullObject>(alias)) {
        check(std::holds_alternative<LslNullObject>(state.locals[0]), where + ": null captured parameter changed");
    } else {
        check(table_value(alias) && table_value(alias) == table_value(state.locals[0]),
              where + ": parameter recached before wake");
        if (local)
            check(state.locals.size() > 1 && table_value(state.locals[1]) == table_value(alias),
                  where + ": captured local alias lost");
    }
}

void wake(LslInstance &instance, std::int64_t &clock, const std::vector<std::string> &names,
          const network::Value &expected, unsigned &sleeps, unsigned additional, bool sleep, const std::string &where) {
    const auto before = instance.checkpoint();
    check(before.has_value(), where + ": prewake state missing");
    const auto count = sleeps;
    clock += before->sleep_remaining + 1;
    for (unsigned step = 0; step < 20000; ++step) {
        const auto result = instance.run(1);
        check(result.error.empty() && result.status != LslRunStatus::Faulted,
              where + ": unexpected resume fault " + result.error);
        if (result.status != LslRunStatus::Sleeping && result.status != LslRunStatus::Idle)
            continue;
        check((result.status == LslRunStatus::Sleeping) == sleep && sleeps == count + additional,
              where + ": Sleep replay/count/status differs");
        stage(instance, names, expected, where);
        if (!sleep)
            check(instance.run(1).status == LslRunStatus::Idle && sleeps == count + additional,
                  where + ": source entry replayed");
        return;
    }
    throw std::runtime_error(where + ": resume exceeded bound");
}

void verify_manifest(const std::filesystem::path &root, std::string_view manifest_hash, std::string_view proof_hash) {
    const auto manifest = read(root / "manifest.json");
    check(framework::sha256_hex(manifest) == manifest_hash, "Frozen parameter oracle manifest changed");
    const auto parsed_manifest = network::parse_osd_json(manifest);
    for (const auto &[name, hash] : parsed_manifest.get("files").map)
        check(framework::sha256_hex(read(root / name)) == hash.text, "Frozen parameter artifact changed: " + name);
    check(framework::sha256_hex(read(root / "verification.json")) == proof_hash, "Frozen parameter proof changed");
}

unsigned run_source(const std::filesystem::path &root, const std::filesystem::path &phase60,
                    const std::string &platform, const std::string &name, unsigned &marker_failures,
                    std::vector<std::string> &failures) {
    const auto folder = root / platform / name;
    const auto source = read(folder / "source.lsl");
    const auto meta = network::parse_osd_json(read(folder / "metadata.json"));
    const bool marker = name == "empty_class_parameter", twice = name == "old_imported_parameter_live_sleep",
               local = name == "parameter_and_local";
    const auto compiled = compile_lsl(source);
    std::string diagnostics;
    for (const auto &d : compiled.diagnostics)
        diagnostics += " " + d.message;
    check(bool(compiled), "Original parameter source rejected:" + diagnostics);
    const auto names = declarations(source);
    std::int64_t clock = 638000000000000000LL;
    unsigned sleeps = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](std::int32_t) { ++sleeps; };
    auto live = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
    bool captured = false;
    for (unsigned step = 0; step < 20000; ++step) {
        const auto result = live->run(1);
        check(result.error.empty(), "Source failed before expected parameter capture: " + result.error);
        if (result.status == LslRunStatus::Sleeping) {
            captured = true;
            break;
        }
        check(result.status != LslRunStatus::Idle, "Source completed before expected Sleep");
    }
    check(captured && sleeps == 1, "Initial source Sleep replay/count differs");
    stage(*live, names, meta.get("initial"), platform + "/" + name + " live capture");
    const auto saved = live->checkpoint();
    check(saved.has_value(), "Native capture missing");
    if (!twice)
        parameter_alias(*saved, names, local, "live capture");

    struct Path {
        std::string name;
        bool external;
        std::unique_ptr<LslInstance> instance;
    };

    std::vector<Path> paths;
    paths.push_back({"live", false, std::move(live)});
    auto add = [&](std::string label, bool external, auto &&make) {
        try {
            paths.push_back({std::move(label), external, make()});
        } catch (const std::exception &e) {
            failures.push_back(platform + "/" + name + "/" + label + ": " + e.what());
        }
    };
    add("internal", false, [&] { return restore_native(compiled.program, host, *saved, false); });
    if (marker) {
        check(!std::filesystem::exists(folder / "snapshot.bin"), "Marker original unexpectedly has full snapshot");
        for (const auto &path : paths) {
            bool rejected = false;
            try {
                const auto checkpoint = path.instance->persistent_checkpoint();
                check(checkpoint.has_value(), "Marker persistence checkpoint missing");
                (void)encode_persistent_lsl_checkpoint(*checkpoint);
            } catch (const std::exception &e) {
                check(std::string(e.what()) == native_fault(meta.get("production_write_exception")),
                      "Marker writer fault differs: " + std::string(e.what()));
                rejected = true;
            }
            check(rejected, "Original nonserializable marker alias persisted");
            ++marker_failures;
        }
    } else {
        add("persistent", true, [&] {
            const auto checkpoint = paths[0].instance->persistent_checkpoint();
            check(checkpoint.has_value(), "Persistent parameter state missing");
            return restore_native(compiled.program, host, *checkpoint, true);
        });
        add("original", true, [&] {
            const auto wire = read(folder / "snapshot.bin"), object_wire = read(folder / "original.yobj");
            const auto snapshot = decode_yengine_snapshot(bytes(wire));
            const auto object = decode_yengine_object_code(bytes(object_wire));
            check(snapshot && object, "Original parameter raw inputs rejected");
            auto instance = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
            check(instance->restore_yengine_snapshot(*snapshot, meta.get("source_hash").text, source, *object),
                  "Original parameter capture admission rejected");
            return instance;
        });
    }
    unsigned passed = 0;
    for (auto &path : paths) {
        const auto where = platform + "/" + name + "/" + path.name;
        try {
            stage(*path.instance, names, meta.get(path.external ? "after_load" : "initial"), where + " before wake");
            if (!twice)
                parameter_alias(*path.instance->checkpoint(), names, local, where + " before wake");
            if (twice) {
                wake(*path.instance, clock, names, meta.get(path.external ? "final" : "live_resume"), sleeps, 1, true,
                     where + " next real Echo Sleep");
                const auto next = path.instance->checkpoint();
                check(next.has_value(), "Next live Sleep capture missing");
                parameter_alias(*next, names, false, where + " next live Sleep");
                const auto again = decode_lsl_checkpoint(encode_lsl_checkpoint(*next));
                check(again && again->pending_interface_parameter_restore,
                      "Next live Sleep pending parameter flag lost in codec");
                const auto oracle =
                    path.external
                        ? network::parse_osd_json(read(root / (platform + "-fresh") / name / "metadata.json"))
                        : network::parse_osd_json(read(phase60 / platform / "parameter_return" / "metadata.json"));
                wake(*path.instance, clock, names, oracle.get("live_resume"), sleeps, 0, false,
                     where + " same-instance live Echo wake");
            } else
                wake(*path.instance, clock, names, meta.get(path.external ? "final" : "live_resume"), sleeps, 0, false,
                     where + " parameter wake");
            ++passed;
        } catch (const std::exception &e) {
            failures.push_back(where + ": " + e.what());
        }
    }
    return passed;
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 3, "Expected phase60 and phase61 frozen ORIGINAL oracle roots");
        const std::filesystem::path phase60 = argv[1], phase61 = argv[2];
        verify_manifest(phase60, "29958e1631564675cc1ed9f670bffce589cb04f34bb3214779d609e38c3608d5",
                        "d63a0bb9267c480a0fe4c311c044c818961e80b40b6634ccac89588c12bea63e");
        verify_manifest(phase61, "0651111d08c84ba7f496047d75855d5e9843e51c0bb20317590e7337b9533c34",
                        "3a196712a892e1423cc535846a52fb0473770f33c46a37e4a60f5ed286aa40c4");
        unsigned passed = 0, marker_failures = 0;
        std::vector<std::string> failures;
        for (const std::string platform : {"windows", "linux"}) {
            for (const std::string name : {"parameter_return", "parameter_and_local"})
                try {
                    passed += run_source(phase60, phase60, platform, name, marker_failures, failures);
                } catch (const std::exception &e) {
                    failures.push_back(platform + "/" + name + ": " + e.what());
                }
            for (const std::string name :
                 {"empty_class_parameter", "empty_null_parameter", "old_imported_parameter_live_sleep"})
                try {
                    passed += run_source(phase61, phase60, platform, name, marker_failures, failures);
                } catch (const std::exception &e) {
                    failures.push_back(platform + "/" + name + ": " + e.what());
                }
        }
        collect_lsl_fixed_arrays();
        collect_yengine_managed_cycles();
        std::cout << "Verified " << passed << "/36 deferred parameter VM terminals and " << marker_failures
                  << "/4 original marker persistence failures\n";
        for (const auto &failure : failures)
            std::cerr << "FAIL " << failure << '\n';
        return passed == 36 && marker_failures == 4 && failures.empty() ? 0 : 1;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
