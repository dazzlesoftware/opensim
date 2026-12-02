// Synthetic native graph lifetime/clone controls, not original script admission.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_associative_array.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include <iostream>
using namespace utf16_test;

namespace {
using Assoc = std::shared_ptr<const LslAssociativeArray>;
using Class = std::shared_ptr<const LslScriptClass>;
using Array = std::shared_ptr<const LslFixedArray>;
using Box = std::shared_ptr<const LslObjectBox>;
using List = std::shared_ptr<const LslList>;

struct Observed {
    std::weak_ptr<const LslAssociativeArray> associative;
    std::weak_ptr<const LslScriptClass> instance;
    std::weak_ptr<const LslFixedArray> array;
    std::weak_ptr<const LslObjectBox> box;
    std::weak_ptr<const LslList> list;
    std::weak_ptr<const LslAssociativeKey> key;
};

Box box_of(const Assoc &a) {
    return std::get<Box>(a->entries.at(0).value);
}

List list_of(const Assoc &a) {
    return std::get<List>(box_of(a)->value);
}

Class class_of(const Assoc &a) {
    return std::get<Class>(list_of(a)->items.at(0));
}

Array array_of(const Assoc &a) {
    return std::get<Array>(class_of(a)->instance_arrays[5].at(0));
}

void cycle_and_clone() {
    Observed weak;
    Assoc clone;
    Box external_box;
    {
        auto a = std::get<Assoc>(make_lsl_associative_array());
        auto descriptor = std::make_shared<LslScriptClassDescriptor>();
        descriptor->source_hash = "synthetic-cycle";
        descriptor->canonical_name = "Cycle";
        descriptor->instance_sizes[5] = 1;
        auto instance = std::get<Class>(make_lsl_script_class(descriptor));
        auto raw = std::get<Array>(make_lsl_fixed_array(LslFixedArrayKind::Object, 1));
        auto list = std::make_shared<LslList>();
        list->items = {instance};
        auto box = std::make_shared<LslObjectBox>(LslObjectBox{List(list), {}});
        auto key = lsl_associative_key(std::int32_t{1});
        // Deliberately construct a raw mixed carrier graph without claiming that an
        // ObjectBox wrapping a List is a valid original CLR box/source expression.
        a->entries.push_back({key, Box(box)});
        instance->instance_arrays[5][0] = raw;
        lsl_fixed_array_set(raw, 0, a);
        register_lsl_associative_graph(a);
        weak = {a, instance, raw, box, list, key};
        external_box = box;
        collect_lsl_fixed_arrays();
        check(a->entries.size() == 1 && list->items.size() == 1 && lsl_fixed_array_size(raw) == 1,
              "Rootedmixed graphwascollected");
        clone = std::get<Assoc>(clone_lsl_associative_graph(a));
        check(clone != a && box_of(clone) != Box(box) && list_of(clone) != List(list) && class_of(clone) != instance &&
                  array_of(clone) != raw,
              "Clone retained mutable sourcecarrier");
        check(std::get<Assoc>(lsl_fixed_array_get(array_of(clone), 0)) == clone,
              "Clone split mixedcycle backreference");
        check(clone->entries[0].key != key && clone->own_heap == a->own_heap, "Clone keydetachment/ownledger mismatch");
        lsl_fixed_array_set(array_of(clone), 0, std::int32_t{9});
        check(std::get<Assoc>(lsl_fixed_array_get(raw, 0)) == a, "Clone mutation changedsourcegraph");
        lsl_fixed_array_set(array_of(clone), 0, clone);
    }
    collect_lsl_fixed_arrays();
    check(!weak.associative.expired() && !weak.instance.expired() && !weak.array.expired() && !weak.list.expired(),
          "ExternalBox root failed toretain mixedcycle");
    external_box.reset();
    collect_lsl_fixed_arrays();
    check(weak.associative.expired() && weak.instance.expired() && weak.array.expired() && weak.box.expired() &&
              weak.list.expired() && weak.key.expired(),
          "Unrootedmixed nativecycle leaked");
    std::weak_ptr<const LslAssociativeArray> cloned = clone;
    clone.reset();
    collect_lsl_fixed_arrays();
    check(cloned.expired(), "Clonedmixedcycle leaked");
}

void key_dag_and_list_cycle() {
    std::weak_ptr<const LslAssociativeArray> observed;
    std::shared_ptr<const LslAssociativeKey> external_key;
    {
        auto a = std::get<Assoc>(make_lsl_associative_array());
        auto list = std::make_shared<LslList>();
        list->items = {LslBoxedInteger{1}, LslBoxedInteger{2}};
        auto key = lsl_associative_key(List(list));
        a->entries.push_back({key, a});
        external_key = key;
        observed = a;
    }
    collect_lsl_fixed_arrays();
    check(observed.expired(), "Externalkey falselyrooteditsowning associativecontainer");
    check(external_key->children.size() == 2 && std::get<List>(external_key->original)->items.size() == 2,
          "Live normalizedkey DAG wascleared");
    external_key.reset();
    collect_lsl_fixed_arrays();
    // A List-only selfcycle discovered from an associative entry must also break;
    // clearing just the associative vector would leave the List selfedge leaked.
    std::weak_ptr<const LslList> weaklist;
    {
        auto a = std::get<Assoc>(make_lsl_associative_array());
        auto list = std::make_shared<LslList>();
        list->items = {List(list)};
        a->entries.push_back({lsl_associative_key(1), List(list)});
        register_lsl_associative_graph(a);
        weaklist = list;
    }
    collect_lsl_fixed_arrays();
    check(weaklist.expired(), "Discoveredunrooted Listselfcycle leaked");
}
} // namespace

int main() {
    try {
        cycle_and_clone();
        key_dag_and_list_cycle();
        std::cout << "Synthetic rooted/unrooted mixedcarrier andcloning controls; no source/codecclaim.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
