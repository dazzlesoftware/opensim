// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "opensim/script/lsl_associative_array.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include <iostream>
#include <stdexcept>
using namespace opensim::script;

namespace {
using Assoc = std::shared_ptr<const LslAssociativeArray>;
using List = std::shared_ptr<const LslList>;
using Box = std::shared_ptr<const LslObjectBox>;
using Class = std::shared_ptr<const LslScriptClass>;

void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}

LslCheckpoint base() {
    LslCheckpoint cp;
    cp.program_hash = "assoc-cp";
    cp.state = "default";
    return cp;
}

Assoc array() {
    return std::get<Assoc>(make_lsl_associative_array());
}

LslCheckpoint read(const LslCheckpoint &cp, bool persistent = false) {
    auto bytes = persistent ? encode_persistent_lsl_checkpoint(cp) : encode_lsl_checkpoint(cp);
    check(bytes[3] == (persistent ? 24 : 25), "Associative selective schema differs");
    auto decoded = decode_lsl_checkpoint(bytes);
    check(bool(decoded), "Valid associative checkpoint rejected");
    return *decoded;
}

void graph() {
    auto a = array();
    auto key = std::make_shared<LslObjectBox>();
    key->value = std::int32_t{7};
    lsl_associative_set(a, Box(key), Box(key));
    lsl_associative_set(a, std::int32_t{8}, a);
    auto list = std::make_shared<LslList>();
    list->items = {std::int32_t{3}};
    lsl_associative_set(a, std::int32_t{9}, List(list));
    auto d = std::make_shared<LslScriptClassDescriptor>();
    d->source_hash = "source";
    d->canonical_name = "Carrier";
    d->instance_sizes[5] = 1;
    auto c = std::get<Class>(make_lsl_script_class(d));
    c->instance_arrays[5][0] = a;
    auto cp = base();
    cp.globals = {a, Box(key), List(list), c, a};
    cp.initialized_globals = 5;
    a->own_heap = -102;
    auto result = read(cp);
    auto restored = std::get<Assoc>(result.globals[0]);
    check(restored == std::get<Assoc>(result.globals[4]), "Associative repeated reference split");
    check(restored->own_heap == -102, "Internal associative ledger recomputed");
    check(std::get<Assoc>(lsl_associative_get(restored, std::int32_t{8})) == restored, "Associative selfcycle split");
    check(std::get<Box>(lsl_associative_get(restored, std::int32_t{7})) == std::get<Box>(result.globals[1]),
          "Stored box alias split");
    check(std::get<Box>(restored->entries[0].key->original) == std::get<Box>(result.globals[1]),
          "Raw boxed key identity split");
    check(std::get<List>(lsl_associative_get(restored, std::int32_t{9})) == std::get<List>(result.globals[2]),
          "List value alias split");
    check(std::get<Assoc>(std::get<Class>(result.globals[3])->instance_arrays[5][0]) == restored,
          "Class/assoc crosscycle split");
    check(encode_lsl_checkpoint(result) == encode_lsl_checkpoint(cp), "Internal associative encoding unstable");
    auto migrated = read(cp, true);
    auto ma = std::get<Assoc>(migrated.globals[0]);
    check(ma->own_heap != -102, "Persistent ledger retained stale internal value");
    check(std::get<Box>(ma->entries[0].key->original) != std::get<Box>(migrated.globals[1]),
          "Persistent primitive key box incorrectly interned");
    check(std::get<Assoc>(lsl_associative_get(ma, std::int32_t{8})) == ma, "Persistent associative cycle split");
    check(a->own_heap == -102, "Persistent encoding mutated source ledger");
}

void stale_key() {
    auto a = array();
    auto list = std::make_shared<LslList>();
    list->items = {std::int32_t{1}, std::int32_t{2}};
    lsl_associative_set(a, List(list), std::int32_t{19});
    list->items[0] = std::int32_t{3};
    auto cp = base();
    cp.globals = {a, List(list)};
    cp.initialized_globals = 2;
    auto old = std::make_shared<LslList>();
    old->items = {std::int32_t{1}, std::int32_t{2}};
    auto internal = read(cp);
    auto ia = std::get<Assoc>(internal.globals[0]);
    check(std::get<std::int32_t>(lsl_associative_get(ia, List(old))) == 19,
          "Internal sanitized key was regenerated from mutated List");
    check(std::get<List>(ia->entries[0].key->original) == std::get<List>(internal.globals[1]),
          "Retained original List identity split");
    auto migrated = read(cp, true);
    auto ma = std::get<Assoc>(migrated.globals[0]);
    check(std::get<std::int32_t>(lsl_associative_get(ma, migrated.globals[1])) == 19,
          "Persistent FixKey did not use retained original List");
    check(std::holds_alternative<LslNullObject>(lsl_associative_get(ma, List(old))),
          "Persistent stale normalized key survived");
}

void null_and_hidden() {
    auto a = array();
    lsl_associative_restore_entry(a, std::int32_t{1}, LslNullObject{});
    auto cp = base();
    auto hidden = std::make_shared<LslList>();
    hidden->items = {a};
    cp.globals = {List(hidden)};
    cp.initialized_globals = 1;
    for (bool persistent : {false, true}) {
        auto restored = read(cp, persistent);
        auto target = std::get<Assoc>(std::get<List>(restored.globals[0])->items[0]);
        check(target->entries.size() == 1 && std::holds_alternative<LslNullObject>(target->entries[0].value),
              "Stored null removed during migration");
    }
}

void malformed() {
    auto a = array();
    lsl_associative_set(a, std::int32_t{17}, std::int32_t{31});
    auto cp = base();
    cp.globals = {a};
    cp.initialized_globals = 1;
    auto bytes = encode_lsl_checkpoint(cp);
    for (std::size_t i = 0; i < bytes.size(); ++i)
        check(!decode_lsl_checkpoint(std::span(bytes).first(i)), "Truncated associative checkpoint accepted");
    auto old = bytes;
    old[3] = 23;
    check(!decode_lsl_checkpoint(old), "Old schema accepted associative tag27");
    a->entries.push_back(a->entries[0]);
    bool duplicate_rejected = false;
    try {
        (void)decode_lsl_checkpoint(encode_lsl_checkpoint(cp));
    } catch (const std::invalid_argument &) {
        duplicate_rejected = true;
    }
    check(duplicate_rejected, "Legacy topology rebuild accepted duplicate key");
    a->entries.pop_back();
    auto bad = std::make_shared<LslAssociativeKey>(*a->entries[0].key);
    bad->type_name = "UnsupportedKey";
    a->entries[0].key = bad;
    check(!decode_lsl_checkpoint(encode_lsl_checkpoint(cp)), "Malformed normalized key type accepted");
    auto cyclic = std::make_shared<LslAssociativeKey>();
    cyclic->type_name = "XMRArrayListKey";
    cyclic->original = List(std::make_shared<LslList>());
    cyclic->children = {cyclic};
    a->entries[0].key = cyclic;
    check(!decode_lsl_checkpoint(encode_lsl_checkpoint(cp)), "Cyclic normalized child tree accepted");
    cyclic->children.clear();
}

void old_versions() {
    auto cp = base();
    cp.globals = {std::int32_t{4}};
    cp.initialized_globals = 1;
    check(encode_lsl_checkpoint(cp)[3] == 1, "Plain checkpoint unnecessarily promoted");
    auto d = make_lsl_script_array_descriptor("source", "integer", 1);
    const std::array<std::int32_t, 1> dims{2};
    cp.globals = {make_lsl_script_array(d, dims)};
    check(encode_lsl_checkpoint(cp)[3] == 21, "Matched ownerless class no longer schema21");
}
} // namespace

int main() {
    try {
        graph();
        stale_key();
        null_and_hidden();
        malformed();
        old_versions();
        std::cout << "Associative checkpoint checks passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
