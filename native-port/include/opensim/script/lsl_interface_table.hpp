// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#pragma once
#include "opensim/script/lsl_script_class.hpp"
#include <string_view>

namespace opensim::script {
// Inert source-qualified bindings, never host CLR/native function pointers.
// Distinct nodes can compare equal by method/signature/target. External original
// migration deduplicates such equal delegates but preserves table identities.
struct LslInterfaceDelegate {
    std::string source_method, delegate_signature, native_function;
    mutable std::shared_ptr<const LslScriptClass> target;
    bool marker_interface_dummy = false;
};

struct LslInterfaceTable {
    // Optional known cache origin; CLR Delegate[] has no nominal interface tag.
    std::shared_ptr<const LslScriptClassDescriptor> descriptor;
    mutable std::vector<std::shared_ptr<const LslInterfaceDelegate>> methods;
    mutable std::optional<std::uint32_t> identity_hash;
};

std::shared_ptr<const LslInterfaceDelegate> make_lsl_interface_delegate(std::string source_method,
                                                                        std::string delegate_signature,
                                                                        std::string native_function,
                                                                        std::shared_ptr<const LslScriptClass> target);
std::shared_ptr<const LslInterfaceDelegate>
make_lsl_interface_marker_delegate(std::shared_ptr<const LslScriptClass> target);
std::shared_ptr<const LslInterfaceTable>
make_lsl_interface_table(std::shared_ptr<const LslScriptClassDescriptor> optional_origin,
                         std::vector<std::shared_ptr<const LslInterfaceDelegate>> methods);
bool same_lsl_interface_delegate(const LslInterfaceDelegate &, const LslInterfaceDelegate &);
// Admission/CLR method binding only. Actual Invoke delegate type identity stays exact.
bool lsl_interface_implementation_signature_compatible(std::string_view implementing, std::string_view declared);
bool valid_lsl_interface_delegate(const LslInterfaceDelegate &);
bool valid_lsl_interface_table_storage(const LslInterfaceTable &);
bool valid_lsl_script_class_interface_cache(const LslScriptClass &);
void initialize_lsl_script_class_interfaces(const std::shared_ptr<const LslScriptClass> &);
std::shared_ptr<const LslInterfaceTable>
lsl_script_class_cached_interface(const std::shared_ptr<const LslScriptClass> &, std::size_t cache_slot);
std::shared_ptr<const LslInterfaceTable> lsl_script_class_named_interface(const std::shared_ptr<const LslScriptClass> &,
                                                                          std::string_view interface_name);
// Original casts unwrap delegate0.Target; other slots may target other classes.
std::shared_ptr<const LslScriptClass> lsl_interface_table_target(const std::shared_ptr<const LslInterfaceTable> &);
std::int32_t lsl_interface_table_object_size(const std::shared_ptr<const LslInterfaceTable> &);
[[noreturn]] void lsl_interface_table_list_size(const std::shared_ptr<const LslInterfaceTable> &);

void register_lsl_interface_table(const std::shared_ptr<const LslInterfaceTable> &);
void register_lsl_interface_delegate(const std::shared_ptr<const LslInterfaceDelegate> &);
} // namespace opensim::script
