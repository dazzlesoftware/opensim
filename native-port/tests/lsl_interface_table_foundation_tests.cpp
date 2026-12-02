// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "opensim/script/lsl_interface_table.hpp"
#include "opensim/script/lsl_associative_array.hpp"
#include <iostream>
#include <stdexcept>

using namespace opensim::script;

namespace {
using Class = std::shared_ptr<const LslScriptClass>;
using Table = std::shared_ptr<const LslInterfaceTable>;
using Delegate = std::shared_ptr<const LslInterfaceDelegate>;

void check(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}

std::shared_ptr<LslScriptClassDescriptor> descriptor() {
    auto interface_type = std::make_shared<LslScriptClassDescriptor>();
    interface_type->source_hash = "interface-proof-source";
    interface_type->canonical_name = "Reader";
    interface_type->class_index = 2;
    interface_type->is_interface = true;
    interface_type->interface_methods.push_back({"Reader.Read()", "integer()"});
    auto value = std::make_shared<LslScriptClassDescriptor>();
    value->source_hash = interface_type->source_hash;
    value->canonical_name = "Derived";
    value->class_index = 1;
    value->base_types.push_back({"Base", 0});
    value->instance_sizes[3] = 1;
    value->instance_sizes[5] = 1;
    value->virtual_slots.push_back({"Derived", "Derived.Read()", "native_Derived_Read", "integer()"});
    value->interface_implementations.push_back({interface_type, {{0, "Base.Read()", "integer()", "native_Base_Read"}}});
    value->interface_implementations.push_back(
        {interface_type, {{0, "Derived.Read()", "integer()", "native_Derived_Read"}}});
    return value;
}

void cache_and_codec() {
    auto type = descriptor();
    auto instance = std::get<Class>(make_lsl_script_class(type));
    auto first = lsl_script_class_cached_interface(instance, 0);
    auto last = lsl_script_class_cached_interface(instance, 1);
    check(first != last && first->methods[0] != last->methods[0] &&
              same_lsl_interface_delegate(*first->methods[0], *last->methods[0]),
          "Duplicate inherited/own tables or fresh delegate node identity lost");
    check(lsl_script_class_named_interface(instance, "Reader") == last &&
              lsl_interface_table_target(first) == instance && lsl_interface_table_target(last) == instance &&
              first->methods[0]->source_method == "Derived.Read()",
          "Last-name selection, shared target or virtual binding differs");
    check(instance->arrays_heap_usage == 4 && lsl_interface_table_object_size(first) == 8 &&
              lsl_script_class_object_size(first) == 8,
          "Interface tables charged class ledger or wrong Object.Size");
    const auto copied = std::get<Table>(clone_lsl_associative_graph(first));
    const auto copied_class = lsl_interface_table_target(copied);
    check(copied != first && copied_class != instance && copied == copied_class->interface_tables[0] &&
              copied_class->interface_tables[0] != copied_class->interface_tables[1] &&
              copied_class->interface_tables[0]->methods[0] != copied_class->interface_tables[1]->methods[0] &&
              valid_lsl_script_class_interface_cache(*copied_class),
          "Internal graph clone lost cache/table/delegate identities or retained original target");
    auto inert = make_lsl_interface_table({}, {nullptr, first->methods[0], nullptr});
    check(lsl_interface_table_object_size(inert) == 8 && valid_lsl_interface_table_storage(*inert),
          "Null inert delegate slots gained payload charge or nominal shape requirement");
    bool list_fault = false;
    try {
        lsl_interface_table_list_size(first);
    } catch (const std::runtime_error &error) {
        list_fault = std::string(error.what()) == "Exception: Unknown type in List.Size: System.Delegate[]";
    }
    check(list_fault, "Original SDK List.Size table fault changed");
    auto field_type = descriptor();
    field_type->instance_sizes[10] = 1;
    const auto field_class = std::get<Class>(make_lsl_script_class(field_type));
    check(field_class->arrays_heap_usage == 12 &&
              std::holds_alternative<LslNullObject>(field_class->instance_arrays[10][0]),
          "Null typed interface field did not retain its fixed8 charge");
    field_class->instance_arrays[10][0] = field_class->interface_tables[0];
    check(field_class->arrays_heap_usage == 12 && valid_lsl_script_class_storage(*field_class),
          "Interface field charged delegate payload rather than fixed storage");
    LslCheckpoint saved;
    saved.state = "default";
    saved.globals = {first, instance, last, first, inert}; // Exercise table->class->cache->same-table cycle.
    first->identity_hash = 123;
    const auto internal_wire = encode_lsl_checkpoint(saved);
    check(internal_wire.at(3) == 27 && LslValue{first}.index() == 27 && LslValue{instance}.index() == 25,
          "Selective schema or append-only native value index changed");
    const auto internal = decode_lsl_checkpoint(internal_wire);
    check(internal && encode_lsl_checkpoint(*internal) == internal_wire, "Internal interface graph codec rejected");
    const auto ic = std::get<Class>(internal->globals[1]);
    const auto ia = std::get<Table>(internal->globals[0]), ib = std::get<Table>(internal->globals[2]);
    check(ia != first && ia == ic->interface_tables[0] && ib == ic->interface_tables[1] && ia != ib &&
              ia == std::get<Table>(internal->globals[3]) && ia->methods[0] != ib->methods[0] &&
              ia->methods[0]->target == ic && ia->identity_hash == 123,
          "Internal cache/table/delegate aliases or hashes changed");
    const auto persistent_wire = encode_persistent_lsl_checkpoint(saved);
    const auto persistent = decode_lsl_checkpoint(persistent_wire);
    check(bool(persistent), "Persistent interface graph codec rejected");
    const auto pc = std::get<Class>(persistent->globals[1]);
    const auto pa = std::get<Table>(persistent->globals[0]), pb = std::get<Table>(persistent->globals[2]);
    check(pa != pb && pa->methods[0] == pb->methods[0] && pa == std::get<Table>(persistent->globals[3]) &&
              pa != pc->interface_tables[0] && pb != pc->interface_tables[1] &&
              pc->interface_tables[0] != pc->interface_tables[1] &&
              pc->interface_tables[0]->methods[0] != pc->interface_tables[1]->methods[0] &&
              pa->methods[0] != pc->interface_tables[0]->methods[0] && pa->methods[0]->target == pc &&
              !pa->identity_hash && pa->methods[0]->native_function.empty(),
          "Persistent table identity, equal-delegate dedup or regenerated cache boundary changed");
    auto again = decode_lsl_checkpoint(encode_lsl_checkpoint(*persistent));
    check(again && std::get<Table>(again->globals[0]) != std::get<Class>(again->globals[1])->interface_tables[0],
          "Internal recheckpoint canonicalized received alias into regenerated cache");
    for (std::size_t end = 0; end < internal_wire.size(); ++end)
        check(!decode_lsl_checkpoint(std::span(internal_wire).first(end)), "Truncated interface graph accepted");
    LslCheckpoint legacy;
    legacy.state = "default";
    legacy.globals = {std::int32_t{1}};
    check(encode_lsl_checkpoint(legacy).at(3) < 27, "Legacy scalar checkpoint schema changed");
    LslCheckpoint empty_table;
    empty_table.state = "default";
    empty_table.globals = {make_lsl_interface_table({}, {})};
    const auto empty_internal = decode_lsl_checkpoint(encode_lsl_checkpoint(empty_table));
    const auto empty_external = decode_lsl_checkpoint(encode_persistent_lsl_checkpoint(empty_table));
    check(empty_internal && empty_external && std::holds_alternative<Table>(empty_internal->globals[0]) &&
              std::holds_alternative<LslNullObject>(empty_external->globals[0]),
          "Original zero-length array receive normalization changed");
    legacy.interface_restore_enabled = true;
    legacy.active_event = LslEvent{"state_entry", {}, {}};
    const auto all_null_internal = decode_lsl_checkpoint(encode_lsl_checkpoint(legacy));
    const auto all_null_persistent = decode_lsl_checkpoint(encode_persistent_lsl_checkpoint(legacy));
    check(all_null_internal && all_null_persistent && all_null_internal->interface_restore_enabled &&
              !all_null_internal->pending_interface_parameter_restore &&
              all_null_persistent->pending_interface_parameter_restore,
          "All-null source interface program/deferred parameter restore flags lost");
    auto plain_type = std::make_shared<LslScriptClassDescriptor>();
    plain_type->source_hash = "plain-source";
    plain_type->canonical_name = "Plain";
    plain_type->class_index = 3;
    plain_type->instance_sizes[3] = 1;
    LslCheckpoint mixed;
    mixed.state = "default";
    mixed.globals = {make_lsl_script_class(plain_type), make_lsl_associative_array(), LslNullObject{}};
    check(encode_lsl_checkpoint(mixed).at(3) <= 26, "Legacy mixed packet gained interface envelope");
    mixed.interface_restore_enabled = true; // An unused/all-null interface source declaration.
    const auto mixed_wire = encode_lsl_checkpoint(mixed);
    const auto mixed_restored = decode_lsl_checkpoint(mixed_wire);
    check(mixed_wire.at(3) == 27 && mixed_restored &&
              std::get<Class>(mixed_restored->globals[0])->instance_arrays[3].size() == 1 &&
              std::get<std::shared_ptr<const LslAssociativeArray>>(mixed_restored->globals[1])->entries.empty() &&
              std::get<std::shared_ptr<const LslAssociativeArray>>(mixed_restored->globals[1])->tree_root ==
                  LslAssociativeTreeNode::none &&
              std::holds_alternative<LslNullObject>(mixed_restored->globals[2]),
          "Schema27 all-null selector omitted older plain-class/empty-associative envelopes");
    auto holder_type = std::make_shared<LslScriptClassDescriptor>(*plain_type);
    holder_type->canonical_name = "Holder";
    holder_type->class_index = 4;
    holder_type->instance_sizes[10] = 1;
    LslCheckpoint holder;
    holder.state = "default";
    holder.globals = {make_lsl_script_class(holder_type), make_lsl_associative_array()};
    const auto holder_wire = encode_lsl_checkpoint(holder);
    const auto holder_restored = decode_lsl_checkpoint(holder_wire);
    check(holder_wire.at(3) == 27 && holder_restored &&
              std::get<Class>(holder_restored->globals[0])->instance_arrays[10].size() == 1 &&
              std::holds_alternative<LslNullObject>(
                  std::get<Class>(holder_restored->globals[0])->instance_arrays[10][0]) &&
              std::get<std::shared_ptr<const LslAssociativeArray>>(holder_restored->globals[1])->entries.empty(),
          "Unimplemented class's null interface field did not select or preserve schema27");
}

void collection() {
    std::weak_ptr<const LslScriptClass> weak_class;
    std::weak_ptr<const LslInterfaceTable> weak_table;
    std::weak_ptr<const LslInterfaceDelegate> weak_delegate;
    {
        auto value = std::get<Class>(make_lsl_script_class(descriptor()));
        weak_class = value;
        weak_table = value->interface_tables[0];
        weak_delegate = value->interface_tables[0]->methods[0];
        collect_lsl_fixed_arrays();
        check(!weak_class.expired() && value->interface_tables.size() == 2,
              "Rooted class lost eager caches without interface globals");
    }
    collect_lsl_fixed_arrays();
    check(weak_class.expired() && weak_table.expired() && weak_delegate.expired(),
          "Unrooted eager class/table/delegate cycle leaked");
    {
        auto value = std::get<Class>(make_lsl_script_class(descriptor()));
        auto list = std::make_shared<LslList>();
        auto array = std::get<std::shared_ptr<const LslFixedArray>>(make_lsl_fixed_array(LslFixedArrayKind::Object, 1));
        auto dictionary = std::get<std::shared_ptr<const LslAssociativeArray>>(make_lsl_associative_array());
        auto box = std::make_shared<LslObjectBox>(LslObjectBox{value, {}});
        list->items = {value->interface_tables[0], array, dictionary};
        value->instance_arrays[5][0] = std::shared_ptr<const LslList>(list);
        lsl_fixed_array_set(array, 0, std::shared_ptr<const LslObjectBox>(box));
        lsl_associative_set(dictionary, std::int32_t{1}, value);
        register_lsl_associative_graph(value);
        weak_class = value;
        weak_table = value->interface_tables[0];
        weak_delegate = value->interface_tables[0]->methods[0];
    }
    collect_lsl_fixed_arrays();
    check(weak_class.expired() && weak_table.expired() && weak_delegate.expired(), "Mixed carrier cycle leaked");
}

void marker_interfaces() {
    std::weak_ptr<const LslScriptClass> weak_class;
    std::weak_ptr<const LslInterfaceTable> weak_table;
    {
        auto type = descriptor();
        auto empty_a = std::make_shared<LslScriptClassDescriptor>(*type->interface_implementations[0].interface_type);
        empty_a->canonical_name = "EmptyA";
        empty_a->class_index = 4;
        empty_a->interface_methods.clear();
        auto empty_b = std::make_shared<LslScriptClassDescriptor>(*empty_a);
        empty_b->canonical_name = "EmptyB";
        empty_b->class_index = 5;
        type->interface_implementations = {{empty_a, {}}, {empty_b, {}}};
        const auto value = std::get<Class>(make_lsl_script_class(type));
        const auto table = value->interface_tables[0];
        check(table == value->interface_tables[1] && table->methods.size() == 1 &&
                  table->methods[0]->marker_interface_dummy && lsl_interface_table_target(table) == value &&
                  lsl_interface_table_object_size(table) == 8 && valid_lsl_script_class_interface_cache(*value),
              "Empty interfaces did not share the original per-class marker table/target");
        LslCheckpoint state;
        state.state = "default";
        state.globals = {table, value};
        const auto internal = decode_lsl_checkpoint(encode_lsl_checkpoint(state));
        check(internal &&
                  std::get<Class>(internal->globals[1])->interface_tables[0] ==
                      std::get<Class>(internal->globals[1])->interface_tables[1] &&
                  std::get<Table>(internal->globals[0]) == std::get<Class>(internal->globals[1])->interface_tables[0],
              "Internal marker cache/alias sharing changed");
        bool failed = false;
        try {
            (void)encode_persistent_lsl_checkpoint(state);
        } catch (const std::runtime_error &error) {
            failed = std::string(error.what()) ==
                     "Exception: cant find script-defined delegate for XMRSDTypeClObj.MarkerInterfaceDummy type "
                     "OpenSim.Region.ScriptEngine.Yengine.XMRSDTypeClObj+MarkerInterfaceDummy";
        }
        check(failed, "External marker alias did not reproduce original writer fault");
        state.globals = {value}; // Class cache is regenerated, never serialized as an alias.
        const auto persistent = decode_lsl_checkpoint(encode_persistent_lsl_checkpoint(state));
        check(persistent &&
                  std::get<Class>(persistent->globals[0])->interface_tables[0] ==
                      std::get<Class>(persistent->globals[0])->interface_tables[1] &&
                  std::get<Class>(persistent->globals[0])->interface_tables[0]->methods[0]->marker_interface_dummy,
              "Cache-only class persistence serialized marker or lost reconstruction");
        weak_class = value;
        weak_table = table;
    }
    collect_lsl_fixed_arrays();
    check(weak_class.expired() && weak_table.expired(), "Shared marker cache cycle leaked");
}

void parameter_alias_metadata() {
    check(lsl_interface_implementation_signature_compatible("integer(key)", "integer(string)") &&
              !lsl_interface_implementation_signature_compatible("key(string)", "string(string)") &&
              !lsl_interface_implementation_signature_compatible("integer(key[])", "integer(string[])") &&
              !lsl_interface_implementation_signature_compatible("integer(char)", "integer(integer)"),
          "Parameter-only key/string mapping compatibility broadened or disappeared");
    auto type = descriptor();
    auto declared = std::make_shared<LslScriptClassDescriptor>(*type->interface_implementations[0].interface_type);
    declared->interface_methods = {{"Reader.Read(string)", "integer(string)"}};
    type->interface_implementations = {{declared, {{-1, "Derived.Read(key)", "integer(key)", "native_Derived_key"}}}};
    check(valid_lsl_script_class_hierarchy(*type), "Accepted key/string parameter mapping descriptor rejected");
    const auto value = std::get<Class>(make_lsl_script_class(type));
    check(value->interface_tables[0]->methods[0]->delegate_signature == "integer(key)",
          "Implementation delegate type was normalized to requested interface type");
    type = descriptor();
    type->virtual_slots[0] = {"Derived", "Derived.Read(key)", "native_Derived_key", "integer(key)"};
    type->interface_implementations = {{declared, {{0, "Base.Read(string)", "integer(string)", "native_Base_string"}}}};
    const auto virtual_value = std::get<Class>(make_lsl_script_class(type));
    const auto method = virtual_value->interface_tables[0]->methods[0];
    check(method->source_method == "Derived.Read(key)" && method->native_function == "native_Derived_key" &&
              method->delegate_signature == "integer(string)" && valid_lsl_script_class_interface_cache(*virtual_value),
          "Virtual interface method did not preserve declared mapping delegate type");
    const auto other_type =
        make_lsl_interface_delegate("Derived.Read(key)", "integer(key)", "native_Derived_key", virtual_value);
    check(!same_lsl_interface_delegate(*method, *other_type),
          "CLR-compatible method parameters collapsed distinct delegate type identities");
}

void receive_signature() {
    auto type = descriptor();
    const auto value = std::get<Class>(make_lsl_script_class(type));
    const auto dictionary = std::get<std::shared_ptr<const LslAssociativeArray>>(make_lsl_associative_array());
    const auto table = value->interface_tables[0];
    lsl_associative_set(dictionary, std::int32_t{1}, table);
    LslAssociativeReceiveTrace trace;
    trace.definitions.push_back({dictionary, {{std::int32_t{1}, table}}});
    capture_lsl_associative_receive_signature(trace);
    check(lsl_associative_receive_signature_current(trace), "Fresh interface receive signature stale");
    table->identity_hash = 321;
    check(lsl_associative_receive_signature_current(trace), "Lazy interface hash invalidated receive provenance");
    std::swap(value->interface_tables[0], value->interface_tables[1]);
    check(!lsl_associative_receive_signature_current(trace), "Cache slot order mutation missed");
    std::swap(value->interface_tables[0], value->interface_tables[1]);
    auto method = std::const_pointer_cast<LslInterfaceDelegate>(table->methods[0]);
    const auto original = method->source_method;
    method->source_method = "Derived.Other()";
    check(!lsl_associative_receive_signature_current(trace), "Delegate source mutation missed");
    method->source_method = original;
    type->interface_implementations[0].methods[0].virtual_slot = -1;
    check(!lsl_associative_receive_signature_current(trace), "Declared virtual mapping mutation missed");
    type->interface_implementations[0].methods[0].virtual_slot = 0;
    check(lsl_associative_receive_signature_current(trace), "Exact interface graph restoration stayed stale");
}
} // namespace

int main() {
    try {
        cache_and_codec();
        collection();
        marker_interfaces();
        parameter_alias_metadata();
        receive_signature();
        collect_lsl_fixed_arrays();
        std::cout << "Interface table cache/codec/GC/receive-signature foundation checks passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
