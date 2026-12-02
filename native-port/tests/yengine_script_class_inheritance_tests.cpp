// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_script_class.hpp"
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
        R"(\b(?:integer|float|char|object|string|key|list|vector|rotation|array|Base|Derived)(?:\s*\[\s*(?:,\s*)*\])*\s+([A-Za-z_][A-Za-z_0-9]*)\s*(?:=|;))");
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
        const bool same =
            (lp && rp && lp == rp) || ((std::holds_alternative<LslNullObject>(left) || is_null_lsl_string(left)) &&
                                       (std::holds_alternative<LslNullObject>(right) || is_null_lsl_string(right)));
        check(same == pair.get("same_reference").boolean,
              where + ": original reference identity differs: " + pair.get("left").text + "/" + pair.get("right").text);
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
                  where + ": original ordinary class fault differs: " + result.error);
            check(sleeps == 1, where + ": ordinary class arguments replayed Sleep before fault");
            // These original faults occur before destination/global mutation.
            // Compare the last successful checkpoint because faulted VMs cannot checkpoint.
            compare(*previous, names, stage, where + " before original ordinary-class fault");
            heap(instance, *previous, stage, where + " before original ordinary-class fault");
            return;
        }
        check(result.error.empty() && result.status != LslRunStatus::Sleeping,
              where + ": ordinary class resume faulted or replayed Sleep: " + result.error);
        const auto current = instance.checkpoint();
        check(current.has_value(), where + ": resumed checkpoint missing");
        if (result.status == LslRunStatus::Idle) {
            check(fault.kind != network::Value::Kind::Map, where + ": original ordinary class fault became success");
            compare(*current, names, stage, where + " final");
            heap(instance, *current, stage, where + " final");
            check(instance.run(1).status == LslRunStatus::Idle && sleeps == 1, where + ": entry replayed");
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
            resume(*path.instance, clock, names, row, path.migrated, sleeps, prefix + "/" + path.name);
            ++passed;
        } catch (const std::exception &error) {
            failures.push_back(prefix + "/" + path.name + ": " + error.what());
        }
    }
    return passed;
}

void reviewed_source_controls() {
    const auto execute = [](std::string_view source) {
        const auto compiled = compile_lsl(source);
        std::string diagnostics;
        for (const auto &entry : compiled.diagnostics)
            diagnostics += " " + entry.message;
        check(bool(compiled), "Reviewed inheritance source control rejected:" + diagnostics);
        LslInstance instance(compiled.program, LslContext{}, LslHost{});
        for (unsigned step = 0; step < 20000; ++step) {
            const auto result = instance.run(1);
            check(result.error.empty() && result.status != LslRunStatus::Sleeping,
                  "Reviewed inheritance source control failed: " + result.error);
            if (result.status == LslRunStatus::Idle) {
                auto saved = instance.checkpoint();
                check(saved.has_value(), "Reviewed inheritance source checkpoint missing");
                return *saved;
            }
        }
        throw std::runtime_error("Reviewed inheritance source control exceeded bound");
    };
    // Source-derived controls supplement, rather than replace, original captures.
    const auto family = execute(R"(YOption allowall;
class Forward:Base{public integer f;public constructor(){f=3;}}
class Base{public integer b;public constructor(){b=1;}}
class Sibling:Base{public integer s;public constructor(){s=2;}}
class Deep:Forward{public integer d;public constructor(){d=4;}}
Base root;Forward forward;Sibling sibling;Deep deep;
default{state_entry(){root=new Base();forward=new Forward();sibling=new Sibling();deep=new Deep();}})");
    const std::array<std::array<std::int32_t, 4>, 4> expected{{{1, 0, 0, 0}, {1, 0, 3, 0}, {1, 2, 0, 0}, {1, 0, 3, 4}}};
    check(family.globals.size() == expected.size(), "Family layout control global inventory differs");
    for (std::size_t i = 0; i < expected.size(); ++i) {
        const auto instance = std::get<Class>(family.globals[i]);
        check(instance && instance->descriptor->instance_sizes[3] == 4 && instance->instance_arrays[3].size() == 4,
              "Forward/sibling/deep classes lost the shared final physical width");
        for (std::size_t slot = 0; slot < 4; ++slot)
            check(std::get<std::int32_t>(instance->instance_arrays[3][slot]) == expected[i][slot],
                  "Forward/sibling/deep field allocation differs from original source-order passes");
    }
    const auto hidden = compile_lsl(R"(YOption allowall;
class Leaf{}class Base{public integer Read(integer x){return 1;}}
class Derived:Base{public integer Read(Leaf x){return 2;}}
integer result;default{state_entry(){Derived value=new Derived();result=value.Read(3);}})");
    check(!hidden && hidden.diagnostics.size() == 1 &&
              hidden.diagnostics[0].message == "illegal to cast from integer to Leaf",
          "Measured derived method name hiding rejection differs");
    const auto precedence = execute(R"(YOption allowall;
class Base{public integer Read(Derived x){return 3;}}
class Derived:Base{public integer Read(Base x){return 4;}}
class Picker{public integer Pick(Base x){return 1;}public integer Pick(Derived x){return 2;}}
integer result;default{state_entry(){Derived value=new Derived();Picker picker=new Picker();result=value.Read(value)*10+picker.Pick(value);}})");
    check(std::get<std::int32_t>(precedence.globals.at(0)) == 42,
          "Nearest declaring group or canonical subtype exact-overload preference differs");
    const auto virtuals = execute(R"(YOption allowall;
class Base{public virtual integer Read(Base x){return 1;}public virtual integer Read(Derived x){return 2;}}
class Derived:Base{public override integer Read(Base x){return 3;}public override integer Read(Derived x){return 4;}}
integer result;default{state_entry(){Base alias=new Derived();result=alias.Read(new Base())*10+alias.Read(new Derived());}})");
    check(std::get<std::int32_t>(virtuals.globals.at(0)) == 34,
          "Virtual override slots conflated distinct canonical class parameters");
}

} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected original inheritance fixture directory");
        const std::filesystem::path root = argv[1];
        const auto proof_text = read(root / "verification.json");
        check(framework::sha256_hex(proof_text) == "c868a1b6cce0b2995fd8e8ece7b4dc85e5725b994dfdf68edf58a7537ad03b0f",
              "Original inheritance proof changed");
        const auto proof = network::parse_osd_json(proof_text);
        check(proof.get("passed").boolean && !proof.get("nativeParityVerified").boolean &&
                  proof.get("sourceCases").integer == 6 && proof.get("cases").array.size() == 24 &&
                  framework::sha256_hex(read(root / "Reference.cs")) == proof.get("generatorSha256").text &&
                  framework::sha256_hex(read(root / "decode.py")) == proof.get("decoderSha256").text &&
                  framework::sha256_hex(read(root / "wire_support.py")) == proof.get("wireSupportSha256").text &&
                  framework::sha256_hex(read(root / "object_metadata.py")) ==
                      proof.get("objectMetadataReaderSha256").text &&
                  framework::sha256_hex(read(root / "verify.py")) == proof.get("verifierSha256").text,
              "Original inheritance provenance/scope changed");
        std::vector<std::string> failures;
        unsigned passed = 0, captures = 0, fresh_imports = 0, rejected = 0;
        std::set<std::pair<std::string, std::string>> seen;
        for (const auto &row : proof.get("cases").array) {
            const auto platform = row.get("platform").text, name = row.get("name").text;
            check(seen.emplace(platform, name).second, "Duplicate inheritance proof record");
            if (platform == "windows-fresh" || platform == "linux-fresh") {
                const auto folder = root / platform / name;
                const auto final_platform = platform.substr(0, platform.size() - 5) + "final";
                const auto final_folder = root / final_platform / name;
                const auto metadata = read(folder / "metadata.json");
                check(framework::sha256_hex(metadata) == row.get("metadataSha256").text &&
                          framework::sha256_hex(read(final_folder / "snapshot.bin")) ==
                              row.get("importedSnapshotSha256").text &&
                          read(folder / "source.lsl") == read(final_folder / "source.lsl") &&
                          read(folder / "original.yobj") == read(final_folder / "original.yobj"),
                      "Fresh original inheritance import artifacts changed");
                const auto fresh = network::parse_osd_json(metadata);
                const auto original = network::parse_osd_json(read(final_folder / "metadata.json"));
                check(fresh.get("accepted").boolean && fresh.get("imported_capture").boolean &&
                          !fresh.get("suspended").boolean && !fresh.get("migrated").boolean &&
                          fresh.get("initial_exception").kind != network::Value::Kind::Map &&
                          fresh.get("process_id").integer > 0 && original.get("process_id").integer > 0 &&
                          (platform == "linux-fresh" ||
                           fresh.get("process_id").integer != original.get("process_id").integer) &&
                          network::osd_json(fresh.get("class_metadata")) ==
                              network::osd_json(original.get("class_metadata")),
                      "Fresh original inheritance import did not establish independent successful execution");
                for (const auto field : {"globals", "heap_used", "heap_left", "arrays_heap_used", "locals_heap_used",
                                         "object_reference_pairs", "frames"})
                    check(network::osd_json(fresh.get("initial").get(field)) ==
                              network::osd_json(original.get("final").get(field)),
                          std::string("Fresh original inheritance final state differs: ") + field);
                ++fresh_imports;
                continue;
            }
            check(platform == "windows-final" || platform == "linux-final", "Unknown inheritance proof platform");
            ++captures;
            try {
                passed += source_case(root / row.get("platform").text / row.get("name").text, row, failures);
            } catch (const std::exception &error) {
                failures.push_back(row.get("platform").text + "/" + row.get("name").text + ": " + error.what());
            }
        }
        check(proof.get("compileFailures").array.size() == 4, "Original rejection inventory changed");
        for (const auto &row : proof.get("compileFailures").array) {
            const auto source = read(root / row.get("platform").text / row.get("name").text / "source.lsl");
            check(framework::sha256_hex(source) == row.get("sourceSha256").text &&
                      row.get("name").text == "base_virtual_call" && row.get("diagnostics").array.size() == 1 &&
                      row.get("diagnostics").array[0].text == "using 'base' outside method",
                  "Original base member rejection proof changed");
            const auto compiled = compile_lsl(source);
            check(!compiled && compiled.diagnostics.size() == 1 &&
                      compiled.diagnostics[0].message == "using 'base' outside method",
                  "Original base member source rejection differs");
            ++rejected;
        }
        reviewed_source_controls();
        collect_lsl_fixed_arrays();
        collect_yengine_managed_cycles();
        std::cout << "Verified " << passed << "/48 inheritance source/internal/persistent/original paths and "
                  << rejected << "/4 compiler rejection controls and 4 source-derived controls.\n";
        for (const auto &failure : failures)
            std::cerr << "FAIL " << failure << '\n';
        return passed == 48 && captures == 12 && fresh_imports == 12 && rejected == 4 && failures.empty() ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
