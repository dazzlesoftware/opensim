// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_associative_array.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include <iostream>
using namespace utf16_test;

namespace {
using Array = std::shared_ptr<const LslAssociativeArray>;
using List = std::shared_ptr<const LslList>;

LslHost host(std::int64_t &clock, std::int32_t limit) {
    LslHost result;
    result.heap_limit_bytes = limit;
    result.clock_ticks = result.monotonic_ticks = [&clock] { return clock; };
    return result;
}

std::shared_ptr<const LslProgram> compile(const std::string &source) {
    const auto result = compile_lsl(source);
    std::string errors;
    for (const auto &d : result.diagnostics)
        errors += d.message + " ";
    check(bool(result), "Staleness source rejected: " + errors);
    return result.program;
}

LslCheckpoint decoded_capture(const std::shared_ptr<const LslProgram> &program, std::int64_t &clock) {
    LslInstance sender(program, {}, host(clock, 100000000));
    check(sender.run(10000).status == LslRunStatus::Sleeping, "Staleness sender did not suspend");
    const auto cp = sender.persistent_checkpoint();
    check(cp.has_value(), "Persistent source state unavailable");
    auto decoded = decode_lsl_checkpoint(encode_persistent_lsl_checkpoint(*cp));
    check(decoded && decoded->associative_receive_trace &&
              lsl_associative_receive_signature_current(*decoded->associative_receive_trace),
          "Fresh decoded provenance is invalid");
    return *decoded;
}

LslCheckpoint restored(const std::shared_ptr<const LslProgram> &program, const LslCheckpoint &input,
                       std::int64_t &clock, int limit, bool accepted) {
    LslInstance receiver(program, {}, host(clock, limit));
    const auto before = receiver.checkpoint();
    check(before.has_value(), "Receiving baseline unavailable");
    check(receiver.restore_checkpoint(input) == accepted, "Mutated checkpoint receiving admission differs");
    const auto cp = receiver.checkpoint();
    check(cp.has_value(), "Receiving state unavailable");
    if (!accepted)
        check(encode_lsl_checkpoint(*cp) == encode_lsl_checkpoint(*before),
              "Rejected mutation changed receiving state");
    return *cp;
}

void setter_grow_and_shrink() {
    const auto small = compile("YOption allowall;array a;integer phase;integer after;default{state_entry(){"
                               "a[\"k\"]=7;phase=1;llSleep(0.1);after=1;}}");
    std::int64_t clock = 100000000;
    auto grown = decoded_capture(small, clock);
    const auto a = std::get<Array>(grown.globals[0]);
    lsl_associative_set(a, std::string("k"), std::string("long"));
    check(a->own_heap == 74 && !lsl_associative_receive_signature_current(*grown.associative_receive_trace),
          "Setter growth reused stale provenance");
    restored(small, grown, clock, 70, false);
    const auto accepted_growth = restored(small, grown, clock, 74, true);
    check(std::get<Array>(accepted_growth.globals[0])->own_heap == 74, "Growth receive ledger differs");
    const auto large = compile("YOption allowall;array a;integer phase;integer after;default{state_entry(){"
                               "a[\"k\"]=\"long\";phase=1;llSleep(0.1);after=1;}}");
    auto shrunk = decoded_capture(large, clock);
    const auto b = std::get<Array>(shrunk.globals[0]);
    lsl_associative_set(b, std::string("k"), std::int32_t{7});
    check(b->own_heap == 70 && !lsl_associative_receive_signature_current(*shrunk.associative_receive_trace),
          "Setter shrink reused stale provenance");
    const auto accepted_shrink = restored(large, shrunk, clock, 70, true);
    check(std::get<Array>(accepted_shrink.globals[0])->own_heap == 70, "Shrink receive kept old ledger");
}

void mutable_list_value() {
    const auto program = compile("YOption allowall;array a;integer phase;integer after;default{state_entry(){"
                                 "a[\"k\"]=[1];phase=1;llSleep(0.1);after=1;}}");
    std::int64_t clock = 100000000;
    auto input = decoded_capture(program, clock);
    const auto a = std::get<Array>(input.globals[0]);
    const auto items = std::get<List>(lsl_associative_get(a, std::string("k")));
    check(a->own_heap == 78, "One-item List own size differs");
    items->items.push_back(LslBoxedInteger{2});
    check(a->own_heap == 78 && !lsl_associative_receive_signature_current(*input.associative_receive_trace),
          "In-place List mutation was invisible");
    restored(program, input, clock, 78, false);
    const auto output = restored(program, input, clock, 90, true);
    check(std::get<Array>(output.globals[0])->own_heap == 90, "Fresh receive copied stale List own ledger");
    check(a->own_heap == 78 && items->items.size() == 2, "Receive mutated caller dictionary");
}

void discarded_singleton_key_alias() {
    const auto program = compile("YOption allowall;array a;list keys;integer phase;integer after;default{"
                                 "state_entry(){keys=[1,2];a[keys]=7;phase=1;llSleep(0.1);after=1;}}");
    std::int64_t clock = 100000000;
    LslInstance sender(program, {}, host(clock, 100000000));
    check(sender.run(10000).status == LslRunStatus::Sleeping, "Key sender did not suspend");
    auto source = sender.persistent_checkpoint();
    check(source.has_value(), "Key source state unavailable");
    // Original List keys retain their original mutable List, independently of
    // cleaned comparison components. External serialization sends that original.
    std::get<List>(source->globals[1])->items.resize(1);
    auto input = decode_lsl_checkpoint(encode_persistent_lsl_checkpoint(*source));
    check(input && input->associative_receive_trace, "Singleton key capture rejected");
    const auto a = std::get<Array>(input->globals[0]);
    const auto keys = std::get<List>(input->globals[1]);
    check(a->own_heap == 72 && a->entries[0].key->type_name == "Int32", "Singleton key did not collapse");
    keys->items.push_back(LslBoxedInteger{2});
    check(!lsl_associative_receive_signature_current(*input->associative_receive_trace),
          "Discarded wire-key List alias mutation was invisible");
    const auto output = restored(program, *input, clock, 72, true);
    const auto received = std::get<Array>(output.globals[0]);
    check(received->own_heap == 72 && received->entries[0].key->type_name == "Int32" &&
              std::get<std::int32_t>(unbox_lsl_value(lsl_associative_get(received, std::int32_t{1}))) == 7,
          "Fresh receive reused the mutated discarded wire key");
    check(std::get<List>(output.globals[1])->items.size() == 2, "Current List global mutation was lost");
}

void mixed_valid_provenance_and_new_array() {
    const auto program = compile("YOption allowall;array a;array other;array alias;integer phase;integer after;"
                                 "default{state_entry(){a[\"keep\"]=7;alias=a;phase=1;llSleep(0.1);after=1;}}");
    std::int64_t clock = 100000000;
    auto input = decoded_capture(program, clock);
    check(input.globals.size() == 5, "Mixed checkpoint global inventory differs");
    const auto traced = std::get<Array>(input.globals[0]);
    const auto old_other = std::get<Array>(input.globals[1]);
    check(traced->own_heap == 76 && std::get<Array>(input.globals[2]) == traced, "Traced source alias differs");
    const auto replacement = std::get<Array>(make_lsl_associative_array());
    const List items = std::make_shared<LslList>();
    items->items.push_back(LslBoxedInteger{1});
    lsl_associative_set(replacement, std::string("k"), items);
    check(replacement->own_heap == 78, "Replacement source List ledger differs");
    items->items.push_back(LslBoxedInteger{2});
    input.globals[1] = replacement;
    // Keeping an old object is an ordinary shared checkpoint API use, not a
    // mutation of provenance: old definitions remain valid while a new root
    // must independently receive and rebuild its stale List usage.
    check(lsl_associative_receive_signature_current(*input.associative_receive_trace),
          "Untouched original provenance unexpectedly changed");
    restored(program, input, clock, 89, false);
    const auto output = restored(program, input, clock, 90, true);
    const auto result = std::get<Array>(output.globals[1]);
    check(result->own_heap == 90 && result != replacement, "Mixed receive discarded the fresh dictionary ledger");
    check(std::get<List>(lsl_associative_get(result, std::string("k")))->items.size() == 2,
          "Fresh dictionary List content was lost");
    check(std::get<Array>(output.globals[0]) == std::get<Array>(output.globals[2]) &&
              std::get<Array>(output.globals[0])->own_heap == 76,
          "Valid traced dictionary aliases or ledger changed");
    check(replacement->own_heap == 78 && old_other->entries.empty(), "Mixed receive mutated caller dictionaries");
}

void bits_and_benign_caches() {
    const auto a = std::get<Array>(make_lsl_associative_array());
    const auto nan = std::bit_cast<double>(std::uint64_t{0x7ff8000000000001});
    lsl_associative_set(a, std::int32_t{0}, nan);
    LslAssociativeReceiveTrace trace;
    trace.definitions.push_back({a, {{std::int32_t{0}, nan}}});
    capture_lsl_associative_receive_signature(trace);
    check(lsl_associative_receive_signature_current(trace), "Unchanged NaN rejected by equality comparison");
    a->entries[0].value = std::bit_cast<double>(std::uint64_t{0x7ff8000000000002});
    check(!lsl_associative_receive_signature_current(trace), "Different NaN payload was treated as equal");
    a->entries[0].value = nan;
    check(lsl_associative_receive_signature_current(trace), "Restored exact IEEE bits no longer match");
    const auto descriptor = std::make_shared<LslScriptClassDescriptor>();
    descriptor->source_hash = std::string(32, 'a');
    descriptor->canonical_name = "CacheProbe";
    descriptor->class_index = 0;
    const auto instance = std::get<std::shared_ptr<const LslScriptClass>>(make_lsl_script_class(descriptor));
    lsl_associative_set(a, std::int32_t{1}, instance);
    capture_lsl_associative_receive_signature(trace);
    (void)lsl_script_class_type_name(descriptor);
    instance->identity_hash = 123;
    check(lsl_associative_receive_signature_current(trace), "Read-only lazy caches invalidated provenance");
    instance->arrays_heap_usage = 4;
    check(!lsl_associative_receive_signature_current(trace), "Class ledger mutation was invisible");
}

void hierarchy_mutation() {
    const auto array = std::get<Array>(make_lsl_associative_array());
    auto descriptor = std::make_shared<LslScriptClassDescriptor>();
    descriptor->source_hash = std::string(32, 'b');
    descriptor->canonical_name = "Derived";
    descriptor->class_index = 1;
    descriptor->base_types.push_back({"Base", 0});
    descriptor->virtual_slots.push_back({"Derived", "Derived.Read()", "trusted_read", "integer()"});
    auto instance = std::get<std::shared_ptr<const LslScriptClass>>(make_lsl_script_class(descriptor));
    lsl_associative_set(array, std::int32_t{0}, instance);
    LslAssociativeReceiveTrace trace;
    trace.definitions.push_back({array, {{std::int32_t{0}, instance}}});
    const auto original = *descriptor;
    const auto mutation = [&](auto change) {
        *descriptor = original;
        capture_lsl_associative_receive_signature(trace);
        check(lsl_associative_receive_signature_current(trace), "Unchanged hierarchy lost provenance");
        change(*descriptor);
        check(!lsl_associative_receive_signature_current(trace), "Hierarchy mutation retained stale provenance");
        *descriptor = original;
        check(lsl_associative_receive_signature_current(trace), "Restored hierarchy did not match provenance");
    };
    mutation([](auto &d) { d.base_types[0].canonical_name = "Other"; });
    mutation([](auto &d) { d.base_types[0].class_index = 2; });
    mutation([](auto &d) { d.base_types.clear(); });
    mutation([](auto &d) { d.virtual_slots[0].declaring_type = "Base"; });
    mutation([](auto &d) { d.virtual_slots[0].source_method = "Derived.Other()"; });
    mutation([](auto &d) { d.virtual_slots[0].native_function = "changed_read"; });
    mutation([](auto &d) { d.virtual_slots[0].delegate_signature = "float()"; });
    mutation([](auto &d) { d.virtual_slots.clear(); });
}
} // namespace

int main() {
    try {
        setter_grow_and_shrink();
        mutable_list_value();
        discarded_singleton_key_alias();
        mixed_valid_provenance_and_new_array();
        bits_and_benign_caches();
        hierarchy_mutation();
        collect_lsl_fixed_arrays();
        std::cout << "Public checkpoint mutation and receive provenance controls passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
