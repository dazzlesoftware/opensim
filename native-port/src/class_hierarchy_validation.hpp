// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#pragma once
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/script/yengine_class_context.hpp"
#include <algorithm>
#include <map>
#include <set>

namespace opensim::script::class_hierarchy_detail {
inline bool same_binding(const LslScriptClassVirtualBinding &a, const LslScriptClassVirtualBinding &b) {
    return a.declaring_type == b.declaring_type && a.source_method == b.source_method &&
           a.delegate_signature == b.delegate_signature;
}

inline bool empty_binding(const LslScriptClassVirtualBinding &binding) {
    return binding.declaring_type.empty() && binding.source_method.empty() && binding.native_function.empty() &&
           binding.delegate_signature.empty();
}

inline const YEngineOrdinaryAbstractVirtualDeclaration *
abstract_declaration(const YEngineAbstractVirtualDeclarations &declarations, std::int32_t owner, std::size_t slot) {
    const auto found = declarations.find(owner);
    if (found == declarations.end())
        return nullptr;
    const YEngineOrdinaryAbstractVirtualDeclaration *result = nullptr;
    for (const auto &declaration : found->second)
        if (declaration.slot == slot) {
            if (result)
                return nullptr;
            result = &declaration;
        }
    return result;
}

inline bool
valid_abstract_context(const std::map<std::int32_t, std::shared_ptr<const LslScriptClassDescriptor>> &classes,
                       const YEngineAbstractVirtualDeclarations &declarations) {
    std::map<std::string, std::int32_t> owners;
    for (const auto &[index, descriptor] : classes)
        if (index < 0 || !descriptor || !owners.emplace(descriptor->canonical_name, index).second)
            return false;
    for (const auto &[index, entries] : declarations) {
        const auto owner = classes.find(index);
        if (owner == classes.end() || entries.empty() || owner->second->array_rank)
            return false;
        std::set<std::size_t> slots;
        std::set<std::string> methods;
        for (const auto &entry : entries) {
            const auto &descriptor = *owner->second;
            if (entry.slot >= descriptor.virtual_slots.size() || !slots.insert(entry.slot).second ||
                !methods.insert(entry.source_method).second || entry.source_method.empty() ||
                entry.delegate_signature.empty() || !empty_binding(descriptor.virtual_slots[entry.slot]))
                return false;
            auto probe = descriptor;
            probe.virtual_slots[entry.slot] = {
                descriptor.canonical_name, entry.source_method, {}, entry.delegate_signature};
            if (!valid_lsl_script_class_hierarchy(probe))
                return false;
            const auto method = entry.source_method.find('('), delegate = entry.delegate_signature.find('(');
            if (method == std::string::npos || delegate == std::string::npos ||
                entry.source_method.substr(method) != entry.delegate_signature.substr(delegate))
                return false;
        }
    }
    // Every null effective slot needs source authority in this class or its
    // nearest still-abstract ancestor. Do not jump over a concrete override.
    for (const auto &[index, descriptor] : classes)
        for (std::size_t slot = 0; slot < descriptor->virtual_slots.size(); ++slot) {
            if (!empty_binding(descriptor->virtual_slots[slot]))
                continue;
            bool matched = abstract_declaration(declarations, index, slot) != nullptr;
            for (const auto &base : descriptor->base_types) {
                if (matched)
                    break;
                const auto key = owners.find(base.canonical_name);
                if (key == owners.end())
                    return false;
                const auto &parent = *classes.at(key->second);
                if (slot >= parent.virtual_slots.size() || !empty_binding(parent.virtual_slots[slot]))
                    return false;
                matched = abstract_declaration(declarations, key->second, slot) != nullptr;
            }
            if (!matched)
                return false;
        }
    return true;
}

// The map keys may be original YObjectCode indices, while descriptors contain
// source-compiled native indices. Resolve names first, then check native links.
inline bool valid_context(const std::map<std::int32_t, std::shared_ptr<const LslScriptClassDescriptor>> &classes) {
    const bool hierarchy = std::ranges::any_of(classes, [](const auto &entry) {
        return entry.second && (!entry.second->base_types.empty() || !entry.second->virtual_slots.empty());
    });
    if (!hierarchy)
        return true; // Preserve old generated/plain-class admission paths.
    std::map<std::string, std::shared_ptr<const LslScriptClassDescriptor>> names;
    for (const auto &[index, descriptor] : classes)
        if (!descriptor || !valid_lsl_script_class_hierarchy(*descriptor) ||
            !names.emplace(descriptor->canonical_name, descriptor).second)
            return false;
    for (const auto &[index, descriptor] : classes) {
        const auto &lineage = descriptor->base_types;
        for (std::size_t i = 0; i < lineage.size(); ++i) {
            const auto parent = names.find(lineage[i].canonical_name);
            if (parent == names.end() || parent->second->class_index != lineage[i].class_index ||
                parent->second->source_hash != descriptor->source_hash ||
                parent->second->instance_sizes != descriptor->instance_sizes ||
                parent->second->base_types.size() != lineage.size() - i - 1 ||
                !std::equal(lineage.begin() + i + 1, lineage.end(), parent->second->base_types.begin()))
                return false;
        }
        for (std::size_t slot = 0; slot < descriptor->virtual_slots.size(); ++slot) {
            const auto &binding = descriptor->virtual_slots[slot];
            if (binding.declaring_type.empty())
                continue;
            const auto owner = names.find(binding.declaring_type);
            if (owner == names.end() || owner->second->source_hash != descriptor->source_hash ||
                slot >= owner->second->virtual_slots.size() ||
                !same_binding(binding, owner->second->virtual_slots[slot]))
                return false;
        }
    }
    return true;
}
} // namespace opensim::script::class_hierarchy_detail
