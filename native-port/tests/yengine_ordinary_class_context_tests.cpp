// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
// Analyzer admission controls only; execution/import parity is tested separately.
#include "opensim/script/yengine_continuation.hpp"
#include "opensim/framework/sha256.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/framework/identity.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
using namespace opensim::script;

std::string quote(std::string_view s) {
    std::ostringstream o;
    o << '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\')
            o << '\\' << char(c);
        else if (c < 32)
            o << "\\u" << std::hex << std::setw(4) << std::setfill('0') << unsigned(c) << std::dec;
        else
            o << char(c);
    }
    o << '"';
    return o.str();
}

std::string read(const std::filesystem::path &p) {
    std::ifstream f(p, std::ios::binary);
    if (!f)
        throw std::runtime_error("Missing fixture");
    return {std::istreambuf_iterator<char>(f), {}};
}

int main(int argc, char **argv) {
    try {
        if (argc != 2)
            throw std::runtime_error("fixture directory required");
        const std::filesystem::path root = argv[1];
        if (opensim::framework::sha256_hex(read(root / "verification.json")) !=
            "56841b21384541f6f165c24f012c3220ec924fab4fe1befc9b6242c90b6e9ae0")
            throw std::runtime_error("Original ordinary-class proof changed");
        std::ostringstream out;
        out << "{\"derivedContextOnly\":true,\"nativeParityVerified\":false,\"cases\":[";
        bool first = true;
        unsigned cases = 0, controls = 0, accepted = 0;
        for (const auto platform : {"windows", "linux"}) {
            std::vector<std::filesystem::path> folders;
            for (const auto &p : std::filesystem::directory_iterator(root / platform))
                if (p.is_directory())
                    folders.push_back(p.path());
            std::sort(folders.begin(), folders.end());
            for (const auto &folder : folders) {
                const auto bytes = read(folder / "original.yobj");
                const auto code =
                    decode_yengine_object_code({reinterpret_cast<const std::uint8_t *>(bytes.data()), bytes.size()});
                if (!code)
                    throw std::runtime_error("Object rejected");
                YEngineOrdinaryClassContinuationContext context{
                    code->source_hash, opensim::framework::md5(read(folder / "source.lsl")), {}};
                for (const auto &[name, type] : code->types)
                    if (type.kind == 0) {
                        auto d = std::make_shared<LslScriptClassDescriptor>();
                        d->canonical_name = name;
                        d->source_hash = context.source_hash;
                        d->class_index = type.index;
                        for (std::size_t lane = 0; lane < 11; ++lane)
                            d->instance_sizes[lane] = static_cast<std::uint32_t>(type.instance_sizes[lane]);
                        context.classes.emplace(type.index, d);
                    }
                if (!first)
                    out << ',';
                first = false;
                out << "{\"platform\":" << quote(platform) << ",\"case\":" << quote(folder.filename().string())
                    << ",\"rawSourceHash\":" << quote(context.source_hash)
                    << ",\"objectSourceHash\":" << quote(context.object_source_hash) << ",\"controls\":[";
                bool f = true;
                auto emit = [&](std::string label, const YEngineContinuationMetadata &result, bool expected) {
                    if (result.methods.size() != code->methods.size() ||
                        !std::ranges::all_of(code->methods,
                                             [&](const auto &method) { return result.methods.contains(method.first); }))
                        throw std::runtime_error(folder.filename().string() + " " + label +
                                                 " method inventory differs");
                    const bool all = std::ranges::all_of(result.methods,
                                                         [&](const auto &p) { return p.second.supported == expected; });
                    if (!all)
                        throw std::runtime_error(folder.filename().string() + " " + label + " unexpected admission");
                    if (!f)
                        out << ',';
                    f = false;
                    out << "{\"name\":" << quote(label) << ",\"expectedSupported\":" << (expected ? "true" : "false")
                        << ",\"methods\":[";
                    bool m = true;
                    for (const auto &[name, a] : result.methods) {
                        if (!m)
                            out << ',';
                        m = false;
                        out << "{\"name\":" << quote(name) << ",\"supported\":" << (a.supported ? "true" : "false")
                            << ",\"error\":" << quote(a.error) << ",\"slotCount\":" << a.slot_count << '}';
                    }
                    out << "]}";
                    ++controls;
                    return result.methods.size();
                };
                emit("old default rejects ordinary", analyze_yengine_continuations(*code), false);
                std::vector<std::int32_t> indices;
                for (const auto &[i, d] : context.classes)
                    indices.push_back(i);
                emit("old generated-index overload rejects ordinary", analyze_yengine_continuations(*code, indices),
                     false);
                emit("empty third context rejects ordinary", analyze_yengine_continuations(*code, {}, {}), false);
                accepted +=
                    emit("derived exact descriptor context", analyze_yengine_continuations(*code, {}, context), true);
                auto permuted = context;
                for (auto &[i, d] : permuted.classes) {
                    auto p = std::make_shared<LslScriptClassDescriptor>(*d);
                    p->class_index += 100;
                    d = p;
                }
                emit("native and original indices may differ", analyze_yengine_continuations(*code, {}, permuted),
                     true);
                auto contextControl = [&](std::string label, auto mutate) {
                    auto bad = context;
                    auto d = std::make_shared<LslScriptClassDescriptor>(*bad.classes.begin()->second);
                    bad.classes.begin()->second = d;
                    mutate(bad, *d);
                    emit(label, analyze_yengine_continuations(*code, {}, bad), false);
                };
                contextControl("wrong object hash",
                               [](auto &c, auto &) { c.object_source_hash = std::string(32, '0'); });
                contextControl("malformed raw source hash", [](auto &c, auto &) { c.source_hash = "bad"; });
                contextControl("descriptor hash differs",
                               [](auto &, auto &d) { d.source_hash = std::string(32, '0'); });
                contextControl("wrong canonical name", [](auto &, auto &d) { d.canonical_name += "Other"; });
                contextControl("rank is not ordinary", [](auto &, auto &d) { d.array_rank = 1; });
                contextControl("ordinary has element type", [](auto &, auto &d) { d.element_type = "integer"; });
                contextControl("wrong lane count", [](auto &, auto &d) { ++d.instance_sizes[3]; });
                contextControl("unsupported associative field", [](auto &, auto &d) { d.instance_sizes[0] = 1; });
                contextControl("unsupported interface field", [](auto &, auto &d) { d.instance_sizes[10] = 1; });
                contextControl("invalid native class index", [](auto &, auto &d) { d.class_index = -1; });
                auto missing = context;
                auto node = missing.classes.extract(missing.classes.begin());
                node.key() = 99999;
                missing.classes.insert(std::move(node));
                emit("unknown original class index", analyze_yengine_continuations(*code, {}, missing), false);
                auto null = context;
                null.classes.begin()->second = {};
                emit("null descriptor", analyze_yengine_continuations(*code, {}, null), false);
                emit("overlapping generated ordinary contexts", analyze_yengine_continuations(*code, indices, context),
                     false);
                auto metadataControl = [&](std::string label, auto mutate) {
                    auto changed = *code;
                    auto type = std::ranges::find_if(changed.types, [](const auto &p) { return p.second.kind == 0; });
                    mutate(changed, type->second);
                    emit(label, analyze_yengine_continuations(changed, {}, context), false);
                };
                metadataControl("nonclass type kind", [](auto &, auto &t) { t.kind = 2; });
                metadataControl("base type forbidden", [](auto &, auto &t) { t.base_type = "Other"; });
                metadataControl("virtual method table forbidden", [](auto &, auto &t) { t.virtual_methods = 1; });
                metadataControl("interface table forbidden",
                                [](auto &, auto &t) { t.interfaces.push_back({"I", {}}); });
                metadataControl("binding table forbidden",
                                [](auto &, auto &t) { t.bindings.push_back({0, "bad", "bad"}); });
                metadataControl("negative field count", [](auto &, auto &t) { t.instance_sizes[3] = -1; });
                metadataControl("duplicate all-kind type index", [](auto &c, auto &t) {
                    auto a = std::ranges::find_if(c.types, [](const auto &p) { return p.second.kind == 1; });
                    if (a == c.types.end())
                        throw std::runtime_error("No delegate control");
                    a->second.index = t.index;
                });
                // Retain unchanged IL capture safety even after valid class context admission.
                auto broken = *code;
                bool changed = false;
                for (auto &record : broken.methods.at("default state_entry").records)
                    if (record.kind == YEngineObjectRecordKind::EmitExternalMethod && record.strings.size() > 1 &&
                        record.strings[0] == "RestoreStackFrame") {
                        record.strings[0] = "InvalidRestore";
                        changed = true;
                        break;
                    }
                if (!changed)
                    throw std::runtime_error("No restore control");
                const auto malformed = analyze_yengine_continuations(broken, {}, context);
                if (malformed.methods.at("default state_entry").supported)
                    throw std::runtime_error("Malformed restore accepted");
                if (!f)
                    out << ',';
                out << "{\"name\":\"malformed IL restore still rejected\",\"method\":\"default state_entry\",\"error\":"
                    << quote(malformed.methods.at("default state_entry").error) << '}';
                ++controls;
                out << "]}";
                ++cases;
            }
        }
        out << "],\"caseCount\":" << cases << ",\"controls\":" << controls << ",\"positiveMethods\":" << accepted
            << "}\n";
        std::cout << "PASS " << cases << " captures, " << controls << " admission/malformed controls, " << accepted
                  << " positive methods; derived descriptor context only\n";
        return cases == 16 && controls == 416 && accepted == 112 ? 0 : 1;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
