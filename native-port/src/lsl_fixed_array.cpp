// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/script/lsl_interface_table.hpp"
#include "opensim/script/lsl_script_delegate.hpp"
#include "opensim/script/lsl_associative_array.hpp"
#include <mutex>
#include <unordered_map>

namespace opensim::script {
namespace {
struct Registry {
    std::recursive_mutex mutex;
    std::vector<std::weak_ptr<const LslFixedArray>> arrays;
    std::vector<std::weak_ptr<const LslScriptClass>> classes;
    std::vector<std::weak_ptr<const LslInterfaceTable>> tables;
    std::vector<std::weak_ptr<const LslInterfaceDelegate>> delegates;
    std::vector<std::weak_ptr<const LslScriptDelegate>> script_delegates;
    std::vector<std::weak_ptr<const LslScriptInstanceTarget>> script_instances;
    std::vector<std::weak_ptr<const LslAssociativeArray>> associative;
    std::vector<std::weak_ptr<const LslList>> lists;
    std::vector<std::weak_ptr<const LslObjectBox>> boxes;
    std::vector<std::weak_ptr<const LslAssociativeKey>> keys;
};

Registry &registry() {
    static Registry value;
    return value;
}
} // namespace

std::recursive_mutex &lsl_reference_graph_mutex() {
    return registry().mutex;
}

void register_lsl_script_class(const std::shared_ptr<const LslScriptClass> &value) {
    std::lock_guard lock(registry().mutex);
    registry().classes.emplace_back(value);
}

void register_lsl_interface_table(const std::shared_ptr<const LslInterfaceTable> &value) {
    std::lock_guard lock(registry().mutex);
    registry().tables.emplace_back(value);
}

void register_lsl_interface_delegate(const std::shared_ptr<const LslInterfaceDelegate> &value) {
    std::lock_guard lock(registry().mutex);
    registry().delegates.emplace_back(value);
}

void register_lsl_script_delegate(const std::shared_ptr<const LslScriptDelegate> &value) {
    std::lock_guard lock(registry().mutex);
    registry().script_delegates.emplace_back(value);
}

void register_lsl_script_instance_target(const std::shared_ptr<const LslScriptInstanceTarget> &value) {
    std::lock_guard lock(registry().mutex);
    registry().script_instances.emplace_back(value);
}

void register_lsl_associative_array(const std::shared_ptr<const LslAssociativeArray> &value) {
    std::lock_guard lock(registry().mutex);
    registry().associative.emplace_back(value);
}

void register_lsl_associative_graph(const LslValue &root) {
    auto &r = registry();
    std::lock_guard lock(r.mutex);
    std::unordered_map<const void *, bool> seen;
    std::function<void(const LslValue &)> visit;
    std::function<void(const std::shared_ptr<const LslScriptInstanceTarget> &)> script_instance;
    script_instance = [&](const auto &p) {
        if (!p || !seen.emplace(p.get(), true).second)
            return;
        r.script_instances.emplace_back(p);
        if (auto lease = p->try_acquire_graph_lease())
            p->trace_script_values(visit);
    };
    std::function<void(const std::shared_ptr<const LslAssociativeKey> &)> key;
    key = [&](const auto &p) {
        if (!p || !seen.emplace(p.get(), true).second)
            return;
        r.keys.emplace_back(p);
        visit(p->original);
        for (const auto &child : p->children)
            key(child);
    };
    visit = [&](const LslValue &value) {
        if (const auto *p = std::get_if<std::shared_ptr<const LslScriptDelegate>>(&value); p && *p) {
            if (!seen.emplace(p->get(), true).second)
                return;
            r.script_delegates.emplace_back(*p);
            script_instance((*p)->target);
        } else if (const auto *p = std::get_if<std::shared_ptr<const LslList>>(&value); p && *p) {
            if (!seen.emplace(p->get(), true).second)
                return;
            r.lists.emplace_back(*p);
            for (const auto &v : (*p)->items)
                visit(v);
        } else if (const auto *p = std::get_if<std::shared_ptr<const LslObjectBox>>(&value); p && *p) {
            if (!seen.emplace(p->get(), true).second)
                return;
            r.boxes.emplace_back(*p);
            visit((*p)->value);
        } else if (const auto *p = std::get_if<std::shared_ptr<const LslAssociativeArray>>(&value); p && *p) {
            if (!seen.emplace(p->get(), true).second)
                return;
            for (const auto &entry : (*p)->entries) {
                key(entry.key);
                visit(entry.value);
            }
        } else if (const auto *p = std::get_if<std::shared_ptr<const LslScriptClass>>(&value); p && *p) {
            if (!seen.emplace(p->get(), true).second)
                return;
            for (const auto &lane : (*p)->instance_arrays)
                for (const auto &v : lane)
                    visit(v);
            for (const auto &table : (*p)->interface_tables)
                visit(table);
        } else if (const auto *p = std::get_if<std::shared_ptr<const LslInterfaceTable>>(&value); p && *p) {
            if (!seen.emplace(p->get(), true).second)
                return;
            r.tables.emplace_back(*p);
            for (const auto &method : (*p)->methods)
                if (method && seen.emplace(method.get(), true).second) {
                    r.delegates.emplace_back(method);
                    if (method->target)
                        visit(method->target);
                }
        } else if (const auto *p = std::get_if<std::shared_ptr<const LslFixedArray>>(&value); p && *p) {
            if (!seen.emplace(p->get(), true).second)
                return;
            if (const auto *cells = std::get_if<std::vector<LslValue>>(&(*p)->cells))
                for (const auto &v : *cells)
                    visit(v);
        }
    };
    visit(root);
}

LslValue make_lsl_fixed_array(LslFixedArrayKind kind, std::size_t length) {
    auto array = std::make_shared<LslFixedArray>();
    array->kind = kind;
    switch (kind) {
    case LslFixedArrayKind::Character:
        array->cells = std::vector<char16_t>(length);
        break;
    case LslFixedArrayKind::Float:
        array->cells = std::vector<double>(length);
        break;
    case LslFixedArrayKind::Integer:
        array->cells = std::vector<std::int32_t>(length);
        break;
    case LslFixedArrayKind::Object:
        array->cells = std::vector<LslValue>(length, LslNullObject{});
        break;
    default:
        throw std::invalid_argument("Invalid fixed array kind");
    }
    auto &r = registry();
    std::lock_guard lock(r.mutex);
    r.arrays.emplace_back(array);
    return std::shared_ptr<const LslFixedArray>(array);
}

std::size_t lsl_fixed_array_size(const std::shared_ptr<const LslFixedArray> &array) {
    if (!array)
        throw std::invalid_argument("Null fixed array carrier");
    if (static_cast<std::size_t>(array->kind) != array->cells.index())
        throw std::invalid_argument("Fixed array kind/storage mismatch");
    return std::visit([](const auto &cells) { return cells.size(); }, array->cells);
}

LslValue lsl_fixed_array_get(const std::shared_ptr<const LslFixedArray> &array, std::size_t index) {
    auto &r = registry();
    std::lock_guard lock(r.mutex);
    if (!array)
        throw std::invalid_argument("Null fixed array carrier");
    return std::visit(
        [&](const auto &cells) -> LslValue {
            using Cell = typename std::decay_t<decltype(cells)>::value_type;
            if constexpr (std::is_same_v<Cell, char16_t>)
                return LslCharacter{cells.at(index)};
            else
                return cells.at(index);
        },
        array->cells);
}

void lsl_fixed_array_set(const std::shared_ptr<const LslFixedArray> &array, std::size_t index, const LslValue &value) {
    auto &r = registry();
    std::lock_guard lock(r.mutex);
    if (!array)
        throw std::invalid_argument("Null fixed array carrier");
    switch (array->kind) {
    case LslFixedArrayKind::Character:
        std::get<std::vector<char16_t>>(array->cells).at(index) =
            static_cast<char16_t>(std::get<LslCharacter>(value).value);
        break;
    case LslFixedArrayKind::Float:
        std::get<std::vector<double>>(array->cells).at(index) = std::get<double>(value);
        break;
    case LslFixedArrayKind::Integer:
        std::get<std::vector<std::int32_t>>(array->cells).at(index) = std::get<std::int32_t>(value);
        break;
    case LslFixedArrayKind::Object:
        register_lsl_associative_graph(value);
        std::get<std::vector<LslValue>>(array->cells).at(index) = value;
        break;
    }
}

void collect_lsl_fixed_arrays() noexcept {
    try {
        auto &r = registry();
        std::lock_guard lock(r.mutex);

        struct Node {
            std::shared_ptr<const LslFixedArray> array;
            std::shared_ptr<const LslList> list;
            std::shared_ptr<const LslScriptClass> instance;
            std::shared_ptr<const LslInterfaceTable> table;
            std::shared_ptr<const LslInterfaceDelegate> delegate;
            std::shared_ptr<const LslScriptDelegate> script_delegate;
            std::shared_ptr<const LslScriptInstanceTarget> script_instance;
            std::unique_ptr<LslScriptInstanceGraphLease> script_lease;
            bool busy_script_instance = false;
            std::shared_ptr<const LslAssociativeArray> associative;
            std::shared_ptr<const LslObjectBox> box;
            std::shared_ptr<const LslAssociativeKey> key;
            std::vector<std::size_t> edges;
            std::size_t incoming = 0;
            bool live = false;

            long count() const {
                if (array)
                    return array.use_count();
                if (list)
                    return list.use_count();
                if (instance)
                    return instance.use_count();
                if (table)
                    return table.use_count();
                if (delegate)
                    return delegate.use_count();
                if (script_delegate)
                    return script_delegate.use_count();
                if (script_instance)
                    return script_instance.use_count();
                if (associative)
                    return associative.use_count();
                if (box)
                    return box.use_count();
                return key.use_count();
            }
        };

        std::vector<Node> nodes;
        std::unordered_map<const void *, std::size_t> indices;
        auto add = [&](const auto &ptr) {
            auto [entry, inserted] = indices.emplace(ptr.get(), nodes.size());
            if (inserted) {
                Node node;
                using T = typename std::decay_t<decltype(ptr)>::element_type;
                if constexpr (std::is_same_v<T, const LslFixedArray>)
                    node.array = ptr;
                else if constexpr (std::is_same_v<T, const LslList>)
                    node.list = ptr;
                else if constexpr (std::is_same_v<T, const LslScriptClass>)
                    node.instance = ptr;
                else if constexpr (std::is_same_v<T, const LslInterfaceTable>)
                    node.table = ptr;
                else if constexpr (std::is_same_v<T, const LslInterfaceDelegate>)
                    node.delegate = ptr;
                else if constexpr (std::is_same_v<T, const LslScriptDelegate>)
                    node.script_delegate = ptr;
                else if constexpr (std::is_same_v<T, const LslScriptInstanceTarget>)
                    node.script_instance = ptr;
                else if constexpr (std::is_same_v<T, const LslAssociativeArray>)
                    node.associative = ptr;
                else if constexpr (std::is_same_v<T, const LslObjectBox>)
                    node.box = ptr;
                else
                    node.key = ptr;
                nodes.push_back(std::move(node));
            }
            return entry->second;
        };
        auto roots = [&](auto &registry) {
            auto retained = registry.begin();
            for (auto it = registry.begin(); it != registry.end(); ++it)
                if (auto p = it->lock()) {
                    add(p);
                    if (retained != it)
                        *retained = std::move(*it);
                    ++retained;
                }
            registry.erase(retained, registry.end());
        };
        roots(r.arrays);
        roots(r.classes);
        roots(r.tables);
        roots(r.delegates);
        roots(r.script_delegates);
        roots(r.script_instances);
        roots(r.associative);
        roots(r.lists);
        roots(r.boxes);
        roots(r.keys);
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            auto edge = [&](const auto &ptr) {
                if (ptr) {
                    const auto target = add(ptr);
                    nodes[i].edges.push_back(target);
                    ++nodes[target].incoming;
                }
            };
            auto trace = [&](const LslValue &value) {
                if (const auto *p = std::get_if<std::shared_ptr<const LslFixedArray>>(&value))
                    edge(*p);
                else if (const auto *p = std::get_if<std::shared_ptr<const LslList>>(&value))
                    edge(*p);
                else if (const auto *p = std::get_if<std::shared_ptr<const LslScriptClass>>(&value))
                    edge(*p);
                else if (const auto *p = std::get_if<std::shared_ptr<const LslInterfaceTable>>(&value))
                    edge(*p);
                else if (const auto *p = std::get_if<std::shared_ptr<const LslScriptDelegate>>(&value))
                    edge(*p);
                else if (const auto *p = std::get_if<std::shared_ptr<const LslAssociativeArray>>(&value))
                    edge(*p);
                else if (const auto *p = std::get_if<std::shared_ptr<const LslObjectBox>>(&value))
                    edge(*p);
            };
            // Only stable carrier addresses are retained across add()/vector growth.
            if (const auto *p = nodes[i].array.get()) {
                if (const auto *cells = std::get_if<std::vector<LslValue>>(&p->cells))
                    for (const auto &v : *cells)
                        trace(v);
            } else if (const auto *p = nodes[i].list.get())
                for (const auto &v : p->items)
                    trace(v);
            else if (const auto *p = nodes[i].instance.get()) {
                for (const auto &lane : p->instance_arrays)
                    for (const auto &v : lane)
                        trace(v);
                for (const auto &table : p->interface_tables)
                    edge(table);
            } else if (const auto *p = nodes[i].table.get()) {
                for (const auto &method : p->methods)
                    edge(method);
            } else if (const auto *p = nodes[i].delegate.get())
                edge(p->target);
            else if (const auto *p = nodes[i].script_delegate.get())
                edge(p->target);
            else if (const auto *p = nodes[i].script_instance.get()) {
                auto lease = p->try_acquire_graph_lease();
                if (lease) {
                    p->trace_script_values(trace);
                    nodes[i].script_lease = std::move(lease);
                } else
                    nodes[i].busy_script_instance = true;
            } else if (const auto *p = nodes[i].associative.get())
                for (const auto &entry : p->entries) {
                    edge(entry.key);
                    trace(entry.value);
                }
            else if (const auto *p = nodes[i].box.get())
                trace(p->value);
            else if (const auto *p = nodes[i].key.get()) {
                trace(p->original);
                for (const auto &child : p->children)
                    edge(child);
            }
        }
        std::vector<std::size_t> pending;
        for (std::size_t i = 0; i < nodes.size(); ++i)
            if (nodes[i].busy_script_instance || nodes[i].count() > static_cast<long>(nodes[i].incoming + 1)) {
                nodes[i].live = true;
                pending.push_back(i);
            }
        while (!pending.empty()) {
            const auto i = pending.back();
            pending.pop_back();
            for (const auto target : nodes[i].edges)
                if (!nodes[target].live) {
                    nodes[target].live = true;
                    pending.push_back(target);
                }
        }
        for (auto &node : nodes)
            if (!node.live) {
                if (node.array) {
                    if (auto *cells = std::get_if<std::vector<LslValue>>(&node.array->cells))
                        cells->clear();
                } else if (node.list)
                    node.list->items.clear();
                else if (node.instance) {
                    for (auto &lane : node.instance->instance_arrays)
                        lane.clear();
                    node.instance->interface_tables.clear();
                } else if (node.table)
                    node.table->methods.clear();
                else if (node.delegate)
                    node.delegate->target.reset();
                else if (node.script_delegate)
                    node.script_delegate->target.reset();
                else if (node.script_instance)
                    node.script_instance->clear_script_values();
                else if (node.associative) {
                    node.associative->entries.clear();
                    node.associative->tree_nodes.clear();
                    node.associative->tree_root = LslAssociativeTreeNode::none;
                } else if (node.box)
                    node.box->value = LslNullObject{};
                else if (node.key) {
                    node.key->original = LslNullObject{};
                    node.key->children.clear();
                }
            }
    } catch (...) { /* Allocation failure conservatively retains the graph. */
    }
}
} // namespace opensim::script
