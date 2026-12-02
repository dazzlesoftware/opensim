// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#pragma once
#include "opensim/script/yengine_object_code.hpp"
#include "opensim/script/yengine_class_context.hpp"
#include <memory>

namespace opensim::script {
struct LslScriptClassDescriptor;
struct LslDelegateTypeDescriptor;

// Source validation belongs to the caller: original object token hash and native
// raw source hash are distinct. Native descriptors are matched to that authority.
// Ordinary hierarchy/effective virtual-slot metadata must also come from validated
// source. Native helper strings are never original object-code admission authority.
struct YEngineOrdinaryClassContinuationContext {
    std::string object_source_hash, source_hash;
    std::map<std::int32_t, std::shared_ptr<const LslScriptClassDescriptor>> classes;
    YEngineAbstractVirtualDeclarations abstract_virtual_declarations;
    std::map<std::int32_t, std::shared_ptr<const LslScriptClassDescriptor>> interfaces;
    // Named declarations copied only from parsed source. This is separate
    // from the raw wire delegate aliases used to bind individual values.
    std::map<std::string, std::shared_ptr<const LslDelegateTypeDescriptor>> source_delegate_types;
    // Parsed-source generated arrays, keyed by original code-owner indices.
    // Ordinary classes remain separate and never admit array descriptors.
    std::map<std::int32_t, std::shared_ptr<const LslScriptClassDescriptor>> generated_arrays;
};
enum class YEngineSavedStorage { Argument, Local };
enum class YEngineSavedRole { Parameter, Local, Temporary, Instance, Heap, CallNumber };

struct YEngineSavedSlot {
    std::size_t index = 0;
    YEngineSavedStorage storage = YEngineSavedStorage::Local;
    std::int32_t number = 0;
    std::string name, type;
    YEngineSavedRole role = YEngineSavedRole::Local;
    // Actual stores in the generated body, excluding the restore prologue.
    std::vector<YEngineObjectLocation> definitions;
    std::vector<std::size_t> definition_records;
    // Original typed class parameters/locals restore through CastClass2Class.
    // The caller must bind this original index to the declared source type.
    std::optional<std::int32_t> restored_class_index;
    // Parameters restore through CastObj2IFace; locals retain the raw table via
    // a CLR delarr[] cast. The helper executes on resume, not on MigrateIn.
    std::optional<std::string> restored_interface_name;
};

enum class YEngineContinuationKind { InternalCall, ExternalCall, EntryCheck, BudgetCheck };

struct YEngineCallContinuation {
    std::int32_t call_no = 0, label_number = 0;
    std::size_t label_record = 0, resume_record = 0;
    std::string label, callee;
    YEngineObjectLocation location;
    YEngineContinuationKind kind = YEngineContinuationKind::ExternalCall;
};

struct YEngineMethodContinuation {
    bool supported = false;
    std::string error;
    std::size_t slot_count = 0;
    std::vector<YEngineSavedSlot> slots;
    std::vector<std::size_t> unused_slots;
    std::map<std::int32_t, YEngineCallContinuation> calls;
};

struct YEngineContinuationMetadata {
    std::int32_t compiled_version = 0;
    std::string source_hash;
    std::map<std::string, YEngineMethodContinuation> methods;
};

// Decodes the compiler's CaptureStackFrame/RestoreStackFrame contract. An
// unsupported method has an explicit error and supplies no partial mappings.
YEngineContinuationMetadata analyze_yengine_continuations(const YEngineObjectCode &);
// Enable only independently validated generated integer[] class indices. The
// analyzer rechecks their shape and keeps generated helper frames unsupported.
YEngineContinuationMetadata
analyze_yengine_continuations(const YEngineObjectCode &,
                              std::span<const std::int32_t> validated_generated_class_indices);
// Additive ordinary class admission; old overloads still reject ordinary types.
YEngineContinuationMetadata
analyze_yengine_continuations(const YEngineObjectCode &,
                              std::span<const std::int32_t> validated_generated_class_indices,
                              const YEngineOrdinaryClassContinuationContext &validated_ordinary_classes);
} // namespace opensim::script
