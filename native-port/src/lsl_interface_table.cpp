// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "opensim/script/lsl_interface_table.hpp"
#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>

namespace opensim::script {
namespace {
constexpr std::string_view marker_method = "XMRSDTypeClObj.MarkerInterfaceDummy";
constexpr std::string_view marker_type = "OpenSim.Region.ScriptEngine.Yengine.XMRSDTypeClObj+MarkerInterfaceDummy";

std::optional<std::string> parameter_key(std::string_view signature) {
    const auto open = signature.find('(');
    if (open == std::string_view::npos || !open || !signature.ends_with(')'))
        return {};
    signature = signature.substr(open + 1, signature.size() - open - 2);
    std::string result, parameter;
    int arrays = 0, nested = 0;
    const auto append = [&] {
        result += parameter == "key" ? "string" : parameter;
        parameter.clear();
    };
    for (const auto character : signature) {
        if (character == '[')
            ++arrays;
        else if (character == ']') {
            if (--arrays < 0)
                return {};
        } else if (character == '(')
            ++nested;
        else if (character == ')') {
            if (--nested < 0)
                return {};
        }
        if (character == ',' && !arrays && !nested) {
            if (parameter.empty())
                return {};
            append();
            result += ',';
        } else
            parameter += character;
    }
    if (arrays || nested)
        return {};
    if (!signature.empty() && parameter.empty())
        return {};
    append();
    return result;
}

bool compatible_parameters(std::string_view a, std::string_view b) {
    const auto left = parameter_key(a), right = parameter_key(b);
    return left && right && *left == *right;
}

bool signature(std::string_view method, std::string_view delegate) {
    const auto a = method.find('('), b = delegate.find('(');
    return a != std::string_view::npos && a > 0 && b != std::string_view::npos && b > 0 && method.ends_with(')') &&
           delegate.ends_with(')') && method.substr(a) == delegate.substr(b);
}

bool interface_descriptor(const LslScriptClassDescriptor &value) {
    if (!value.is_interface || value.source_hash.empty() || value.class_index < 0 || value.canonical_name.empty() ||
        value.array_rank || !value.element_type.empty() || !value.base_types.empty() || !value.virtual_slots.empty() ||
        !value.interface_implementations.empty() ||
        std::ranges::any_of(value.instance_sizes, [](auto size) { return size != 0; }))
        return false;
    std::set<std::string> methods;
    for (const auto &method : value.interface_methods)
        if (!method.source_method.starts_with(value.canonical_name + ".") ||
            method.source_method.find('(') <= value.canonical_name.size() + 1 ||
            !signature(method.source_method, method.delegate_signature) || !methods.insert(method.source_method).second)
            return false;
    return true;
}

LslScriptClassVirtualBinding effective_binding(const LslScriptClassDescriptor &owner,
                                               const LslScriptClassInterfaceBinding &declared) {
    if (declared.virtual_slot < 0)
        return {{}, declared.source_method, declared.native_function, declared.delegate_signature};
    auto effective = owner.virtual_slots.at(static_cast<std::size_t>(declared.virtual_slot));
    // Original iDynMeths follows the virtual slot, but iMethTypes remains the
    // declared mapping's delegate type (MMRScriptReduce.cs4929-4931).
    effective.delegate_signature = declared.delegate_signature;
    return effective;
}
} // namespace

bool lsl_interface_implementation_signature_compatible(std::string_view implementing, std::string_view declared) {
    const auto a = implementing.find('('), b = declared.find('(');
    return a != std::string_view::npos && b != std::string_view::npos &&
           implementing.substr(0, a) == declared.substr(0, b) && compatible_parameters(implementing, declared);
}

bool valid_lsl_script_class_interfaces(const LslScriptClassDescriptor &descriptor) {
    if (descriptor.is_interface)
        return interface_descriptor(descriptor);
    if (!descriptor.interface_methods.empty() ||
        (descriptor.array_rank && !descriptor.interface_implementations.empty()))
        return false;
    std::set<std::string> owners{descriptor.canonical_name};
    for (const auto &base : descriptor.base_types)
        owners.insert(base.canonical_name);
    for (const auto &implementation : descriptor.interface_implementations) {
        if (!implementation.interface_type || !interface_descriptor(*implementation.interface_type) ||
            implementation.interface_type->source_hash != descriptor.source_hash ||
            implementation.methods.size() != implementation.interface_type->interface_methods.size())
            return false;
        for (std::size_t i = 0; i < implementation.methods.size(); ++i) {
            const auto &binding = implementation.methods[i];
            if (binding.virtual_slot < -1 ||
                !std::ranges::any_of(
                    owners,
                    [&](const auto &owner) {
                        return binding.source_method.starts_with(owner + ".") &&
                               binding.source_method.find('(') > owner.size() + 1;
                    }) ||
                !signature(binding.source_method, binding.delegate_signature) ||
                !lsl_interface_implementation_signature_compatible(
                    binding.delegate_signature, implementation.interface_type->interface_methods[i].delegate_signature))
                return false;
            if (binding.virtual_slot >= 0) {
                const auto slot = static_cast<std::size_t>(binding.virtual_slot);
                if (slot >= descriptor.virtual_slots.size())
                    return false;
                const auto &effective = descriptor.virtual_slots[slot];
                if (!effective.delegate_signature.empty() &&
                    !lsl_interface_implementation_signature_compatible(effective.delegate_signature,
                                                                       binding.delegate_signature))
                    return false;
            }
        }
    }
    return true;
}

bool same_lsl_script_class_interfaces(const LslScriptClassDescriptor &a, const LslScriptClassDescriptor &b) {
    if (a.is_interface != b.is_interface || a.interface_methods != b.interface_methods ||
        a.interface_implementations.size() != b.interface_implementations.size())
        return false;
    for (std::size_t i = 0; i < a.interface_implementations.size(); ++i) {
        const auto &left = a.interface_implementations[i], &right = b.interface_implementations[i];
        if (!left.interface_type || !right.interface_type ||
            left.interface_type->source_hash != right.interface_type->source_hash ||
            left.interface_type->canonical_name != right.interface_type->canonical_name ||
            left.interface_type->is_interface != right.interface_type->is_interface ||
            left.interface_type->interface_methods != right.interface_type->interface_methods ||
            left.methods.size() != right.methods.size())
            return false;
        for (std::size_t slot = 0; slot < left.methods.size(); ++slot) {
            const auto &x = left.methods[slot], &y = right.methods[slot];
            if (x.virtual_slot != y.virtual_slot || x.source_method != y.source_method ||
                x.delegate_signature != y.delegate_signature)
                return false;
        }
    }
    return true;
}

bool valid_lsl_interface_delegate(const LslInterfaceDelegate &value) {
    if (value.marker_interface_dummy)
        return value.target && value.target->descriptor && !value.target->descriptor->is_interface &&
               !value.target->descriptor->source_hash.empty() && !value.target->descriptor->canonical_name.empty() &&
               valid_lsl_script_class_hierarchy(*value.target->descriptor) && value.source_method == marker_method &&
               value.delegate_signature == marker_type && value.native_function.empty() &&
               std::ranges::any_of(value.target->descriptor->interface_implementations,
                                   [](const auto &implementation) { return implementation.methods.empty(); });
    const auto bracket = value.source_method.find('(');
    const auto separator = value.source_method.rfind('.', bracket);
    return value.target && value.target->descriptor && !value.target->descriptor->is_interface &&
           !value.target->descriptor->source_hash.empty() && !value.target->descriptor->canonical_name.empty() &&
           valid_lsl_script_class_hierarchy(*value.target->descriptor) && separator != std::string::npos &&
           bracket > separator + 1 && compatible_parameters(value.source_method, value.delegate_signature);
}

bool same_lsl_interface_delegate(const LslInterfaceDelegate &a, const LslInterfaceDelegate &b) {
    return a.marker_interface_dummy == b.marker_interface_dummy && a.source_method == b.source_method &&
           a.delegate_signature == b.delegate_signature && a.target == b.target;
}

bool valid_lsl_interface_table_storage(const LslInterfaceTable &table) {
    if (table.descriptor && !interface_descriptor(*table.descriptor))
        return false;
    return std::ranges::all_of(table.methods,
                               [](const auto &method) { return !method || valid_lsl_interface_delegate(*method); });
}

std::shared_ptr<const LslInterfaceDelegate> make_lsl_interface_delegate(std::string source_method,
                                                                        std::string delegate_signature,
                                                                        std::string native_function,
                                                                        std::shared_ptr<const LslScriptClass> target) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    auto value = std::make_shared<LslInterfaceDelegate>();
    value->source_method = std::move(source_method);
    value->delegate_signature = std::move(delegate_signature);
    value->native_function = std::move(native_function);
    value->target = std::move(target);
    if (!valid_lsl_interface_delegate(*value))
        throw std::invalid_argument("Invalid interface delegate binding");
    register_lsl_interface_delegate(value);
    return value;
}

std::shared_ptr<const LslInterfaceDelegate>
make_lsl_interface_marker_delegate(std::shared_ptr<const LslScriptClass> target) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    auto value = std::make_shared<LslInterfaceDelegate>();
    value->source_method = marker_method;
    value->delegate_signature = marker_type;
    value->target = std::move(target);
    value->marker_interface_dummy = true;
    if (!valid_lsl_interface_delegate(*value))
        throw std::invalid_argument("Invalid marker interface target");
    register_lsl_interface_delegate(value);
    return value;
}

std::shared_ptr<const LslInterfaceTable>
make_lsl_interface_table(std::shared_ptr<const LslScriptClassDescriptor> origin,
                         std::vector<std::shared_ptr<const LslInterfaceDelegate>> methods) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    auto value = std::make_shared<LslInterfaceTable>();
    value->descriptor = std::move(origin);
    value->methods = std::move(methods);
    if (!valid_lsl_interface_table_storage(*value))
        throw std::invalid_argument("Invalid interface table");
    register_lsl_interface_table(value);
    return value;
}

void initialize_lsl_script_class_interfaces(const std::shared_ptr<const LslScriptClass> &instance) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    if (!instance || !instance->descriptor || instance->descriptor->is_interface ||
        !valid_lsl_script_class_interfaces(*instance->descriptor) || !instance->interface_tables.empty())
        throw std::invalid_argument("Invalid interface cache initialization");
    std::vector<std::shared_ptr<const LslInterfaceTable>> tables;
    std::shared_ptr<const LslInterfaceTable> marker;
    for (const auto &implementation : instance->descriptor->interface_implementations) {
        if (implementation.methods.empty()) {
            if (!marker)
                marker = make_lsl_interface_table({}, {make_lsl_interface_marker_delegate(instance)});
            tables.push_back(marker);
            continue;
        }
        std::vector<std::shared_ptr<const LslInterfaceDelegate>> methods;
        for (const auto &declared : implementation.methods) {
            const auto effective = effective_binding(*instance->descriptor, declared);
            if (effective.source_method.empty())
                methods.push_back({});
            else
                methods.push_back(make_lsl_interface_delegate(effective.source_method, effective.delegate_signature,
                                                              effective.native_function, instance));
        }
        tables.push_back(make_lsl_interface_table(implementation.interface_type, std::move(methods)));
    }
    instance->interface_tables = std::move(tables);
}

bool valid_lsl_script_class_interface_cache(const LslScriptClass &instance) {
    if (!instance.descriptor || instance.descriptor->is_interface ||
        !valid_lsl_script_class_interfaces(*instance.descriptor) ||
        instance.interface_tables.size() != instance.descriptor->interface_implementations.size())
        return false;
    std::set<const LslInterfaceTable *> distinct;
    const LslInterfaceTable *marker = nullptr;
    for (std::size_t i = 0; i < instance.interface_tables.size(); ++i) {
        const auto &table = instance.interface_tables[i];
        const auto &implementation = instance.descriptor->interface_implementations[i];
        if (implementation.methods.empty()) {
            if (!table || !valid_lsl_interface_table_storage(*table) || table->methods.size() != 1 ||
                !table->methods[0] || !table->methods[0]->marker_interface_dummy ||
                table->methods[0]->target.get() != &instance || (marker && marker != table.get()))
                return false;
            marker = table.get();
            continue;
        }
        if (!table || !valid_lsl_interface_table_storage(*table) || !distinct.insert(table.get()).second ||
            !table->descriptor || table->descriptor->class_index != implementation.interface_type->class_index ||
            !same_lsl_script_class_type(*table->descriptor, *implementation.interface_type) ||
            table->methods.size() != implementation.methods.size())
            return false;
        for (std::size_t slot = 0; slot < table->methods.size(); ++slot) {
            const auto expected = effective_binding(*instance.descriptor, implementation.methods[slot]);
            const auto &method = table->methods[slot];
            if (expected.source_method.empty()) {
                if (method)
                    return false;
            } else if (!method || method->target.get() != &instance ||
                       method->source_method != expected.source_method ||
                       method->delegate_signature != expected.delegate_signature ||
                       method->native_function != expected.native_function)
                return false;
        }
    }
    return true;
}

std::shared_ptr<const LslInterfaceTable>
lsl_script_class_cached_interface(const std::shared_ptr<const LslScriptClass> &instance, std::size_t slot) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    if (!instance)
        throw std::runtime_error("NullReferenceException: Object reference not set to an instance of an object.");
    if (!valid_lsl_script_class_interface_cache(*instance) || slot >= instance->interface_tables.size())
        throw std::invalid_argument("Invalid interface cache slot");
    return instance->interface_tables[slot];
}

std::shared_ptr<const LslInterfaceTable>
lsl_script_class_named_interface(const std::shared_ptr<const LslScriptClass> &instance, std::string_view name) {
    if (!instance)
        throw std::runtime_error("NullReferenceException: Object reference not set to an instance of an object.");
    if (!instance->descriptor)
        throw std::invalid_argument("Missing interface target class");
    for (std::size_t i = instance->descriptor->interface_implementations.size(); i > 0; --i)
        if (instance->descriptor->interface_implementations[i - 1].interface_type->canonical_name == name)
            return lsl_script_class_cached_interface(instance, i - 1);
    throw std::runtime_error("Collections.Generic.KeyNotFoundException: The given key '" + std::string(name) +
                             "' was not present in the dictionary.");
}

std::shared_ptr<const LslScriptClass>
lsl_interface_table_target(const std::shared_ptr<const LslInterfaceTable> &table) {
    if (!table || (!table->methods.empty() && !table->methods[0]))
        throw std::runtime_error("NullReferenceException: Object reference not set to an instance of an object.");
    if (table->methods.empty())
        throw std::runtime_error("IndexOutOfRangeException: Index was outside the bounds of the array.");
    return table->methods[0]->target;
}

std::int32_t lsl_interface_table_object_size(const std::shared_ptr<const LslInterfaceTable> &table) {
    if (!table)
        return 0;
    const auto count = std::ranges::count_if(table->methods, [](const auto &method) { return bool(method); });
    if (count > std::numeric_limits<std::int32_t>::max() / 8)
        throw std::length_error("Interface table size exceeds Int32");
    return static_cast<std::int32_t>(count) * 8;
}

[[noreturn]] void lsl_interface_table_list_size(const std::shared_ptr<const LslInterfaceTable> &) {
    throw std::runtime_error("Exception: Unknown type in List.Size: System.Delegate[]");
}
} // namespace opensim::script
