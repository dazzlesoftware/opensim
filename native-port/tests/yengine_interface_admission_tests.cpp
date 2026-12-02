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
        R"(\b(?:integer|float|char|object|string|key|list|vector|rotation|array|Base|Derived|Box|Reader|First|Second)(?:\s*\[\s*(?:,\s*)*\])*\s+([A-Za-z_][A-Za-z_0-9]*)\s*(?:=|;))");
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
                  actual->delegate_signature == expected.get("delegate_type").text && !actual->native_function.empty(),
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

void one(const std::filesystem::path &root, const network::Value &row, bool fault_expected, unsigned &admitted,
         unsigned &terminals, unsigned &rejected, std::vector<std::string> &failures) {
    const auto platform = row.get("platform").text, name = row.get("name").text;
    const auto folder = root / platform / name;
    const auto where = platform + "/" + name;
    const auto source = read(folder / "source.lsl"), metadata_text = read(folder / "metadata.json"),
               wire = read(folder / "snapshot.bin"), object_wire = read(folder / "original.yobj");
    check(framework::sha256_hex(source) == row.get("sourceSha256").text &&
              framework::sha256_hex(metadata_text) == row.get("metadataSha256").text &&
              framework::sha256_hex(wire) == row.get("snapshotSha256").text &&
              framework::sha256_hex(object_wire) == row.get("objectSha256").text,
          "Frozen admission input changed");
    const auto metadata = network::parse_osd_json(metadata_text);
    const auto snapshot = decode_yengine_snapshot(bytes(wire));
    const auto object = decode_yengine_object_code(bytes(object_wire));
    check(snapshot && object, "Original raw admission inputs rejected");
    const auto compiled = compile_lsl(source);
    std::string diagnostics;
    for (const auto &d : compiled.diagnostics)
        diagnostics += " " + d.message;
    check(bool(compiled), "Original admission source rejected:" + diagnostics);
    const auto names = declarations(source);
    std::int64_t clock = 638000000000000000LL;
    unsigned sleeps = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](std::int32_t) { ++sleeps; };
    auto original = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
    check(original->restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *object),
          "Healthy original snapshot rejected before deferred producer/parameter resume");
    ++admitted;
    const auto loaded = original->checkpoint();
    check(loaded.has_value(), "Original loaded checkpoint missing");
    compare(*loaded, names, metadata.get("after_load"), where + " admitted globals");
    heap(*original, *loaded, metadata.get("after_load"), where + " admitted heap");
    // MigrateIn itself preserves aliases. Original portable snapshots do not
    // generally carry an llSleep scheduler deadline; only assert blocking when
    // the admitted native checkpoint actually has positive remaining sleep.
    const auto encoded = encode_lsl_checkpoint(*loaded);
    if (loaded->sleep_remaining > 0)
        check(original->run(1).status == LslRunStatus::Sleeping && sleeps == 0,
              "Loaded interface call resumed before its stored wake deadline");
    const auto still = original->checkpoint();
    check(still && encode_lsl_checkpoint(*still) == encoded && sleeps == 0,
          "Deferred parameter/source state changed during admission");
    std::vector<std::pair<std::string, std::unique_ptr<LslInstance>>> paths;
    paths.emplace_back("original", std::move(original));
    paths.emplace_back("internal loaded checkpoint", restore_native(compiled.program, host, *loaded, false));
    for (auto &[path, instance] : paths) {
        try {
            auto previous = instance->checkpoint();
            check(previous.has_value(), "Restored interface checkpoint missing");
            compare(*previous, names, metadata.get("after_load"), where + "/" + path + " before wake");
            clock += previous->sleep_remaining + 1;
            bool finished = false;
            for (unsigned step = 0; step < 20000; ++step) {
                const auto result = instance->run(1);
                if (result.status == LslRunStatus::Faulted) {
                    check(fault_expected && result.error == native_fault(metadata.get("resume_exception")),
                          "Original deferred mismatch fault differs: " + result.error);
                    check(sleeps == 0, "Replacement body or captured Sleep replayed");
                    compare(*previous, names, metadata.get("final"), where + "/" + path + " before fault");
                    heap(*instance, *previous, metadata.get("final"), where + "/" + path + " fault heap");
                    finished = true;
                    break;
                }
                check(result.error.empty() && result.status != LslRunStatus::Sleeping,
                      "Captured method replayed Sleep or faulted unexpectedly: " + result.error);
                const auto current = instance->checkpoint();
                check(current.has_value(), "Resumed checkpoint missing");
                if (result.status == LslRunStatus::Idle) {
                    check(!fault_expected, "Original mismatch became wrong-body success");
                    compare(*current, names, metadata.get("final"), where + "/" + path + " completed");
                    heap(*instance, *current, metadata.get("final"), where + "/" + path + " completed heap");
                    check(sleeps == 0 && instance->run(1).status == LslRunStatus::Idle,
                          "Source entry/captured Sleep replayed");
                    finished = true;
                    break;
                }
                previous = current;
            }
            check(finished, "Interface admission execution exceeded bound");
            ++terminals;
        } catch (const std::exception &error) {
            failures.push_back(where + "/" + path + ": " + error.what());
        }
    }
    // Raw YOBJ mapping and method target strings are not native helper authority.
    if (!object->types.empty()) {
        auto bad = *object;
        bool changed = false;
        for (auto &[type_name, type] : bad.types)
            if (!type.interfaces.empty() && !type.interfaces[0].methods.empty()) {
                type.interfaces[0].methods[0].method = "Injected.Read()";
                changed = true;
                break;
            }
        if (changed) {
            LslInstance untouched(compiled.program, LslContext{}, host);
            check(!untouched.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, bad),
                  "Mutated source interface mapping admitted");
            ++rejected;
        }
    }
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 3, "Expected phase54 and phase62 original evidence directories");
        unsigned admitted = 0, terminals = 0, rejected = 0;
        std::vector<std::string> failures;
        for (unsigned i = 0; i < 2; ++i) {
            const std::filesystem::path root = argv[i + 1];
            const auto proof_text = read(root / "verification.json");
            check(framework::sha256_hex(proof_text) ==
                      (i == 0 ? "2cd6b41a46a7c45240b84e9f67654758e7120980c865f1cef05ddd52b5f2d3bd"
                              : "fa8efc3d623891ae16794f4645377979cef725e696363d87309a1ad02908cd0a"),
                  "Original admission proof changed");
            const auto proof = network::parse_osd_json(proof_text);
            check(proof.get("cases").array.size() == (i == 0 ? 6 : 4), "Healthy capture admission inventory differs");
            for (const auto &row : proof.get("cases").array) {
                try {
                    one(root, row, i == 1, admitted, terminals, rejected, failures);
                } catch (const std::exception &error) {
                    failures.push_back(row.get("platform").text + "/" + row.get("name").text + ": " + error.what());
                }
            }
        }
        collect_lsl_fixed_arrays();
        collect_yengine_managed_cycles();
        std::cout << "Verified " << admitted << "/10 healthy original admissions, " << terminals
                  << "/20 original/internal resume terminals, " << rejected << "/8 source mapping guards\n";
        for (const auto &failure : failures)
            std::cerr << "FAIL " << failure << '\n';
        return admitted == 10 && terminals == 20 && rejected == 8 && failures.empty() ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
