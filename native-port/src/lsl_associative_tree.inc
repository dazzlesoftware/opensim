// Relevant top-down red-black operations adapted from .NET runtime v8.0.34
// SortedSet<T>, Copyright (c) .NET Foundation and Contributors. MIT license.
// See third_party/dotnet-runtime-SortedSet-LICENSE.txt and
// third_party/dotnet-runtime-SortedSet-NOTICE.md for retained attribution.
// Included inside the carrier's private namespace.
class AssociativeTree {
    const LslAssociativeArray &a;
    using Node = LslAssociativeTreeNode;
    static constexpr auto nil = Node::none;

    Node &n(std::size_t i) {
        return a.tree_nodes.at(i);
    }

    const Node &n(std::size_t i) const {
        return a.tree_nodes.at(i);
    }

    bool red(std::size_t i) const {
        return i != nil && n(i).red;
    }

    bool black(std::size_t i) const {
        return !red(i);
    }

    bool two(std::size_t i) const {
        return !red(i) && black(n(i).left) && black(n(i).right);
    }

    bool four(std::size_t i) const {
        return red(n(i).left) && red(n(i).right);
    }

    std::size_t left(std::size_t i) {
        auto child = n(i).right;
        n(i).right = n(child).left;
        n(child).left = i;
        return child;
    }

    std::size_t right(std::size_t i) {
        auto child = n(i).left;
        n(i).left = n(child).right;
        n(child).right = i;
        return child;
    }

    std::size_t left_right(std::size_t i) {
        auto child = n(i).left, grand = n(child).right;
        n(i).left = n(grand).right;
        n(grand).right = i;
        n(child).right = n(grand).left;
        n(grand).left = child;
        return grand;
    }

    std::size_t right_left(std::size_t i) {
        auto child = n(i).right, grand = n(child).left;
        n(i).right = n(grand).left;
        n(grand).left = i;
        n(child).left = n(grand).right;
        n(grand).right = child;
        return grand;
    }

    void replace(std::size_t parent, std::size_t old, std::size_t fresh) {
        if (parent == nil)
            a.tree_root = fresh;
        else if (n(parent).left == old)
            n(parent).left = fresh;
        else
            n(parent).right = fresh;
    }

    void insertion_balance(std::size_t current, std::size_t &parent, std::size_t grand, std::size_t great) {
        bool pr = n(grand).right == parent, cr = n(parent).right == current;
        std::size_t fresh;
        if (pr == cr)
            fresh = cr ? left(grand) : right(grand);
        else {
            fresh = cr ? left_right(grand) : right_left(grand);
            parent = great;
        }
        n(grand).red = true;
        n(fresh).red = false;
        replace(great, grand, fresh);
    }

    void replace_node(std::size_t match, std::size_t parentmatch, std::size_t successor, std::size_t parentsuccessor) {
        if (successor == match)
            successor = n(match).left;
        else {
            if (n(successor).right != nil)
                n(n(successor).right).red = false;
            if (parentsuccessor != match) {
                n(parentsuccessor).left = n(successor).right;
                n(successor).right = n(match).right;
            }
            n(successor).left = n(match).left;
        }
        if (successor != nil)
            n(successor).red = n(match).red;
        replace(parentmatch, match, successor);
    }

  public:
    explicit AssociativeTree(const LslAssociativeArray &array) : a(array) {}

    std::size_t find(const LslAssociativeKey &key) const {
        auto current = a.tree_root;
        while (current != nil) {
            auto order = lsl_associative_compare(key, *a.entries[current].key);
            if (!order)
                return current;
            current = order < 0 ? n(current).left : n(current).right;
        }
        return nil;
    }

    bool add(LslAssociativeEntry item) {
        if (a.tree_root == nil) {
            a.entries.push_back(std::move(item));
            a.tree_nodes.push_back({});
            a.tree_root = a.entries.size() - 1;
            return true;
        }
        auto current = a.tree_root, parent = nil, grand = nil, great = nil;
        int order = 0;
        while (current != nil) {
            order = lsl_associative_compare(*item.key, *a.entries[current].key);
            if (!order) {
                n(a.tree_root).red = false;
                return false;
            }
            if (four(current)) {
                n(current).red = true;
                n(n(current).left).red = false;
                n(n(current).right).red = false;
                if (red(parent))
                    insertion_balance(current, parent, grand, great);
            }
            great = grand;
            grand = parent;
            parent = current;
            current = order < 0 ? n(current).left : n(current).right;
        }
        auto node = a.entries.size();
        a.entries.push_back(std::move(item));
        a.tree_nodes.push_back({nil, nil, true});
        if (order > 0)
            n(parent).right = node;
        else
            n(parent).left = node;
        if (red(parent))
            insertion_balance(node, parent, grand, great);
        n(a.tree_root).red = false;
        return true;
    }

    bool remove(const LslAssociativeKey &key) {
        if (a.tree_root == nil)
            return false;
        auto current = a.tree_root, parent = nil, grand = nil, match = nil, parentmatch = nil;
        bool found = false;
        while (current != nil) {
            if (two(current)) {
                if (parent == nil)
                    n(current).red = true;
                else {
                    auto sibling = n(parent).left == current ? n(parent).right : n(parent).left;
                    if (red(sibling)) {
                        if (n(parent).right == sibling)
                            left(parent);
                        else
                            right(parent);
                        n(parent).red = true;
                        n(sibling).red = false;
                        replace(grand, parent, sibling);
                        grand = sibling;
                        if (parent == match)
                            parentmatch = sibling;
                        sibling = n(parent).left == current ? n(parent).right : n(parent).left;
                    }
                    if (two(sibling)) {
                        n(parent).red = false;
                        n(n(parent).left).red = true;
                        n(n(parent).right).red = true;
                    } else {
                        const bool currentleft = n(parent).left == current;
                        std::size_t fresh;
                        if (red(n(sibling).left)) {
                            if (currentleft)
                                fresh = right_left(parent);
                            else {
                                n(n(n(parent).left).left).red = false;
                                fresh = right(parent);
                            }
                        } else {
                            if (currentleft) {
                                n(n(n(parent).right).right).red = false;
                                fresh = left(parent);
                            } else
                                fresh = left_right(parent);
                        }
                        n(fresh).red = n(parent).red;
                        n(parent).red = false;
                        n(current).red = true;
                        replace(grand, parent, fresh);
                        if (parent == match)
                            parentmatch = fresh;
                    }
                }
            }
            const auto order = found ? -1 : lsl_associative_compare(key, *a.entries[current].key);
            if (!order) {
                found = true;
                match = current;
                parentmatch = parent;
            }
            grand = parent;
            parent = current;
            current = order < 0 ? n(current).left : n(current).right;
        }
        if (match != nil)
            replace_node(match, parentmatch, parent, grand);
        if (a.tree_root != nil)
            n(a.tree_root).red = false;
        return found;
    }

    // Compact unreachable removed nodes and rebuild the enumeration view without
    // changing links, colors, key identities, or any reference-graph payload.
    void publish() {
        std::vector<std::size_t> order, stack;
        auto current = a.tree_root;
        while (current != nil || !stack.empty()) {
            while (current != nil) {
                stack.push_back(current);
                current = n(current).left;
            }
            current = stack.back();
            stack.pop_back();
            order.push_back(current);
            current = n(current).right;
        }
        std::vector<std::size_t> remap(a.tree_nodes.size(), nil);
        for (std::size_t i = 0; i < order.size(); ++i)
            remap[order[i]] = i;
        std::vector<LslAssociativeEntry> entries;
        std::vector<Node> nodes;
        entries.reserve(order.size());
        nodes.reserve(order.size());
        for (auto old : order) {
            auto node = n(old);
            if (node.left != nil)
                node.left = remap[node.left];
            if (node.right != nil)
                node.right = remap[node.right];
            entries.push_back(a.entries[old]);
            nodes.push_back(node);
        }
        a.tree_root = a.tree_root == nil ? nil : remap[a.tree_root];
        a.entries.swap(entries);
        a.tree_nodes.swap(nodes);
    }
};

void ensure_tree(const LslAssociativeArray &a) {
    if (a.tree_nodes.size() == a.entries.size() &&
        (a.entries.empty() ? a.tree_root == LslAssociativeTreeNode::none : a.tree_root < a.tree_nodes.size()))
        return;
    LslAssociativeArray candidate;
    AssociativeTree tree(candidate);
    for (const auto &entry : a.entries)
        if (!tree.add(entry))
            throw std::invalid_argument("Duplicate associative legacy key");
    tree.publish();
    a.entries = std::move(candidate.entries);
    a.tree_nodes = std::move(candidate.tree_nodes);
    a.tree_root = candidate.tree_root;
}
