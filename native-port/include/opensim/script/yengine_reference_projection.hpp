// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#pragma once
#include "opensim/script/lsl_runtime.hpp"
#include "opensim/script/yengine_class_context.hpp"
#include <functional>
#include <map>

namespace opensim::script {
struct LslScriptClassDescriptor;
struct LslDelegateTypeDescriptor;
enum class YEngineReferenceType {
    Object,
    Integer,
    Float,
    String,
    Key,
    List,
    Vector,
    Rotation,
    Character,
    Boolean,
    ScriptClass,
    Associative,
    Interface,
    Delegate
};

// Parsed-source callable authority. Names in raw DELEGATE records cannot supply
// native helper identities or receiver/type compatibility on their own.
struct YEngineScriptDelegateProjectionBinding {
    std::shared_ptr<const LslScriptClassDescriptor> declaring_type;
    std::string source_method, delegate_signature, native_function;
};

struct YEngineGlobalDelegateProjectionBinding {
    std::string source_method, delegate_signature, native_function;
};

struct YEngineScriptClassProjectionContext {
    std::map<std::int32_t, std::shared_ptr<const LslScriptClassDescriptor>> classes;
    std::function<bool(std::int32_t)> check_heap_total;
    YEngineAbstractVirtualDeclarations abstract_virtual_declarations;
    std::map<std::int32_t, std::shared_ptr<const LslScriptClassDescriptor>> interfaces;
    std::map<std::string, std::string> delegate_types;
    std::map<std::string, YEngineScriptDelegateProjectionBinding> delegate_bindings;
    // Global functions are independently source-bound; INSTANCE17 is receiving
    // VM authority, never a class target or an executable host delegate.
    std::string script_source_hash;
    std::map<std::string, YEngineGlobalDelegateProjectionBinding> script_delegate_bindings;
    // Named declarations copied only from parsed source. This is separate
    // from the raw wire delegate aliases used to bind individual values.
    std::map<std::string, std::shared_ptr<const LslDelegateTypeDescriptor>> source_delegate_types;
};

// Use one projection for every global, argument and captured frame. Raw graph
// node identity, rather than equal payload values, determines live references.
// This is separate from the legacy value-only projection used by old programs.
class YEngineReferenceProjection {
    struct State;
    std::shared_ptr<State> state_;

  public:
    YEngineReferenceProjection();
    explicit YEngineReferenceProjection(YEngineScriptClassProjectionContext);
    std::optional<LslValue> project(const YEngineManagedRef &, YEngineReferenceType);
};
} // namespace opensim::script
