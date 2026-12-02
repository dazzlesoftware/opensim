// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#pragma once
#include "opensim/script/lsl_runtime.hpp"
#include <string_view>

namespace opensim::script {
struct LslDelegateTypeDescriptor {
    std::string source_hash, canonical_name, delegate_signature;
};

using DelegateTypeRef = std::shared_ptr<const LslDelegateTypeDescriptor>;

// A script delegate's receiver is the actual VM state, not an ordinary class
// instance or a weak lifetime token. The VM facade and exported delegates share
// ownership. The unified collector traces VM state to collect self cycles.
class LslScriptInstanceGraphLease {
  public:
    virtual ~LslScriptInstanceGraphLease() = default;
};

class LslScriptInstanceTarget {
  public:
    using ValueVisitor = std::function<void(const LslValue &)>;
    virtual ~LslScriptInstanceTarget() = default;
    virtual std::string_view script_source_hash() const noexcept = 0;

  protected:
    // Collector holds its graph mutex and only TRIES the owner lock. A busy
    // independent VM is conservatively rooted without reading mutable state.
    // The acquired lease stays held through tracing, root counting and clearing.
    virtual std::unique_ptr<LslScriptInstanceGraphLease> try_acquire_graph_lease() const = 0;
    // Visit each physically owning LslValue slot exactly once under that lease.
    virtual void trace_script_values(const ValueVisitor &) const = 0;
    virtual void clear_script_values() const noexcept = 0;
    friend void collect_lsl_fixed_arrays() noexcept;
    friend void register_lsl_associative_graph(const LslValue &);
};

struct LslScriptDelegate {
    std::string source_method;
    // Original wire chooses a source-declared alias (e.g. Callback), whereas
    // CLR delegate types are cached by signature. This name is not nominal
    // runtime type/equality authority.
    std::string delegate_type_name;
    std::string delegate_signature;
    std::string native_function;
    std::string program_hash;
    mutable std::shared_ptr<const LslScriptInstanceTarget> target;
    // Inert native-codec receiving-instance marker. Never executable until a
    // trusted receiving VM binds its own strong target and source helper.
    bool receiving_instance = false;
};

std::shared_ptr<const LslScriptDelegate>
make_lsl_script_delegate(std::string source_method, std::string delegate_type_name, std::string delegate_signature,
                         std::string native_function, std::string program_hash,
                         std::shared_ptr<const LslScriptInstanceTarget> target);
std::shared_ptr<const LslScriptDelegate> make_lsl_receiving_script_delegate(std::string source_method,
                                                                            std::string delegate_type_name,
                                                                            std::string delegate_signature,
                                                                            std::string program_hash);
bool valid_lsl_script_delegate(const LslScriptDelegate &);
// CLR single-cast semantic equality; source alias spelling is not nominal.
// Source admission/invocation must additionally bind exact trusted handlers.
bool same_lsl_script_delegate(const LslScriptDelegate &, const LslScriptDelegate &);
std::int32_t lsl_script_delegate_object_size(const std::shared_ptr<const LslScriptDelegate> &);
[[noreturn]] void lsl_script_delegate_list_size(const std::shared_ptr<const LslScriptDelegate> &);
void register_lsl_script_delegate(const std::shared_ptr<const LslScriptDelegate> &);
void register_lsl_script_instance_target(const std::shared_ptr<const LslScriptInstanceTarget> &);
} // namespace opensim::script
