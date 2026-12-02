// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
// Included inside opensim::script. Process-local provenance, never a wire codec.
namespace {
class AssociativeReceiveSignature {
    std::vector<std::uint8_t> bytes_;
    std::map<const void *, std::uint16_t> seen_;

    void number(std::uint64_t n, unsigned width = 8) {
        for (unsigned shift = 0; shift < width * 8; shift += 8)
            bytes_.push_back(static_cast<std::uint8_t>(n >> shift));
    }

    void text(std::string_view s) {
        number(s.size());
        bytes_.insert(bytes_.end(), s.begin(), s.end());
    }

    void text(std::u16string_view s) {
        number(s.size());
        for (const auto unit : s)
            number(unit, 2);
    }

    void floating(double n) {
        number(std::bit_cast<std::uint64_t>(n));
    }

    bool node(const void *pointer, unsigned family) {
        number(family, 1);
        number(static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(pointer)));
        if (!pointer) {
            number(0, 1);
            return false;
        }
        const auto mask = static_cast<std::uint16_t>(std::uint16_t{1} << family);
        auto &visited = seen_[pointer];
        const bool fresh = !(visited & mask);
        visited |= mask;
        number(fresh, 1);
        return fresh;
    }

    void key(const std::shared_ptr<const LslAssociativeKey> &p) {
        if (!node(p.get(), 7))
            return;
        text(p->type_name);
        value(p->original);
        number(p->children.size());
        for (const auto &child : p->children)
            key(child);
    }

    void values(const std::vector<LslValue> &p) {
        number(p.size());
        for (const auto &item : p)
            value(item);
    }

    void associative(const std::shared_ptr<const LslAssociativeArray> &p) {
        if (!node(p.get(), 1))
            return;
        number(static_cast<std::uint32_t>(p->own_heap), 4);
        number(p->tree_root);
        number(p->tree_nodes.size());
        for (const auto &branch : p->tree_nodes) {
            number(branch.left);
            number(branch.right);
            number(branch.red, 1);
        }
        number(p->entries.size());
        for (const auto &entry : p->entries) {
            key(entry.key);
            value(entry.value);
        }
    }

    void list(const std::shared_ptr<const LslList> &p) {
        if (node(p.get(), 2))
            values(p->items);
    }

    void box(const std::shared_ptr<const LslObjectBox> &p) {
        if (!node(p.get(), 3))
            return;
        value(p->value);
        string(p->string_field);
    }

    void string(const std::shared_ptr<const LslStringReference> &p) {
        if (node(p.get(), 4))
            text(p->units);
        // Type-name origin/literal caches do not affect receive quota contents.
    }

    void fixed_array(const std::shared_ptr<const LslFixedArray> &p) {
        if (!node(p.get(), 5))
            return;
        number(static_cast<std::uint8_t>(p->kind), 1);
        number(p->cells.index(), 1);
        std::visit(
            [this](const auto &cells) {
                number(cells.size());
                using Item = typename std::decay_t<decltype(cells)>::value_type;
                for (const auto &cell : cells) {
                    if constexpr (std::is_same_v<Item, LslValue>)
                        value(cell);
                    else if constexpr (std::is_same_v<Item, double>)
                        floating(cell);
                    else if constexpr (std::is_same_v<Item, char16_t>)
                        number(cell, 2);
                    else
                        number(static_cast<std::uint32_t>(cell), 4);
                }
            },
            p->cells);
        // identity_hash is a read-only lazy cache for this purpose.
    }

    void descriptor(const std::shared_ptr<const LslScriptClassDescriptor> &p) {
        if (node(p.get(), 8)) {
            const auto &type = *p;
            text(type.source_hash);
            text(type.canonical_name);
            text(type.element_type);
            number(type.array_rank, 4);
            number(static_cast<std::uint32_t>(type.class_index), 4);
            for (auto count : type.instance_sizes)
                number(count, 4);
            number(type.base_types.size(), 8);
            for (const auto &base : type.base_types) {
                text(base.canonical_name);
                number(static_cast<std::uint32_t>(base.class_index), 4);
            }
            number(type.virtual_slots.size(), 8);
            for (const auto &binding : type.virtual_slots) {
                text(binding.declaring_type);
                text(binding.source_method);
                text(binding.native_function);
                text(binding.delegate_signature);
            }
            number(type.is_interface, 1);
            number(type.interface_methods.size());
            for (const auto &method : type.interface_methods) {
                text(method.source_method);
                text(method.delegate_signature);
            }
            number(type.interface_implementations.size());
            for (const auto &implementation : type.interface_implementations) {
                descriptor(implementation.interface_type);
                number(implementation.methods.size());
                for (const auto &method : implementation.methods) {
                    number(static_cast<std::uint32_t>(method.virtual_slot), 4);
                    text(method.source_method);
                    text(method.delegate_signature);
                    text(method.native_function);
                }
            }
            // Owner/type-name/hash caches can be populated without mutation.
        }
    }

    void script_class(const std::shared_ptr<const LslScriptClass> &p) {
        if (!node(p.get(), 6))
            return;
        descriptor(p->descriptor);
        number(static_cast<std::uint32_t>(p->arrays_heap_usage), 4);
        for (const auto &lane : p->instance_arrays)
            values(lane);
        number(p->interface_tables.size());
        for (const auto &table : p->interface_tables)
            interface_table(table);
    }

    void interface_table(const std::shared_ptr<const LslInterfaceTable> &p) {
        if (!node(p.get(), 9))
            return;
        descriptor(p->descriptor);
        number(p->methods.size());
        for (const auto &method : p->methods)
            if (node(method.get(), 10)) {
                number(method->marker_interface_dummy, 1);
                text(method->source_method);
                text(method->delegate_signature);
                text(method->native_function);
                script_class(method->target);
            }
    }

    void value(const LslValue &p) {
        static_assert(std::variant_size_v<LslValue> == 29, "Update receive provenance for new value families");
        number(p.index(), 1);
        switch (p.index()) {
        case 0:
            number(static_cast<std::uint32_t>(std::get<std::int32_t>(p)), 4);
            break;
        case 1:
            text(std::get<std::string>(p));
            break;
        case 2:
            floating(std::get<double>(p));
            break;
        case 3: {
            const auto &v = std::get<framework::Vector3d>(p);
            floating(v.x);
            floating(v.y);
            floating(v.z);
            break;
        }
        case 4: {
            const auto &v = std::get<LslRotation>(p);
            floating(v.x);
            floating(v.y);
            floating(v.z);
            floating(v.w);
            break;
        }
        case 5:
            list(std::get<std::shared_ptr<const LslList>>(p));
            break;
        case 6:
            number(static_cast<std::uint32_t>(std::get<LslBoxedInteger>(p).value), 4);
            break;
        case 7:
            floating(std::get<LslBoxedFloat>(p).value);
            break;
        case 8:
            text(std::get<LslBoxedString>(p).value);
            break;
        case 9:
            text(std::get<LslBoxedKey>(p).value);
            break;
        case 10:
            number(std::get<LslCharacter>(p).value, 2);
            break;
        case 11:
            text(std::get<LslUtf16String>(p).value);
            break;
        case 12:
            text(std::get<LslBoxedUtf16String>(p).value);
            break;
        case 13:
            text(std::get<LslBoxedUtf16Key>(p).value);
            break;
        case 14:
        case 15:
        case 16:
        case 17:
        case 18:
            break;
        case 19:
            number(std::bit_cast<std::uint32_t>(std::get<LslRawSingle>(p).value), 4);
            break;
        case 20:
            number(std::get<LslRawBoolean>(p).value, 1);
            break;
        case 21:
            for (auto byte : std::get<LslRawUuid>(p).value.bytes())
                number(byte, 1);
            break;
        case 22:
            string(std::get<std::shared_ptr<const LslStringReference>>(p));
            break;
        case 23:
            box(std::get<std::shared_ptr<const LslObjectBox>>(p));
            break;
        case 24:
            fixed_array(std::get<std::shared_ptr<const LslFixedArray>>(p));
            break;
        case 25:
            script_class(std::get<std::shared_ptr<const LslScriptClass>>(p));
            break;
        case 28: {
            const auto &delegate = std::get<std::shared_ptr<const LslScriptDelegate>>(p);
            if (node(delegate.get(), 11)) {
                text(delegate->source_method);
                text(delegate->delegate_type_name);
                text(delegate->delegate_signature);
                text(delegate->native_function);
                text(delegate->program_hash);
                number(delegate->receiving_instance, 1);
                if (node(delegate->target.get(), 12))
                    text(delegate->target->script_source_hash());
            }
            break;
        }
        case 27:
            interface_table(std::get<std::shared_ptr<const LslInterfaceTable>>(p));
            break;
        case 26:
            associative(std::get<std::shared_ptr<const LslAssociativeArray>>(p));
            break;
        default:
            throw std::invalid_argument("Unknown receive provenance value family");
        }
    }

  public:
    std::vector<std::uint8_t> snapshot(const LslAssociativeReceiveTrace &trace) {
        number(0x41525347, 4);
        number(1, 1);
        number(trace.definitions.size());
        for (const auto &definition : trace.definitions) {
            associative(definition.array.lock());
            number(definition.entries.size());
            for (const auto &[key, stored] : definition.entries) {
                value(key);
                value(stored);
            }
        }
        return std::move(bytes_);
    }
};
} // namespace

void capture_lsl_associative_receive_signature(LslAssociativeReceiveTrace &trace) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    trace.decoded_graph_signature = AssociativeReceiveSignature{}.snapshot(trace);
}

bool lsl_associative_receive_signature_current(const LslAssociativeReceiveTrace &trace) {
    std::lock_guard lock(lsl_reference_graph_mutex());
    return trace.decoded_graph_signature == AssociativeReceiveSignature{}.snapshot(trace);
}
