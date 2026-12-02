#include "opensim/script/lsl_associative_array.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/script/lsl_script_delegate.hpp"
#include "opensim/script/lsl_interface_table.hpp"
#include "lsl_array_conversion_support.hpp"
#include <algorithm>
#include <bit>
#include <map>
#include <set>
#include <type_traits>

namespace opensim::script {
namespace {
namespace detail = array_conversion_detail;

std::int32_t add(std::int32_t a, std::int32_t b) {
    return std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(a) + static_cast<std::uint32_t>(b));
}

int difference(std::int32_t a, std::int32_t b) {
    return add(a, std::bit_cast<std::int32_t>(0u - static_cast<std::uint32_t>(b)));
}

void null_key() {
    throw std::runtime_error("ArgumentNullException: Value cannot be null. (Parameter 'key')");
}

const LslAssociativeArray &require(const std::shared_ptr<const LslAssociativeArray> &p) {
    if (!p)
        detail::null_reference();
    return *p;
}

std::shared_ptr<const LslAssociativeKey> key(const LslValue &input, std::set<const LslList *> &active) {
    const auto *box = std::get_if<std::shared_ptr<const LslObjectBox>>(&input);
    const auto &raw = detail::payload(input);
    if (detail::is_null(raw) || std::holds_alternative<LslBoxedNullString>(raw) ||
        std::holds_alternative<LslBoxedNullKey>(raw))
        null_key();
    LslValue cleaned = raw;
    if (auto p = std::get_if<LslBoxedInteger>(&raw))
        cleaned = p->value;
    else if (auto p = std::get_if<LslBoxedFloat>(&raw))
        cleaned = p->value;
    else if (std::holds_alternative<LslBoxedString>(raw) || std::holds_alternative<LslBoxedKey>(raw) ||
             std::holds_alternative<LslBoxedUtf16String>(raw) || std::holds_alternative<LslBoxedUtf16Key>(raw)) {
        if (box && *box && (*box)->string_field)
            cleaned = (*box)->string_field;
        else
            cleaned = make_lsl_string(*lsl_string_code_units(raw));
    }
    auto result = std::make_shared<LslAssociativeKey>();
    result->original = cleaned;
    if (auto p = std::get_if<std::shared_ptr<const LslList>>(&cleaned)) {
        if (!*p)
            null_key();
        if (!active.insert(p->get()).second)
            throw std::runtime_error("Unsupported cyclic associative List key");

        struct Release {
            std::set<const LslList *> &active;
            const LslList *p;

            ~Release() {
                active.erase(p);
            }
        } release{active, p->get()};

        if ((*p)->items.size() == 1)
            return key((*p)->items[0], active);
        result->type_name = "XMRArrayListKey";
        for (const auto &item : (*p)->items) {
            try {
                result->children.push_back(key(item, active));
            } catch (const std::runtime_error &error) {
                // XMRArrayListKey hashes cleaned components immediately; a
                // null component faults before the dictionary null-key guard.
                if (std::string_view(error.what()).starts_with("ArgumentNullException:"))
                    detail::null_reference();
                throw;
            }
        }
    } else if (std::holds_alternative<std::int32_t>(cleaned))
        result->type_name = "Int32";
    else if (std::holds_alternative<double>(cleaned))
        result->type_name = "Double";
    else if (std::holds_alternative<framework::Vector3d>(cleaned))
        result->type_name = "Vector3";
    else if (std::holds_alternative<LslRotation>(cleaned))
        result->type_name = "Quaternion";
    else if (lsl_string_code_units(cleaned))
        result->type_name = "String";
    else
        throw std::runtime_error("Exception: unsupported key type " + detail::short_type_name(cleaned));
    if (result->type_name == "Int32" || result->type_name == "Double" || result->type_name == "Vector3" ||
        result->type_name == "Quaternion") {
        const bool unchanged = std::holds_alternative<std::int32_t>(raw) || std::holds_alternative<double>(raw) ||
                               std::holds_alternative<framework::Vector3d>(raw) ||
                               std::holds_alternative<LslRotation>(raw);
        // FixKey returns existing raw CLR boxes unchanged. SDK primitive
        // normalization boxes its cleaned primitive once; index reuses it.
        result->original = unchanged && box && *box ? input : make_lsl_object_box(cleaned);
    }
    return result;
}

template <class T> int order(const T &a, const T &b) {
    return a < b ? -1 : a > b ? 1 : 0;
}

#include "lsl_associative_tree.inc"

std::int32_t size(const LslValue &value, const LslAssociativeHeapHooks &hooks) {
    // An associative reference in Object storage has no recursively aggregated debit.
    const auto &raw = detail::payload(value);
    if (std::holds_alternative<std::shared_ptr<const LslAssociativeArray>>(raw))
        return 0;
    return hooks.size_of ? hooks.size_of(value) : lsl_script_class_object_size(value);
}

void preflight(const LslAssociativeHeapHooks &hooks, std::int32_t old, std::int32_t next) {
    if (hooks.check_delta)
        hooks.check_delta(difference(next, old));
}
} // namespace

std::shared_ptr<const LslAssociativeKey> lsl_associative_key(const LslValue &value) {
    std::set<const LslList *> active;
    return key(value, active);
}

int lsl_associative_compare(const LslAssociativeKey &a, const LslAssociativeKey &b) {
    if (const auto names = a.type_name.compare(b.type_name))
        return names;
    if (a.type_name == "Int32")
        return difference(std::get<std::int32_t>(detail::payload(a.original)),
                          std::get<std::int32_t>(detail::payload(b.original)));
    if (a.type_name == "Double")
        return order(std::get<double>(detail::payload(a.original)), std::get<double>(detail::payload(b.original)));
    if (a.type_name == "String") {
        const auto x = *lsl_string_code_units(a.original), y = *lsl_string_code_units(b.original);
        return x < y ? -1 : x > y ? 1 : 0;
    }
    if (a.type_name == "XMRArrayListKey") {
        if (const auto length =
                difference(static_cast<std::int32_t>(a.children.size()), static_cast<std::int32_t>(b.children.size())))
            return length;
        for (std::size_t i = 0; i < a.children.size(); ++i)
            if (auto c = lsl_associative_compare(*a.children[i], *b.children[i]))
                return c;
        return 0;
    }
    if (a.type_name == "Vector3") {
        const auto x = std::get<framework::Vector3d>(detail::payload(a.original)),
                   y = std::get<framework::Vector3d>(detail::payload(b.original));
        if (auto c = order(x.x, y.x))
            return c;
        if (auto c = order(x.y, y.y))
            return c;
        return order(x.z, y.z);
    }
    if (a.type_name == "Quaternion") {
        const auto x = std::get<LslRotation>(detail::payload(a.original)),
                   y = std::get<LslRotation>(detail::payload(b.original));
        if (auto c = order(x.x, y.x))
            return c;
        if (auto c = order(x.y, y.y))
            return c;
        if (auto c = order(x.z, y.z))
            return c;
        return order(x.w, y.w);
    }
    throw std::runtime_error("Exception: unsupported key type " + a.type_name);
}

void ensure_lsl_associative_tree(const std::shared_ptr<const LslAssociativeArray> &p) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    ensure_tree(require(p));
}

void restore_lsl_associative_tree(const std::shared_ptr<const LslAssociativeArray> &p,
                                  std::vector<LslAssociativeTreeNode> nodes, std::size_t root) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    const auto &a = require(p);
    constexpr auto nil = LslAssociativeTreeNode::none;
    if (nodes.size() != a.entries.size() || (nodes.empty() ? root != nil : root >= nodes.size()))
        throw std::invalid_argument("Invalid associative tree root/count");
    std::vector<bool> visited(nodes.size());
    std::size_t next = 0;
    const auto walk = [&](auto &&self, std::size_t i, bool parentred, unsigned depth) -> unsigned {
        if (i == nil)
            return 1;
        if (i >= nodes.size() || visited[i] || depth > 128 || (parentred && nodes[i].red))
            throw std::invalid_argument("Invalid associative tree links/colors");
        visited[i] = true;
        const auto &n = nodes[i];
        auto l = self(self, n.left, n.red, depth + 1);
        if (i != next++)
            throw std::invalid_argument("Invalid associative tree enumeration");
        auto r = self(self, n.right, n.red, depth + 1);
        if (l != r)
            throw std::invalid_argument("Invalid associative tree black height");
        return l + !n.red;
    };
    if (root != nil && nodes[root].red)
        throw std::invalid_argument("Invalid associative red root");
    walk(walk, root, false, 0);
    if (next != nodes.size())
        throw std::invalid_argument("Unreachable associative tree nodes");
    a.tree_nodes = std::move(nodes);
    a.tree_root = root;
}

LslValue make_lsl_associative_array(const LslAssociativeHeapHooks &hooks) {
    preflight(hooks, 0, 64);
    auto array = std::make_shared<LslAssociativeArray>();
    register_lsl_associative_array(array);
    return std::shared_ptr<const LslAssociativeArray>(array);
}

LslValue lsl_associative_get(const std::shared_ptr<const LslAssociativeArray> &p, const LslValue &value) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    const auto &array = require(p);
    const auto normalized = lsl_associative_key(value);
    ensure_tree(array);
    const auto index = AssociativeTree(array).find(*normalized);
    return index != LslAssociativeTreeNode::none ? array.entries[index].value : LslValue{LslNullObject{}};
}

void lsl_associative_set(const std::shared_ptr<const LslAssociativeArray> &p, const LslValue &value,
                         LslValue replacement, const LslAssociativeHeapHooks &hooks) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    const auto &array = require(p);
    const auto normalized = lsl_associative_key(value);
    register_lsl_associative_graph(normalized->original);
    register_lsl_associative_graph(replacement);
    ensure_tree(array);
    AssociativeTree tree(array);
    const auto index = tree.find(*normalized);
    const bool found = index != LslAssociativeTreeNode::none;
    const auto key_bytes = size(normalized->original, hooks);
    auto next = array.own_heap;
    if (found)
        next = difference(next, add(key_bytes, size(array.entries[index].value, hooks)));
    const bool remove = detail::is_null(replacement);
    if (!remove)
        next = add(next, add(key_bytes, size(replacement, hooks)));
    preflight(hooks, array.own_heap, next);
    array.own_heap = next;
    if (remove)
        tree.remove(*normalized);
    else if (found)
        array.entries[index].value = std::move(replacement);
    else if (!tree.add({normalized, std::move(replacement)})) {
        tree.publish();
        throw std::invalid_argument("Duplicate associative insert key");
    }
    tree.publish();
}

void lsl_associative_restore_entry(const std::shared_ptr<const LslAssociativeArray> &p, const LslValue &key,
                                   LslValue value, const LslAssociativeHeapHooks &hooks) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    const auto &array = require(p);
    const auto normalized = lsl_associative_key(key);
    register_lsl_associative_graph(normalized->original);
    register_lsl_associative_graph(value);
    ensure_tree(array);
    const auto next = add(array.own_heap, add(size(normalized->original, hooks), size(value, hooks)));
    preflight(hooks, array.own_heap, next);
    array.own_heap = next;
    AssociativeTree tree(array);
    const bool inserted = tree.add({normalized, std::move(value)});
    tree.publish();
    if (!inserted)
        throw std::invalid_argument("Duplicate associative restore key");
}

void lsl_associative_clear(const std::shared_ptr<const LslAssociativeArray> &p, const LslAssociativeHeapHooks &hooks) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    const auto &array = require(p);
    preflight(hooks, array.own_heap, 64);
    array.entries.clear();
    array.tree_nodes.clear();
    array.tree_root = LslAssociativeTreeNode::none;
    array.own_heap = 64;
}

std::int32_t lsl_associative_count(const std::shared_ptr<const LslAssociativeArray> &p) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    return static_cast<std::int32_t>(require(p).entries.size());
}

LslValue lsl_associative_index(const std::shared_ptr<const LslAssociativeArray> &p, std::int32_t n) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    const auto &array = require(p);
    ensure_tree(array);
    if (n < 0)
        throw std::runtime_error("IndexOutOfRangeException: Index was outside the bounds of the array.");
    return static_cast<std::size_t>(n) < array.entries.size() ? array.entries[n].key->original
                                                              : LslValue{LslNullObject{}};
}

LslValue lsl_associative_value(const std::shared_ptr<const LslAssociativeArray> &p, std::int32_t n) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    const auto &array = require(p);
    ensure_tree(array);
    if (n < 0)
        throw std::runtime_error("IndexOutOfRangeException: Index was outside the bounds of the array.");
    return static_cast<std::size_t>(n) < array.entries.size() ? array.entries[n].value : LslValue{LslNullObject{}};
}

#include "lsl_associative_receive_signature.inc"

} // namespace opensim::script
