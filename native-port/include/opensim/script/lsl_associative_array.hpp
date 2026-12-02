// Isolated draft; no source parser or checkpoint integration.
#pragma once
#include "opensim/script/lsl_runtime.hpp"
#include <functional>
#include <limits>
#include <span>

namespace opensim::script {
struct LslAssociativeKey {
    std::string type_name;
    mutable LslValue original = std::int32_t{0};
    mutable std::vector<std::shared_ptr<const LslAssociativeKey>> children;
};

struct LslAssociativeEntry {
    std::shared_ptr<const LslAssociativeKey> key;
    LslValue value;
};

// Topology contains no owning graph references. Indices address entries and
// nodes in the same in-order layout; colors/shape affect nontransitive keys.
struct LslAssociativeTreeNode {
    static constexpr std::size_t none = std::numeric_limits<std::size_t>::max();
    std::size_t left = none, right = none;
    bool red = false;
};

struct LslAssociativeArray {
    mutable std::vector<LslAssociativeEntry> entries;
    mutable std::int32_t own_heap = 64;
    mutable std::vector<LslAssociativeTreeNode> tree_nodes;
    mutable std::size_t tree_root = LslAssociativeTreeNode::none;
};

// These are external checkpoint roots, not fields owned by a dictionary.
// Thus retained wire key/value graphs cannot introduce array->trace cycles.
struct LslAssociativeReceiveDefinition {
    std::weak_ptr<const LslAssociativeArray> array;
    std::vector<std::pair<LslValue, LslValue>> entries;
};

struct LslAssociativeReceiveTrace {
    std::vector<LslAssociativeReceiveDefinition> definitions;
    // Process-local exact graph snapshot; never serialized or a cryptographic hash.
    std::vector<std::uint8_t> decoded_graph_signature;
};

void capture_lsl_associative_receive_signature(LslAssociativeReceiveTrace &);
bool lsl_associative_receive_signature_current(const LslAssociativeReceiveTrace &);

struct LslAssociativeHeapHooks {
    std::function<void(std::int32_t)> check_delta;
    std::function<std::int32_t(const LslValue &)> size_of;
};

// Rebuild missing legacy topology from enumeration insertion order. This does
// not recover unavailable historical shape from pre-schema25 checkpoints.
void ensure_lsl_associative_tree(const std::shared_ptr<const LslAssociativeArray> &);
void restore_lsl_associative_tree(const std::shared_ptr<const LslAssociativeArray> &,
                                  std::vector<LslAssociativeTreeNode>, std::size_t root);
LslValue clone_lsl_associative_graph(LslValue);
void register_lsl_associative_graph(const LslValue &);
void register_lsl_associative_array(const std::shared_ptr<const LslAssociativeArray> &);
std::shared_ptr<const LslAssociativeKey> lsl_associative_key(const LslValue &);
int lsl_associative_compare(const LslAssociativeKey &, const LslAssociativeKey &);
LslValue make_lsl_associative_array(const LslAssociativeHeapHooks & = {});
LslValue lsl_associative_get(const std::shared_ptr<const LslAssociativeArray> &, const LslValue &key);
void lsl_associative_set(const std::shared_ptr<const LslAssociativeArray> &, const LslValue &key, LslValue,
                         const LslAssociativeHeapHooks & = {});
// Original migration Add semantics: stored null is not source-level removal;
// heap preflight/debit occurs before duplicate-key admission.
void lsl_associative_restore_entry(const std::shared_ptr<const LslAssociativeArray> &, const LslValue &key, LslValue,
                                   const LslAssociativeHeapHooks & = {});
void lsl_associative_clear(const std::shared_ptr<const LslAssociativeArray> &, const LslAssociativeHeapHooks & = {});
std::int32_t lsl_associative_count(const std::shared_ptr<const LslAssociativeArray> &);
LslValue lsl_associative_index(const std::shared_ptr<const LslAssociativeArray> &, std::int32_t);
LslValue lsl_associative_value(const std::shared_ptr<const LslAssociativeArray> &, std::int32_t);
} // namespace opensim::script
