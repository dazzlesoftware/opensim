// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "opensim/script/yengine_reference_projection.hpp"
#include "opensim/script/lsl_fixed_array.hpp"
#include "opensim/script/lsl_associative_array.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/script/lsl_interface_table.hpp"
#include "opensim/script/lsl_script_delegate.hpp"
#include "class_hierarchy_validation.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include "opensim/framework/text.hpp"
#include <map>
#include <limits>
#include <set>
#include <stdexcept>

namespace opensim::script {
struct YEngineReferenceProjection::State {
    struct CollectArraysAfterMaps {
        ~CollectArraysAfterMaps() {
            collect_lsl_fixed_arrays();
        }
    } collect_arrays_after_maps;

    using Kind = YEngineManagedValue::Kind;
    YEngineScriptClassProjectionContext class_context;
    bool failed = false;
    std::map<const YEngineManagedValue *, std::shared_ptr<const LslScriptClass>> classes;

    std::map<const YEngineManagedValue *, std::shared_ptr<const LslInterfaceTable>> interface_tables;
    std::map<const YEngineManagedValue *, std::shared_ptr<LslInterfaceDelegate>> delegates;
    std::map<const YEngineManagedValue *, std::shared_ptr<const LslScriptDelegate>> script_delegates;
    std::map<const YEngineManagedValue *, std::vector<std::shared_ptr<LslInterfaceDelegate>>> pending_delegate_targets;

    void bind_pending_delegate_targets(const YEngineManagedRef &raw,
                                       const std::shared_ptr<const LslScriptClass> &target) {
        if (const auto found = pending_delegate_targets.find(raw.get()); found != pending_delegate_targets.end()) {
            for (const auto &delegate : found->second)
                delegate->target = target;
            pending_delegate_targets.erase(found);
        }
    }

    std::map<const YEngineManagedValue *, std::shared_ptr<const LslStringReference>> strings;
    std::map<const YEngineManagedValue *, std::shared_ptr<const LslList>> lists;
    std::map<const YEngineManagedValue *, LslValue> boxes;
    std::map<const YEngineManagedValue *, LslValue> arrays;
    std::map<const YEngineManagedValue *, std::shared_ptr<const LslAssociativeArray>> associatives;
    std::set<const YEngineManagedValue *> active;

    std::shared_ptr<const LslInterfaceDelegate> delegate(const YEngineManagedRef &raw, unsigned depth) {
        if (!raw || raw->kind != Kind::Delegate || depth >= 64)
            return {};
        if (const auto found = delegates.find(raw.get()); found != delegates.end())
            return found->second;
        const auto *source = std::get_if<YEngineManagedDelegate>(&raw->value);
        if (!source || !source->target || source->target->kind != Kind::ScriptClass)
            return {};
        const auto binding = class_context.delegate_bindings.find(source->method);
        const auto signature = class_context.delegate_types.find(source->delegate_type);
        const auto *receiver = std::get_if<YEngineManagedScriptClass>(&source->target->value);
        if (binding == class_context.delegate_bindings.end() || signature == class_context.delegate_types.end() ||
            !receiver)
            return {};
        const auto owner = class_context.classes.find(receiver->class_index);
        if (owner == class_context.classes.end() || !owner->second || !binding->second.declaring_type ||
            !lsl_script_class_is_a(*owner->second, *binding->second.declaring_type))
            return {};
        bool signature_allowed = signature->second == binding->second.delegate_signature;
        if (!signature_allowed) {
            // Original virtual interface tables bind the effective method with
            // the DECLARED mapping's delegate type. Keep both source identities;
            // do not authorize an arbitrary erased ABI match by shape alone.
            for (const auto &implementation : owner->second->interface_implementations)
                for (const auto &declared : implementation.methods) {
                    if (declared.virtual_slot < 0 || declared.delegate_signature != signature->second ||
                        static_cast<std::size_t>(declared.virtual_slot) >= owner->second->virtual_slots.size())
                        continue;
                    const auto &effective =
                        owner->second->virtual_slots[static_cast<std::size_t>(declared.virtual_slot)];
                    signature_allowed =
                        signature_allowed || (effective.source_method == source->method &&
                                              effective.delegate_signature == binding->second.delegate_signature &&
                                              effective.native_function == binding->second.native_function);
                }
        }
        if (!signature_allowed)
            return {};
        auto value = std::make_shared<LslInterfaceDelegate>();
        value->source_method = binding->second.source_method;
        value->delegate_signature = signature->second;
        value->native_function = binding->second.native_function;
        delegates.emplace(raw.get(), value);
        register_lsl_interface_delegate(value);
        // Fill target when the class shell is published, before its fields can
        // recurse through this table/delegate. This preserves mixed cycles.
        if (const auto found = classes.find(source->target.get()); found != classes.end())
            value->target = found->second;
        else
            pending_delegate_targets[source->target.get()].push_back(value);
        if (!script_class(source->target, depth + 1) || !valid_lsl_interface_delegate(*value))
            return {};
        return value;
    }

    std::optional<LslValue> script_delegate(const YEngineManagedRef &raw, unsigned depth) {
        if (!raw || depth >= 64)
            return {};
        if (raw->kind == Kind::Null)
            return LslNullObject{};
        if (const auto found = script_delegates.find(raw.get()); found != script_delegates.end())
            return found->second;
        const auto *source = std::get_if<YEngineManagedDelegate>(&raw->value);
        if (raw->kind != Kind::Delegate || !source || !source->target || source->target->kind != Kind::Instance ||
            class_context.script_source_hash.empty())
            return {};
        const auto binding = class_context.script_delegate_bindings.find(source->method);
        const auto signature = class_context.delegate_types.find(source->delegate_type);
        if (binding == class_context.script_delegate_bindings.end() ||
            signature == class_context.delegate_types.end() || binding->second.source_method != source->method ||
            binding->second.native_function.empty() || binding->second.delegate_signature != signature->second)
            return {};
        // Preserve raw node identity across Object globals, typed storage and
        // saved locals. Invocation authority is deliberately absent until the
        // receiving runtime validates and binds its stable owner.
        auto value = make_lsl_receiving_script_delegate(source->method, source->delegate_type, signature->second,
                                                        class_context.script_source_hash);
        script_delegates.emplace(raw.get(), value);
        return value;
    }

    std::optional<LslValue> interface_table(const YEngineManagedRef &raw, unsigned depth) {
        if (!raw || depth >= 64)
            return {};
        if (raw->kind == Kind::Null)
            return LslNullObject{};
        if (const auto found = interface_tables.find(raw.get()); found != interface_tables.end())
            return found->second;
        const auto *items = std::get_if<YEngineManagedArray>(&raw->value);
        if (raw->kind != Kind::Array || raw->element_type != "de" || !items)
            return {};
        if (items->empty())
            return LslNullObject{};
        // Delegate[] erases its nominal interface. Do not infer or require an
        // origin name from matching shapes; admission binds each actual method.
        auto value =
            make_lsl_interface_table({}, std::vector<std::shared_ptr<const LslInterfaceDelegate>>(items->size()));
        interface_tables.emplace(raw.get(), value);
        for (std::size_t index = 0; index < items->size(); ++index) {
            const auto &item = items->at(index);
            if (!item)
                return {};
            if (item->kind == Kind::Null)
                continue;
            auto projected = delegate(item, depth + 1);
            if (!projected)
                return {};
            value->methods[index] = std::move(projected);
        }
        if (!valid_lsl_interface_table_storage(*value))
            return {};
        return value;
    }

    std::optional<LslValue> string(const YEngineManagedRef &raw) {
        if (!raw)
            return {};
        if (raw->kind == Kind::Null)
            return LslNullString{};
        if (raw->kind == Kind::LslString || raw->kind == Kind::LslKey) {
            const auto *field = std::get_if<YEngineManagedRef>(&raw->value);
            return field ? string(*field) : std::nullopt;
        }
        if (raw->kind != Kind::String)
            return {};
        if (const auto found = strings.find(raw.get()); found != strings.end())
            return found->second;
        const auto *text = std::get_if<std::string>(&raw->value);
        if (!text)
            return {};
        const auto units = framework::utf16_replacing(*text);
        // BinaryReader.ReadString returns String.Empty for a zero byte length.
        // Nonempty received strings are not CLR-interned, even if ldstr later
        // evaluates an equal string literal in the resumed method.
        auto value = make_lsl_reference_string(units, units.empty());
        strings.emplace(raw.get(), std::get<std::shared_ptr<const LslStringReference>>(value));
        return value;
    }

    static std::optional<LslValue> scalar(const YEngineManagedRef &raw) {
        switch (raw->kind) {
        case Kind::Integer:
            if (const auto *value = std::get_if<std::int32_t>(&raw->value))
                return *value;
            break;
        case Kind::LslInteger:
            if (const auto *value = std::get_if<std::int32_t>(&raw->value))
                return LslBoxedInteger{*value};
            break;
        case Kind::Double:
            if (const auto *value = std::get_if<double>(&raw->value))
                return *value;
            break;
        case Kind::LslFloat:
            if (const auto *value = std::get_if<double>(&raw->value))
                return LslBoxedFloat{*value};
            break;
        case Kind::Float:
            if (const auto *value = std::get_if<float>(&raw->value))
                return LslRawSingle{*value};
            break;
        case Kind::Boolean:
            if (const auto *value = std::get_if<bool>(&raw->value))
                return LslRawBoolean{*value};
            break;
        case Kind::Character:
            if (const auto *value = std::get_if<char16_t>(&raw->value))
                return LslCharacter{*value};
            break;
        case Kind::LslVector:
            if (const auto *value = std::get_if<framework::Vector3d>(&raw->value))
                return *value;
            break;
        case Kind::LslRotation:
            if (const auto *value = std::get_if<LslRotation>(&raw->value)) {
                auto rotation = *value;
                if (rotation.x == 0. && rotation.y == 0. && rotation.z == 0. && rotation.w == 0.)
                    rotation.w = 1.;
                return rotation;
            }
            break;
        default:
            break;
        }
        return {};
    }

    std::optional<LslValue> list(const YEngineManagedRef &raw, unsigned depth) {
        if (raw->kind == Kind::Null)
            return LslNullList{};
        if (raw->kind != Kind::LslList)
            return {};
        if (const auto found = lists.find(raw.get()); found != lists.end())
            return found->second;
        const auto *backing = std::get_if<YEngineManagedRef>(&raw->value);
        if (!backing || !*backing)
            return {};
        auto result = std::make_shared<LslList>();
        std::shared_ptr<const LslList> value = result;
        lists.emplace(raw.get(), value);
        if ((*backing)->kind != Kind::Null) {
            if ((*backing)->kind != Kind::Array || (*backing)->element_type != "ob")
                return {};
            const auto *items = std::get_if<YEngineManagedArray>(&(*backing)->value);
            if (!items)
                return {};
            result->items.reserve(items->size());
            for (const auto &item : *items) {
                auto value = project(item, YEngineReferenceType::Object, depth + 1);
                if (!value)
                    return {};
                result->items.push_back(std::move(*value));
            }
        }
        return value;
    }

    std::optional<LslValue> array(const YEngineManagedRef &raw, unsigned depth) {
        if (const auto found = arrays.find(raw.get()); found != arrays.end())
            return found->second;
        const auto *items = std::get_if<YEngineManagedArray>(&raw->value);
        if (!items)
            return {};
        // RecvObjValue resolves the CLR element type, then returns null for
        // every empty SYSARRAY, before allocating a supported native carrier.
        // Preserve this for known primitive/reference/jagged types and aliases.
        if (items->empty()) {
            std::string_view element = raw->element_type;
            while (element.ends_with("[]"))
                element.remove_suffix(2);
            constexpr std::array<std::string_view, 13> known{"bo", "ch", "de", "do", "fl", "in", "li",
                                                             "ob", "ro", "sc", "st", "ve", "xa"};
            if (std::ranges::find(known, element) == known.end())
                return {};
            arrays.emplace(raw.get(), LslNullObject{});
            return LslNullObject{};
        }
        LslFixedArrayKind kind;
        if (raw->element_type == "ch")
            kind = LslFixedArrayKind::Character;
        else if (raw->element_type == "do")
            kind = LslFixedArrayKind::Float;
        else if (raw->element_type == "in")
            kind = LslFixedArrayKind::Integer;
        else if (raw->element_type == "ob")
            kind = LslFixedArrayKind::Object;
        else
            return {};
        auto value = make_lsl_fixed_array(kind, items->size());
        arrays.emplace(raw.get(), value);
        const auto target = std::get<std::shared_ptr<const LslFixedArray>>(value);
        for (std::size_t index = 0; index < items->size(); ++index) {
            const auto &item = (*items)[index];
            std::optional<LslValue> element;
            if (kind == LslFixedArrayKind::Object)
                element = project(item, YEngineReferenceType::Object, depth + 1);
            else if (item && ((kind == LslFixedArrayKind::Character && item->kind == Kind::Character) ||
                              (kind == LslFixedArrayKind::Float && item->kind == Kind::Double) ||
                              (kind == LslFixedArrayKind::Integer && item->kind == Kind::Integer)))
                element = scalar(item);
            if (!element)
                return {};
            lsl_fixed_array_set(target, index, *element);
        }
        return value;
    }

    std::optional<LslValue> associative(const YEngineManagedRef &raw, unsigned depth) {
        // CLR XMR_Array[] physical lanes may contain null even though source
        // Object-to-array conversion explicitly rejects null.
        if (raw->kind == Kind::Null)
            return LslNullObject{};
        if (raw->kind != Kind::AssociativeArray)
            return {};
        if (const auto found = associatives.find(raw.get()); found != associatives.end())
            return found->second;
        const auto *source = std::get_if<YEngineManagedAssociativeArray>(&raw->value);
        if (!source || source->wire_count == std::numeric_limits<std::int32_t>::min() ||
            source->entries.size() != (source->wire_count > 0 ? static_cast<std::size_t>(source->wire_count) : 0))
            return {};
        LslAssociativeHeapHooks allocation;
        allocation.check_delta = [this](std::int32_t total) {
            if (class_context.check_heap_total && !class_context.check_heap_total(total))
                throw std::runtime_error("Original associative allocation exceeds heap limit");
        };
        auto result = make_lsl_associative_array(allocation);
        const auto target = std::get<std::shared_ptr<const LslAssociativeArray>>(result);
        // RecvObjValue publishes the new dictionary before RecvArrayObj reads
        // any keys/values. All reference families use the same projection state.
        associatives.emplace(raw.get(), target);
        LslAssociativeHeapHooks receive;
        receive.check_delta = [this, target](std::int32_t delta) {
            const auto total = std::bit_cast<std::int32_t>(static_cast<std::uint32_t>(target->own_heap) +
                                                           static_cast<std::uint32_t>(delta));
            if (class_context.check_heap_total && !class_context.check_heap_total(total))
                throw std::runtime_error("Original associative contents exceed heap limit");
        };
        // Original constructor and RecvArrayObj empty reset each check own64;
        // neither own total is aggregated into the ordinary instance ledger.
        lsl_associative_clear(target, receive);
        for (const auto &entry : source->entries) {
            auto key = project(entry.key, YEngineReferenceType::Object, depth + 1);
            if (!key)
                return {};
            // Original FixKey runs before receiving the value graph.
            (void)lsl_associative_key(*key);
            auto value = project(entry.value, YEngineReferenceType::Object, depth + 1);
            if (!value)
                return {};
            lsl_associative_restore_entry(target, *key, std::move(*value), receive);
        }
        return result;
    }

    std::optional<LslValue> ordinary_script_class(const YEngineManagedRef &raw, const YEngineManagedScriptClass &source,
                                                  const std::shared_ptr<const LslScriptClassDescriptor> &type,
                                                  unsigned depth) {
        const auto &descriptor = *type;
        if (descriptor.array_rank || !descriptor.element_type.empty() || descriptor.source_hash.empty() ||
            descriptor.canonical_name.empty() || source.instance_arrays.size() != 11 ||
            !valid_lsl_script_class_hierarchy(descriptor))
            return {};
        constexpr std::array<std::string_view, 11> codes{"xa", "ch", "do", "in", "li",  "ob",
                                                         "ro", "st", "ve", "sc", "de[]"};
        std::array<const YEngineManagedArray *, 11> lanes{};
        for (std::size_t lane = 0; lane < 11; ++lane) {
            const auto &array = source.instance_arrays[lane];
            if (!array)
                return {};
            if (array->kind == Kind::Null) {
                if (descriptor.instance_sizes[lane])
                    return {};
                continue;
            }
            const auto *items = std::get_if<YEngineManagedArray>(&array->value);
            if (array->kind != Kind::Array || array->element_type != codes[lane] || !items ||
                items->size() != descriptor.instance_sizes[lane])
                return {};
            lanes[lane] = items;
        }
        if (class_context.check_heap_total && !class_context.check_heap_total(0))
            return {};
        auto result = std::get<std::shared_ptr<const LslScriptClass>>(make_lsl_script_class(type, false));
        // Pre-register before fields: Node.next may name this same instance,
        // and an Object/List/backing may alias a class first defined elsewhere.
        classes.emplace(raw.get(), result);
        bind_pending_delegate_targets(raw, result);
        std::uint32_t usage = 0;
        constexpr std::array<std::uint32_t, 11> widths{0, 2, 8, 4, 0, 0, 32, 0, 24, 0, 8};
        for (std::size_t lane = 0; lane < 11; ++lane) {
            if (!lanes[lane])
                continue;
            usage += static_cast<std::uint32_t>(lanes[lane]->size()) * widths[lane];
            for (std::size_t index = 0; index < lanes[lane]->size(); ++index) {
                const auto &item = lanes[lane]->at(index);
                if (!item)
                    return {};
                std::optional<LslValue> value;
                // RecvArrays casts whole CLR arrays. SDK boxed lookalikes are
                // not valid elements of the primitive/String physical lanes.
                switch (lane) {
                case 0:
                    if (item->kind == Kind::Null || item->kind == Kind::AssociativeArray)
                        value = project(item, YEngineReferenceType::Associative, depth + 1);
                    break;
                case 1:
                    if (item->kind == Kind::Character)
                        value = project(item, YEngineReferenceType::Character, depth + 1);
                    break;
                case 2:
                    if (item->kind == Kind::Double)
                        value = project(item, YEngineReferenceType::Float, depth + 1);
                    break;
                case 3:
                    if (item->kind == Kind::Integer)
                        value = project(item, YEngineReferenceType::Integer, depth + 1);
                    break;
                case 4:
                    if (item->kind == Kind::Null || item->kind == Kind::LslList)
                        value = project(item, YEngineReferenceType::List, depth + 1);
                    break;
                case 5:
                    value = project(item, YEngineReferenceType::Object, depth + 1);
                    break;
                case 6:
                    if (item->kind == Kind::LslRotation)
                        value = project(item, YEngineReferenceType::Rotation, depth + 1);
                    break;
                case 7:
                    if (item->kind == Kind::Null || item->kind == Kind::String)
                        value = project(item, YEngineReferenceType::String, depth + 1);
                    break;
                case 8:
                    if (item->kind == Kind::LslVector)
                        value = project(item, YEngineReferenceType::Vector, depth + 1);
                    break;
                case 9:
                    if (item->kind == Kind::Null || item->kind == Kind::ScriptClass)
                        value = project(item, YEngineReferenceType::ScriptClass, depth + 1);
                    break;
                case 10:
                    if (item->kind == Kind::Null || (item->kind == Kind::Array && item->element_type == "de"))
                        value = project(item, YEngineReferenceType::Interface, depth + 1);
                    break;
                default:
                    return {}; // No populated unsupported physical lane is admitted.
                }
                if (!value)
                    return {};
                result->instance_arrays[lane][index] = std::move(*value);
                const auto &field = result->instance_arrays[lane][index];
                if (lane == 4 || lane == 5)
                    usage += static_cast<std::uint32_t>(lsl_script_class_object_size(field));
                else if (lane == 7) {
                    const auto text = lsl_string_code_units(field);
                    if (text && !std::all_of(text->begin(), text->end(), framework::unicode_whitespace))
                        usage += static_cast<std::uint32_t>(text->size()) * std::uint32_t{2};
                }
            }
        }
        const auto total = std::bit_cast<std::int32_t>(usage);
        if (class_context.check_heap_total && !class_context.check_heap_total(total))
            return {};
        result->arrays_heap_usage = total;
        result->identity_hash.reset();
        initialize_lsl_script_class_interfaces(result);
        return result;
    }

    bool source_reference_array(const LslScriptClassDescriptor &array) const {
        std::map<std::string, const LslScriptClassDescriptor *> names;
        for (const auto &[index, descriptor] : class_context.classes)
            if (index < 0 || !descriptor || !names.emplace(descriptor->canonical_name, descriptor.get()).second)
                return false;
        const auto *current = &array;
        std::set<std::string> visited;
        for (std::size_t depth = 0; depth <= names.size(); ++depth) {
            if (!visited.insert(current->canonical_name).second)
                return false;
            if (const auto element = names.find(current->element_type); element != names.end()) {
                if (element->second->array_rank) {
                    if (!supported_lsl_generated_array_child_descriptor(*current, *element->second))
                        return false;
                    current = element->second;
                    continue;
                }
                if (supported_lsl_generated_class_array_descriptor(*current, *element->second))
                    return true;
            }
            for (const auto &[index, descriptor] : class_context.interfaces)
                if (descriptor && supported_lsl_generated_interface_array_descriptor(*current, *descriptor))
                    return true;
            const auto element = class_context.source_delegate_types.find(current->element_type);
            const auto raw = class_context.delegate_types.find(current->element_type);
            return element != class_context.source_delegate_types.end() && element->second &&
                   element->first == element->second->canonical_name && raw != class_context.delegate_types.end() &&
                   raw->second == element->second->delegate_signature &&
                   supported_lsl_generated_delegate_array_descriptor(*current, *element->second);
        }
        return false;
    }

    std::optional<LslValue> script_class(const YEngineManagedRef &raw, unsigned depth) {
        if (raw->kind == Kind::Null)
            return LslNullObject{};
        if (raw->kind != Kind::ScriptClass)
            return {};
        if (auto found = classes.find(raw.get()); found != classes.end())
            return found->second;
        const auto *source = std::get_if<YEngineManagedScriptClass>(&raw->value);
        if (!source)
            return {};
        const auto found = class_context.classes.find(source->class_index);
        if (found == class_context.classes.end() || !found->second)
            return {};
        const auto &descriptor = *found->second;
        if (!descriptor.array_rank)
            return ordinary_script_class(raw, *source, found->second, depth);
        std::array<std::uint32_t, 11> sizes{};
        sizes[3] = descriptor.array_rank;
        sizes[5] = 1;
        constexpr std::array<std::string_view, 11> codes{"xa", "ch", "do", "in", "li",  "ob",
                                                         "ro", "st", "ve", "sc", "de[]"};
        if ((!source_reference_array(descriptor) &&
             !supported_lsl_generated_array_descriptor(descriptor.canonical_name, descriptor.element_type,
                                                       descriptor.array_rank)) ||
            descriptor.instance_sizes != sizes || source->instance_arrays.size() != 11)
            return {};
        // The newly created instance runs ClearOldArrays before receiving its
        // fields, so its zero own total must also satisfy the current phase.
        if (class_context.check_heap_total && !class_context.check_heap_total(0))
            return {};
        for (std::size_t lane = 0; lane < 11; ++lane) {
            const auto &array = source->instance_arrays[lane];
            if (!array)
                return {};
            if (array->kind == Kind::Null) {
                if (sizes[lane])
                    return {};
                continue;
            }
            const auto *items = std::get_if<YEngineManagedArray>(&array->value);
            if (array->kind != Kind::Array || array->element_type != codes[lane] || !items ||
                (lane == 3 && descriptor.class_index >= 0 ? items->empty() : items->size() != sizes[lane]))
                return {};
        }
        const auto &dimensions = std::get<YEngineManagedArray>(source->instance_arrays[3]->value);
        for (const auto &dimension : dimensions)
            if (!dimension || dimension->kind != Kind::Integer ||
                !std::holds_alternative<std::int32_t>(dimension->value))
                return {};
        auto result = std::get<std::shared_ptr<const LslScriptClass>>(make_lsl_script_class(found->second, false));
        // Preregister before projecting Object fields, including a reference
        // through an Object[] back to this wrapper.
        classes.emplace(raw.get(), result);
        bind_pending_delegate_targets(raw, result);
        result->instance_arrays[3].clear();
        result->instance_arrays[3].reserve(dimensions.size());
        for (const auto &dimension : dimensions)
            result->instance_arrays[3].push_back(std::get<std::int32_t>(dimension->value));
        const auto &objects = std::get<YEngineManagedArray>(source->instance_arrays[5]->value);
        auto value = project(objects[0], YEngineReferenceType::Object, depth + 1);
        if (!value)
            return {};
        result->instance_arrays[5][0] = std::move(*value);
        const auto usage = std::bit_cast<std::int32_t>(
            std::uint32_t{4} * static_cast<std::uint32_t>(dimensions.size()) +
            static_cast<std::uint32_t>(lsl_script_class_object_size(result->instance_arrays[5][0])));
        if (class_context.check_heap_total && !class_context.check_heap_total(usage))
            return {};
        result->arrays_heap_usage = usage;
        result->identity_hash.reset();
        initialize_lsl_script_class_interfaces(result);
        return result;
    }

    std::optional<LslValue> project(const YEngineManagedRef &raw, YEngineReferenceType type, unsigned depth = 0) {
        if (!raw || depth >= 64)
            return {};
        if (type == YEngineReferenceType::Delegate ||
            (type == YEngineReferenceType::Object && raw->kind == Kind::Delegate))
            return script_delegate(raw, depth);
        if (type == YEngineReferenceType::Interface ||
            (type == YEngineReferenceType::Object && raw->kind == Kind::Array && raw->element_type == "de"))
            return interface_table(raw, depth);
        if (type == YEngineReferenceType::Associative ||
            (type == YEngineReferenceType::Object && raw->kind == Kind::AssociativeArray))
            return associative(raw, depth);
        if (type == YEngineReferenceType::ScriptClass ||
            (type == YEngineReferenceType::Object && raw->kind == Kind::ScriptClass))
            return script_class(raw, depth);
        if (type == YEngineReferenceType::Object && raw->kind == Kind::Array)
            return array(raw, depth);
        if (type == YEngineReferenceType::List ||
            (type == YEngineReferenceType::Object && raw->kind == Kind::LslList)) {
            if (const auto found = lists.find(raw.get()); found != lists.end())
                return found->second;
        }
        if (!active.insert(raw.get()).second)
            return {};

        struct Release {
            std::set<const YEngineManagedValue *> &active;
            const YEngineManagedValue *value;

            ~Release() {
                active.erase(value);
            }
        } release{active, raw.get()};

        if (type == YEngineReferenceType::String || type == YEngineReferenceType::Key)
            return string(raw);
        if (type == YEngineReferenceType::List)
            return list(raw, depth);
        if (type == YEngineReferenceType::Object) {
            if (raw->kind == Kind::Null)
                return LslNullObject{};
            if (raw->kind == Kind::String)
                return string(raw);
            if (raw->kind == Kind::LslList)
                return list(raw, depth);
            if (const auto found = boxes.find(raw.get()); found != boxes.end())
                return found->second;
            std::optional<LslValue> payload;
            std::shared_ptr<const LslStringReference> string_field;
            if (raw->kind == Kind::LslString || raw->kind == Kind::LslKey) {
                auto field = string(raw);
                if (!field)
                    return {};
                if (std::holds_alternative<LslNullString>(*field))
                    payload = LslBoxedNullString{};
                else {
                    string_field = std::get<std::shared_ptr<const LslStringReference>>(*field);
                    // Original LSL_Key aliases LSLString in the binary engine.
                    payload = box_lsl_string(string_field->units);
                }
            } else
                payload = scalar(raw);
            if (!payload)
                return {};
            auto box = make_lsl_object_box(std::move(*payload), std::move(string_field));
            boxes.emplace(raw.get(), box);
            return box;
        }
        auto value = scalar(raw);
        if (!value)
            return {};
        switch (type) {
        case YEngineReferenceType::Integer:
            if (raw->kind == Kind::Integer || raw->kind == Kind::LslInteger)
                return unbox_lsl_value(*value);
            break;
        case YEngineReferenceType::Float:
            if (raw->kind == Kind::Double || raw->kind == Kind::LslFloat)
                return unbox_lsl_value(*value);
            if (raw->kind == Kind::Float)
                return static_cast<double>(std::get<LslRawSingle>(*value).value);
            break;
        case YEngineReferenceType::Character:
            if (raw->kind == Kind::Character)
                return value;
            break;
        case YEngineReferenceType::Boolean:
            if (raw->kind == Kind::Boolean)
                return value;
            break;
        case YEngineReferenceType::Vector:
            if (raw->kind == Kind::LslVector)
                return value;
            break;
        case YEngineReferenceType::Rotation:
            if (raw->kind == Kind::LslRotation)
                return value;
            break;
        default:
            break;
        }
        return {};
    }
};

YEngineReferenceProjection::YEngineReferenceProjection() : state_(std::make_shared<State>()) {}

YEngineReferenceProjection::YEngineReferenceProjection(YEngineScriptClassProjectionContext context)
    : state_(std::make_shared<State>()) {
    state_->class_context = std::move(context);
    if (!state_->class_context.source_delegate_types.empty()) {
        const auto &hash = state_->class_context.script_source_hash;
        if (hash.size() != 32 || !std::ranges::all_of(hash, [](unsigned char c) {
                return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
            }))
            state_->failed = true;
        for (const auto &[name, descriptor] : state_->class_context.source_delegate_types) {
            if (!descriptor || name.empty() || name != descriptor->canonical_name ||
                name.find_first_of("[]") != name.npos || descriptor->source_hash != hash ||
                descriptor->delegate_signature.empty()) {
                state_->failed = true;
                continue;
            }
            const auto original = state_->class_context.delegate_types.find(name);
            if (original != state_->class_context.delegate_types.end() &&
                original->second != descriptor->delegate_signature)
                state_->failed = true;
        }
    }
    for (const auto &[index, descriptor] : state_->class_context.classes)
        if (descriptor && descriptor->array_rank &&
            !supported_lsl_generated_array_descriptor(descriptor->canonical_name, descriptor->element_type,
                                                      descriptor->array_rank) &&
            !state_->source_reference_array(*descriptor))
            state_->failed = true;
    std::set<std::string> interface_names;
    for (const auto &[index, descriptor] : state_->class_context.interfaces)
        if (index < 0 || !descriptor || !descriptor->is_interface || !valid_lsl_script_class_interfaces(*descriptor) ||
            state_->class_context.classes.contains(index) || !interface_names.insert(descriptor->canonical_name).second)
            state_->failed = true;
    for (const auto &[method, binding] : state_->class_context.delegate_bindings) {
        const auto paren = method.find('('), signature = binding.delegate_signature.find('(');
        const auto owner = binding.declaring_type;
        if (!owner || owner->is_interface || owner->array_rank || method != binding.source_method ||
            !method.starts_with(owner->canonical_name + ".") || paren == std::string::npos ||
            signature == std::string::npos || method.substr(paren) != binding.delegate_signature.substr(signature) ||
            binding.native_function.empty() ||
            !std::ranges::any_of(state_->class_context.classes, [&](const auto &entry) {
                return entry.second && entry.second->canonical_name == owner->canonical_name &&
                       entry.second->source_hash == owner->source_hash &&
                       entry.second->class_index == owner->class_index;
            }))
            state_->failed = true;
    }
    for (const auto &[method, binding] : state_->class_context.script_delegate_bindings) {
        const auto paren = method.find('(');
        const auto signature = binding.delegate_signature.find('(');
        const auto &hash = state_->class_context.script_source_hash;
        if (hash.size() != 32 ||
            !std::ranges::all_of(hash,
                                 [](unsigned char c) {
                                     return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
                                 }) ||
            method != binding.source_method || method.find('.') != std::string::npos || paren == std::string::npos ||
            signature == std::string::npos || method.substr(paren) != binding.delegate_signature.substr(signature) ||
            binding.native_function.empty())
            state_->failed = true;
    }
    state_->failed = state_->failed || !class_hierarchy_detail::valid_context(state_->class_context.classes) ||
                     !class_hierarchy_detail::valid_abstract_context(
                         state_->class_context.classes, state_->class_context.abstract_virtual_declarations);
}

std::optional<LslValue> YEngineReferenceProjection::project(const YEngineManagedRef &raw, YEngineReferenceType type) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    if (state_->failed)
        return {};
    try {
        auto result = state_->project(raw, type);
        if (!result)
            state_->failed = true;
        return result;
    } catch (const std::exception &) {
        state_->failed = true;
        return {};
    }
}
} // namespace opensim::script
