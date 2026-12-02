// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_interface_table.hpp"
#include "opensim/script/yengine_reference_projection.hpp"
#include "opensim/script/yengine_continuation.hpp"
#include <algorithm>
#include <iostream>
using namespace utf16_test;

namespace {
using Kind = YEngineManagedValue::Kind;
using Table = std::shared_ptr<const LslInterfaceTable>;
using Class = std::shared_ptr<const LslScriptClass>;

std::span<const std::uint8_t> bytes(const std::string &s) {
    return {reinterpret_cast<const std::uint8_t *>(s.data()), s.size()};
}

const YEngineManagedArray &array(const YEngineManagedRef &v) {
    check(v && v->kind == Kind::Array, "Expected raw array");
    return std::get<YEngineManagedArray>(v->value);
}

std::string signature(const YEngineObjectType &type) {
    std::string s = type.return_type + "(";
    for (std::size_t i = 0; i < type.argument_types.size(); ++i) {
        if (i)
            s += ",";
        s += type.argument_types[i];
    }
    return s + ")";
}

// Explicit fixture source authority for the bounded Read()/Write() sources.
// These synthetic native helper identities are inert: this test never executes
// them. Private runtime source-bridge binding is checked by the full VM suite.
YEngineScriptClassProjectionContext authority(const YEngineObjectCode &object, const network::Value &meta) {
    YEngineScriptClassProjectionContext result;
    std::map<std::string, std::shared_ptr<LslScriptClassDescriptor>> descriptors;
    const std::string hash(32, 'a');
    for (const auto &[name, type] : object.types)
        if (type.kind == 0 || type.kind == 2) {
            auto d = std::make_shared<LslScriptClassDescriptor>();
            d->source_hash = hash;
            d->canonical_name = name;
            d->class_index = type.index;
            d->is_interface = type.kind == 2;
            for (std::size_t lane = 0; lane < 11; ++lane)
                d->instance_sizes[lane] = static_cast<std::uint32_t>(type.instance_sizes[lane]);
            if (d->is_interface) {
                check(name == "Reader" || name == "Writer", "Unreviewed source interface");
                d->interface_methods.push_back({name + "." + (name == "Reader" ? "Read()" : "Write()"), "integer()"});
                result.interfaces.emplace(type.index, d);
            } else
                result.classes.emplace(type.index, d);
            descriptors.emplace(name, d);
        }
    for (const auto &[name, type] : object.types) {
        if (type.kind == 1) {
            result.delegate_types.emplace(name, signature(type));
            continue;
        }
        if (type.kind != 0)
            continue;
        auto d = descriptors.at(name);
        for (auto parent = type.base_type; !parent.empty(); parent = object.types.at(parent).base_type)
            d->base_types.push_back({parent, object.types.at(parent).index});
        d->virtual_slots.resize(static_cast<std::size_t>(type.virtual_methods));
        for (const auto &row : meta.get("class_metadata").array)
            if (row.get("name").text == name)
                for (const auto &slot : row.get("bindings").array) {
                    const auto method = slot.get("method").text;
                    if (method.empty())
                        continue;
                    const auto owner = method.substr(0, method.find('.'));
                    d->virtual_slots.at(static_cast<std::size_t>(network::osd_integer(slot.get("index")))) = {
                        owner, method, "fixture::" + method, "integer()"};
                }
        for (const auto &iface : type.interfaces) {
            LslScriptClassInterfaceImplementation impl;
            impl.interface_type = descriptors.at(iface.name);
            for (const auto &binding : iface.methods)
                impl.methods.push_back(
                    {binding.virtual_index, binding.method, binding.signature, "fixture::" + binding.method});
            d->interface_implementations.push_back(std::move(impl));
        }
    }
    for (const auto &[name, method] : object.methods) {
        if (!name.ends_with(".Read()") && !name.ends_with(".Write()"))
            continue;
        const auto owner = name.substr(0, name.find('.'));
        check(descriptors.contains(owner) && !descriptors.at(owner)->is_interface, "Unreviewed callable owner");
        result.delegate_bindings.emplace(
            name, YEngineScriptDelegateProjectionBinding{descriptors.at(owner), name, "integer()", "fixture::" + name});
    }
    return result;
}

YEngineManagedRef global(const YEngineSnapshot &snapshot, const YEngineObjectCode &object, std::string_view name) {
    for (const auto &g : object.globals)
        if (g.name == name) {
            constexpr std::array<std::string_view, 11> lanes{
                "iarArrays",    "iarChars",   "iarFloats",  "iarIntegers",  "iarLists",      "iarObjects",
                "iarRotations", "iarStrings", "iarVectors", "iarSDTClObjs", "iarSDTIntfObjs"};
            auto lane = std::ranges::find(lanes, g.type);
            check(lane != lanes.end(), "Unknown global lane");
            return array(snapshot.managed_globals[static_cast<std::size_t>(lane - lanes.begin())]).at(g.index);
        }
    throw std::runtime_error("Missing original global");
}

YEngineManagedRef changed_table(const YEngineManagedRef &raw, std::function<void(YEngineManagedDelegate &)> mutate) {
    auto table = std::make_shared<YEngineManagedValue>(*raw);
    auto &items = std::get<YEngineManagedArray>(table->value);
    auto delegate = std::make_shared<YEngineManagedValue>(*items.at(0));
    mutate(std::get<YEngineManagedDelegate>(delegate->value));
    items[0] = delegate;
    return table;
}

void reject(const YEngineManagedRef &raw, const YEngineScriptClassProjectionContext &context) {
    YEngineReferenceProjection p(context);
    check(!p.project(raw, YEngineReferenceType::Interface), "Invalid raw callable admitted");
    check(!p.project(raw, YEngineReferenceType::Object), "Failed projection reused partial graph");
}

void one(const std::filesystem::path &root, const std::string &platform, const std::string &name,
         std::string_view proof_hash) {
    check(framework::sha256_hex(read(root / "verification.json")) == proof_hash, "Original proof changed");
    const auto proof = network::parse_osd_json(read(root / "verification.json"));
    const network::Value *row = nullptr;
    for (const auto &r : proof.get("cases").array)
        if (r.get("name").text == name && r.get("platform").text == platform)
            row = &r;
    check(row, "Original proof row absent");
    const auto folder = root / platform / name;
    const auto raw_wire = read(folder / "snapshot.bin"), object_wire = read(folder / "original.yobj");
    check(framework::sha256_hex(raw_wire) == row->get("snapshotSha256").text &&
              framework::sha256_hex(object_wire) == row->get("objectSha256").text &&
              framework::sha256_hex(read(folder / "metadata.json")) == row->get("metadataSha256").text,
          "Frozen input changed");
    const auto snapshot = decode_yengine_snapshot(bytes(raw_wire));
    const auto object = decode_yengine_object_code(bytes(object_wire));
    check(snapshot && object, "Raw fixture rejected");
    const auto meta = network::parse_osd_json(read(folder / "metadata.json"));
    const auto context = authority(*object, meta);
    YEngineReferenceProjection p(context);
    const auto raw_class = global(*snapshot, *object, "a");
    const auto projected_class = p.project(raw_class, YEngineReferenceType::ScriptClass);
    check(projected_class && std::holds_alternative<Class>(*projected_class), "Class target projection failed");
    const auto target = std::get<Class>(*projected_class);
    const std::string table_name = name == "duplicate_virtual"           ? "fromBase"
                                   : name == "interface_distinct_tables" ? "reader"
                                                                         : "alias";
    const auto raw = global(*snapshot, *object, table_name);
    const auto first = p.project(raw, YEngineReferenceType::Interface);
    const auto boxed = p.project(raw, YEngineReferenceType::Object);
    check(first && boxed && std::holds_alternative<Table>(*first) && std::get<Table>(*first) == std::get<Table>(*boxed),
          "Object/Interface raw table memo split");
    const auto table = std::get<Table>(*first);
    check(!table->descriptor && table->methods.size() == 1 && table->methods[0] && table->methods[0]->target == target,
          "Imported erased table fabricated origin/target");
    check(std::ranges::all_of(target->interface_tables, [&](const auto &cache) { return cache != table; }),
          "Imported table canonicalized into regenerated cache");
    if (name == "interface_distinct_tables" || name == "duplicate_virtual") {
        const auto other_raw = global(*snapshot, *object, name == "duplicate_virtual" ? "fromDerived" : "writer");
        const auto other = p.project(other_raw, YEngineReferenceType::Interface);
        check(other && std::get<Table>(*other) != table, "Distinct raw interface tables merged");
        const auto second = std::get<Table>(*other);
        check(second->methods[0]->target == target, "Distinct table target alias split");
        check((second->methods[0] == table->methods[0]) == (name == "duplicate_virtual"),
              "Raw delegate identity differs from serialized equality dedup");
    }
    reject(changed_table(raw, [](auto &d) { d.method = "Box.Unknown()"; }), context);
    reject(changed_table(raw, [](auto &d) { d.delegate_type = "$anondel$void()"; }), context);
    reject(changed_table(raw, [](auto &d) { d.target = std::make_shared<YEngineManagedValue>(); }), context);
    reject(changed_table(raw,
                         [](auto &d) {
                             auto target = std::make_shared<YEngineManagedValue>(*d.target);
                             std::get<YEngineManagedScriptClass>(target->value).class_index = 2147483647;
                             d.target = target;
                         }),
           context);
    auto null_slot = std::make_shared<YEngineManagedValue>(*raw);
    std::get<YEngineManagedArray>(null_slot->value)[0] = std::make_shared<YEngineManagedValue>();
    YEngineReferenceProjection nulls(context);
    const auto projected = nulls.project(null_slot, YEngineReferenceType::Interface);
    check(projected && !std::get<Table>(*projected)->methods[0], "Erased null delegate slot rejected");
    if (name == "interface_local_parameter_return") {
        YEngineOrdinaryClassContinuationContext c;
        c.object_source_hash = object->source_hash;
        c.source_hash = std::string(32, 'a');
        c.classes = context.classes;
        c.interfaces = context.interfaces;
        const auto continuation = analyze_yengine_continuations(*object, {}, c);
        const auto &echo = continuation.methods.at("Echo(Reader)");
        check(echo.supported, "Actual interface helper restore rejected: " + echo.error);
        bool parameter = false, local = false;
        for (const auto &slot : echo.slots)
            if (slot.role == YEngineSavedRole::Parameter) {
                parameter = true;
                check(slot.type == "delarr[]" && slot.restored_interface_name == "Reader",
                      "Interface parameter helper flag absent");
            } else if (slot.role == YEngineSavedRole::Local && slot.type == "delarr[]") {
                local = true;
                check(!slot.restored_interface_name, "Interface local incorrectly recached");
            }
        check(parameter && local, "Original helper/local inventory incomplete");
        auto bad = *object;
        for (auto &record : bad.methods.at("Echo(Reader)").records)
            if (record.kind == YEngineObjectRecordKind::EmitExternalMethod && !record.strings.empty() &&
                record.strings[0] == "CastObj2IFace") {
                record.strings[0] = "NotCastObj2IFace";
                break;
            }
        check(!analyze_yengine_continuations(bad, {}, c).methods.at("Echo(Reader)").supported,
              "Wrong interface restore helper admitted");
    }
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 4, "Expected phase54/55/58 frozen evidence directories");
        for (const std::string platform : {"windows", "linux"}) {
            one(argv[1], platform, "interface_explicit",
                "2cd6b41a46a7c45240b84e9f67654758e7120980c865f1cef05ddd52b5f2d3bd");
            one(argv[2], platform, "interface_distinct_tables",
                "8b821785960781538f63f5a150faa9dd13fab7a3bbfd5a075e80b84a600e5fb1");
            one(argv[2], platform, "interface_local_parameter_return",
                "8b821785960781538f63f5a150faa9dd13fab7a3bbfd5a075e80b84a600e5fb1");
            one(argv[3], platform, "duplicate_virtual",
                "0492e66677dedc4bebedc1470b090b6f04acf0dccccd03d846cf5cbcbe17cfd0");
        }
        collect_lsl_fixed_arrays();
        collect_yengine_managed_cycles();
        std::cout << "PASS8 source-authorized raw graph projections, aliases/cache split/erased slots/delegate sharing "
                     "+32 negative raw admission controls +2 helper metadata controls\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
