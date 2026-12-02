// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "opensim/script/lsl_associative_array.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
using namespace opensim::script;

namespace {
using Assoc = std::shared_ptr<const LslAssociativeArray>;
using Node = LslAssociativeTreeNode;

void check(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}

LslCheckpoint cp(const Assoc &a) {
    LslCheckpoint result;
    result.program_hash = "tree";
    result.state = "default";
    result.globals = {a};
    result.initialized_globals = 1;
    return result;
}

std::int32_t integer(const LslValue &v) {
    const auto box = std::get_if<std::shared_ptr<const LslObjectBox>>(&v);
    return std::get<std::int32_t>(box && *box ? (*box)->value : v);
}

Assoc source() {
    auto a = std::get<Assoc>(make_lsl_associative_array());
    constexpr std::array<std::int32_t, 5> keys{INT32_MIN, 0, INT32_MAX, -1, 1};
    for (std::size_t i = 0; i < keys.size(); ++i)
        lsl_associative_set(a, keys[i], std::int32_t(10 + i));
    lsl_associative_set(a, std::int32_t{2}, LslNullObject{});
    lsl_associative_set(a, std::int32_t{INT32_MAX}, LslNullObject{});
    lsl_associative_set(a, std::int32_t{INT32_MAX}, std::int32_t{92});
    return a;
}

void same_tree(const Assoc &a, const Assoc &b) {
    check(a->tree_root == b->tree_root && a->tree_nodes.size() == b->tree_nodes.size(), "Tree root/count changed");
    for (std::size_t i = 0; i < a->tree_nodes.size(); ++i) {
        const auto &x = a->tree_nodes[i];
        const auto &y = b->tree_nodes[i];
        check(x.left == y.left && x.right == y.right && x.red == y.red, "Tree links/colors changed");
    }
}

void roundtrip() {
    auto a = source();
    check(a->entries.size() == 5 && a->own_heap == 104, "Measured tree count/ledger differs");
    check(std::holds_alternative<LslNullObject>(lsl_associative_get(a, std::int32_t{INT32_MIN})),
          "Measured live unreachable existing key became reachable");
    auto wire = encode_lsl_checkpoint(cp(a));
    check(wire[3] == 25, "Nonempty internal tree not schema25");
    auto saved = decode_lsl_checkpoint(wire);
    check(bool(saved), "Internal tree rejected");
    auto internal = std::get<Assoc>(saved->globals[0]);
    same_tree(a, internal);
    check(std::holds_alternative<LslNullObject>(lsl_associative_get(internal, std::int32_t{INT32_MIN})),
          "Internal tree lookup shape lost");
    check(encode_lsl_checkpoint(*saved) == wire, "Internal tree wire unstable");
    auto detached = std::get<Assoc>(clone_lsl_associative_graph(a));
    check(detached != a, "Clone retained outer identity");
    same_tree(a, detached);
    check(std::holds_alternative<LslNullObject>(lsl_associative_get(detached, std::int32_t{INT32_MIN})),
          "Graph detach rebuilt tree");
    auto persistent = encode_persistent_lsl_checkpoint(cp(a));
    check(persistent[3] == 24, "Persistent tree unnecessarily promoted");
    auto migrated = decode_lsl_checkpoint(persistent);
    check(bool(migrated), "Persistent tree rejected");
    auto external = std::get<Assoc>(migrated->globals[0]);
    check(integer(lsl_associative_get(external, std::int32_t{INT32_MIN})) == 10,
          "Measured migration failed to rebuild/reach MIN");
    constexpr std::array<std::int32_t, 5> expected{INT32_MIN, -1, 0, 1, INT32_MAX};
    for (std::size_t i = 0; i < expected.size(); ++i)
        check(integer(lsl_associative_index(external, static_cast<std::int32_t>(i))) == expected[i],
              "Measured migrated enumeration differs");
    const auto before = encode_lsl_checkpoint(cp(a));
    LslAssociativeHeapHooks hooks;
    hooks.check_delta = [](auto) { throw std::runtime_error("quota"); };
    bool rejected = false;
    try {
        lsl_associative_set(a, std::int32_t{2}, LslNullObject{}, hooks);
    } catch (const std::runtime_error &) {
        rejected = true;
    }
    check(rejected && encode_lsl_checkpoint(cp(a)) == before, "Quota rejection rebalanced tree");
    // Derived legacy24 wire control: remove only the newly appended topology
    // section from the one-array internal25 payload, retaining every old byte.
    std::vector<std::uint8_t> topology;
    const auto put = [&](std::size_t index) {
        const auto value = index == Node::none ? UINT32_MAX : static_cast<std::uint32_t>(index);
        for (unsigned i = 0; i < 4; ++i)
            topology.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
    };
    put(a->tree_root);
    for (const auto &node : a->tree_nodes) {
        put(node.left);
        put(node.right);
        topology.push_back(node.red);
    }
    a->own_heap = -14;
    auto legacy = encode_lsl_checkpoint(cp(a));
    auto at = std::search(legacy.begin(), legacy.end(), topology.begin(), topology.end());
    check(at != legacy.end(), "Derived legacy topology payload not found");
    check(std::search(at + topology.size(), legacy.end(), topology.begin(), topology.end()) == legacy.end(),
          "Derived legacy topology marker ambiguous");
    legacy.erase(at, at + topology.size());
    legacy[3] = 24;
    auto old = decode_lsl_checkpoint(legacy);
    check(bool(old), "Legacy24 enumeration-only internal wire rejected");
    auto reconstructed = std::get<Assoc>(old->globals[0]);
    check(reconstructed->own_heap == -14, "Legacy internal rebuild recomputed saved ledger");
    check(integer(lsl_associative_get(reconstructed, std::int32_t{INT32_MIN})) == 10,
          "Legacy rebuild claimed unavailable historical lookup shape");
    auto empty = std::get<Assoc>(make_lsl_associative_array());
    check(encode_lsl_checkpoint(cp(empty))[3] == 24, "Empty internal array unnecessarily promoted");
}

void malformed() {
    auto a = source();
    const auto before = encode_lsl_checkpoint(cp(a));
    const auto reject = [&](std::vector<Node> nodes, std::size_t root) {
        bool bad = false;
        try {
            restore_lsl_associative_tree(a, std::move(nodes), root);
        } catch (const std::invalid_argument &) {
            bad = true;
        }
        check(bad && encode_lsl_checkpoint(cp(a)) == before, "Malformed topology accepted or mutated target");
    };
    reject(a->tree_nodes, Node::none);
    auto nodes = a->tree_nodes;
    nodes[a->tree_root].red = true;
    reject(nodes, a->tree_root);
    nodes = a->tree_nodes;
    nodes[a->tree_root].left = a->tree_root;
    reject(nodes, a->tree_root);
    nodes = a->tree_nodes;
    nodes[a->tree_root].right = nodes.size();
    reject(nodes, a->tree_root);
    nodes = a->tree_nodes;
    nodes.pop_back();
    reject(nodes, a->tree_root);
    auto wire = before;
    wire[3] = 24;
    check(!decode_lsl_checkpoint(wire), "Old schema consumed unsupported tree bytes");
    for (std::size_t n = 0; n < before.size(); ++n)
        check(!decode_lsl_checkpoint(std::span(before).first(n)), "Truncated tree accepted");
}
} // namespace

int main() {
    try {
        roundtrip();
        malformed();
        std::cout << "Associative tree topology checks passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
