// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "opensim/script/lsl_script_delegate.hpp"
#include <stdexcept>

namespace opensim::script {
namespace {
bool text(std::string_view value) {
    return !value.empty() && value.find('\0') == std::string_view::npos;
}

bool signature(std::string_view value) {
    return text(value) && value.find('(') != std::string_view::npos && value.back() == ')';
}
} // namespace

bool valid_lsl_script_delegate(const LslScriptDelegate &value) {
    return signature(value.source_method) && text(value.delegate_type_name) && signature(value.delegate_signature) &&
           text(value.program_hash) &&
           (value.receiving_instance ? !value.target && value.native_function.empty()
                                     : value.target && value.target->script_source_hash() == value.program_hash);
}

std::shared_ptr<const LslScriptDelegate>
make_lsl_script_delegate(std::string source_method, std::string delegate_type_name, std::string delegate_signature,
                         std::string native_function, std::string program_hash,
                         std::shared_ptr<const LslScriptInstanceTarget> target) {
    auto result = std::make_shared<const LslScriptDelegate>(
        LslScriptDelegate{std::move(source_method), std::move(delegate_type_name), std::move(delegate_signature),
                          std::move(native_function), std::move(program_hash), std::move(target)});
    if (!valid_lsl_script_delegate(*result))
        throw std::invalid_argument("Invalid script-instance delegate storage");
    register_lsl_script_delegate(result);
    return result;
}

std::shared_ptr<const LslScriptDelegate> make_lsl_receiving_script_delegate(std::string source_method,
                                                                            std::string delegate_type_name,
                                                                            std::string delegate_signature,
                                                                            std::string program_hash) {
    auto result = std::make_shared<const LslScriptDelegate>(LslScriptDelegate{std::move(source_method),
                                                                              std::move(delegate_type_name),
                                                                              std::move(delegate_signature),
                                                                              {},
                                                                              std::move(program_hash),
                                                                              {},
                                                                              true});
    if (!valid_lsl_script_delegate(*result))
        throw std::invalid_argument("Invalid receiving-instance delegate storage");
    register_lsl_script_delegate(result);
    return result;
}

bool same_lsl_script_delegate(const LslScriptDelegate &a, const LslScriptDelegate &b) {
    if (!valid_lsl_script_delegate(a) || !valid_lsl_script_delegate(b) || a.receiving_instance || b.receiving_instance)
        throw std::invalid_argument("Unbound script delegate equality");
    return a.source_method == b.source_method && a.delegate_signature == b.delegate_signature &&
           a.program_hash == b.program_hash && a.receiving_instance == b.receiving_instance && a.target == b.target;
}

std::int32_t lsl_script_delegate_object_size(const std::shared_ptr<const LslScriptDelegate> &value) {
    return value ? 8 : 0; // Original XMRHeapTracker.HT_DELE; do not traverse the VM.
}

[[noreturn]] void lsl_script_delegate_list_size(const std::shared_ptr<const LslScriptDelegate> &value) {
    if (!value)
        throw std::runtime_error("Exception: null entry in List.Size");
    throw std::runtime_error("Exception: Unknown type in List.Size: " + value->delegate_signature);
}
} // namespace opensim::script
