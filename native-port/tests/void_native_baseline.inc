// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_script_class.hpp"
#include "opensim/script/lsl_script_delegate.hpp"
#include "opensim/script/yengine_object_code.hpp"
#include <iostream>
#include <set>
using namespace utf16_test;

namespace {
using Delegate = std::shared_ptr<const LslScriptDelegate>;
using Class = std::shared_ptr<const LslScriptClass>;

std::span<const std::uint8_t> bytes(const std::string &s) {
    return {reinterpret_cast<const std::uint8_t *>(s.data()), s.size()};
}

std::pair<std::string, std::string> signature(const std::string &name) {
    if (name == "float_field")
        return {"Work(float)", "float(float)"};
    if (name == "vector_computed")
        return {"Work(vector)", "vector(vector)"};
    if (name == "list_parameter")
        return {"Work(list)", "list(list)"};
    check(name == "void_implicit" || name == "void_typename", "Unknown typed producer case");
    return {"Work(integer)", "void(integer)"};
}

// This oracle uses CLR storage kinds, not the outer native identity carrier.
void signature_value(const LslValue &actual, const network::Value &expected, const std::string &where,
                     bool raw_string_context = false) {
    if (const auto box = std::get_if<std::shared_ptr<const LslObjectBox>>(&actual); box && *box) {
        check(valid_lsl_object_box(**box), where + ": invalid native CLR box");
        check(expected.get("clr").text.starts_with("OpenSim.Region.ScriptEngine.Shared.LSL_Types+"),
              where + ": unexpected native CLR box");
        signature_value((*box)->value, expected, where, raw_string_context);
        return;
    }
    if (const auto string = std::get_if<std::shared_ptr<const LslStringReference>>(&actual); string && *string) {
        check(expected.get("type").text == "string" && expected.get("clr").text == "System.String",
              where + ": native raw CLR string kind differs");
        compare_value(LslUtf16String{(*string)->units}, expected, where, raw_string_context);
        return;
    }
    const auto type = expected.get("type").text;
    if (type == "vector" || type == "rotation") {
        std::vector<double> values;
        if (type == "vector") {
            const auto value = std::get_if<framework::Vector3d>(&actual);
            check(value, where + ": native vector kind differs");
            values = {value->x, value->y, value->z};
        } else {
            const auto value = std::get_if<LslRotation>(&actual);
            check(value, where + ": native rotation kind differs");
            values = {value->x, value->y, value->z, value->w};
        }
        const auto &components = expected.get("value").array;
        check(values.size() == components.size(), where + ": component count differs");
        for (std::size_t i = 0; i < values.size(); ++i) {
            check(components[i].get("clr").text == "System.Double", where + ": component metadata kind differs");
            check(std::bit_cast<std::uint64_t>(values[i]) == std::stoull(components[i].get("bits").text, nullptr, 16),
                  where + ": exact original component bits differ");
        }
        return;
    }
    if (type == "list") {
        const auto list = std::get_if<std::shared_ptr<const LslList>>(&actual);
        const auto &items = expected.get("value").array;
        check(list && *list && (*list)->items.size() == items.size(), where + ": list length differs");
        for (std::size_t i = 0; i < items.size(); ++i)
            signature_value((*list)->items[i], items[i], where + "[" + std::to_string(i) + "]");
        return;
    }
    compare_value(actual, expected, where, raw_string_context);
}

void state(const LslInstance &vm, const LslCheckpoint &cp, const network::Value &expected, const std::string &name) {
    const std::vector<std::string> names =
        name == "float_field"       ? std::vector<std::string>{"result", "calls", "after", "h"}
        : name == "vector_computed" ? std::vector<std::string>{"result", "calls", "picks", "after"}
        : name == "list_parameter"  ? std::vector<std::string>{"result", "calls", "after"}
        : name == "void_typename"   ? std::vector<std::string>{"held", "typeName", "calls", "seen", "after"}
                                    : std::vector<std::string>{"held", "calls", "seen", "after"};
    check(cp.globals.size() == names.size(), "Signature global cardinality differs");
    for (std::size_t index = 0; index < names.size(); ++index)
        if (names[index] != "held" && names[index] != "h")
            signature_value(cp.globals[index], expected.get("globals").get(names[index]), names[index],
                            name == "key_global" || name == "string_local");
    check(cp.arrays_heap_usage && cp.locals_heap_usage &&
              *cp.arrays_heap_usage == network::osd_integer(expected.get("arrays_heap_used")) &&
              *cp.locals_heap_usage == network::osd_integer(expected.get("locals_heap_used")) &&
              vm.heap_bytes_used() == network::osd_integer(expected.get("heap_used")),
          "Signature heap ledgers differ");
    check(cp.script_delegate_source_enabled && cp.script_instance_owner, "Signature source/owner missing");
    const auto [method, abi] = signature(name);
    std::set<const LslScriptDelegate *> delegates;
    std::set<const void *> seen;
    std::function<void(const LslValue &)> visit = [&](const LslValue &value) {
        if (const auto d = std::get_if<Delegate>(&value); d && *d) {
            check(valid_lsl_script_delegate(**d) && !(*d)->receiving_instance &&
                      (*d)->target == cp.script_instance_owner && (*d)->program_hash == cp.program_hash &&
                      (*d)->target->script_source_hash() == cp.program_hash && (*d)->source_method == method &&
                      (*d)->delegate_type_name == "Callback" && (*d)->delegate_signature == abi &&
                      !(*d)->native_function.empty(),
                  "Signature delegate method/ABI/owner differs");
            delegates.insert(d->get());
        } else if (const auto instance = std::get_if<Class>(&value);
                   instance && *instance && seen.insert(instance->get()).second) {
            check(name == "float_field" && valid_lsl_script_class_storage(**instance) && (*instance)->descriptor &&
                      (*instance)->descriptor->canonical_name == "Holder" &&
                      (*instance)->descriptor->source_hash == cp.program_hash &&
                      (*instance)->instance_arrays[5].size() == 1 &&
                      (*instance)->arrays_heap_usage ==
                          network::osd_integer(expected.get("globals").get("h").get("arrays_heap_use")),
                  "Typed producer Holder/source/own heap differs");
            const std::array<std::string_view, 11> lanes{"iarArrays",  "iarChars",     "iarFloats",     "iarIntegers",
                                                         "iarLists",   "iarObjects",   "iarRotations",  "iarStrings",
                                                         "iarVectors", "iarSDTClObjs", "iarSDTIntfObjs"};
            for (std::size_t lane = 0; lane < lanes.size(); ++lane) {
                check((*instance)->instance_arrays[lane].size() ==
                          expected.get("globals").get("h").get("instance_fields").get(lanes[lane]).array.size(),
                      "Typed Holder physical lane layout differs");
                for (const auto &field : (*instance)->instance_arrays[lane])
                    visit(field);
            }
        } else if (const auto list = std::get_if<std::shared_ptr<const LslList>>(&value);
                   list && *list && seen.insert(list->get()).second)
            for (const auto &item : (*list)->items)
                visit(item);
    };
    for (const auto &value : cp.globals)
        visit(value);
    for (const auto &value : cp.locals)
        visit(value);
    const auto journal = [&](const auto &entries) {
        for (const auto &entry : entries)
            visit(entry.value);
    };
    journal(cp.evaluations);
    if (cp.capture_point)
        journal(cp.capture_point->evaluations);
    for (const auto &frame : cp.call_stack) {
        for (const auto &value : frame.locals)
            visit(value);
        journal(frame.evaluations);
        if (frame.capture_point)
            journal(frame.capture_point->evaluations);
    }
    check(delegates.size() <= 1 && (!cp.active_event || delegates.size() == 1),
          "Signature delegate aliases split/lost");
}

void raw(const YEngineSnapshot &snapshot, const std::string &name) {
    std::set<const YEngineManagedValue *> seen;
    unsigned delegates = 0;
    std::function<void(const YEngineManagedRef &)> visit = [&](const auto &node) {
        if (!node || !seen.insert(node.get()).second)
            return;
        if (const auto d = std::get_if<YEngineManagedDelegate>(&node->value)) {
            check(node->kind == YEngineManagedValue::Kind::Delegate && d->method == signature(name).first &&
                      d->delegate_type == "Callback" && d->target &&
                      d->target->kind == YEngineManagedValue::Kind::Instance,
                  "Raw18 method/type/INSTANCE17 differs");
            ++delegates;
        } else if (const auto a = std::get_if<YEngineManagedArray>(&node->value)) {
            for (const auto &child : *a)
                visit(child);
        } else if (const auto c = std::get_if<YEngineManagedScriptClass>(&node->value)) {
            for (const auto &lane : c->instance_arrays)
                visit(lane);
        } else if (const auto p = std::get_if<YEngineManagedRef>(&node->value))
            visit(*p);
    };
    for (const auto &lane : snapshot.managed_globals)
        visit(lane);
    for (const auto &frame : snapshot.managed_frames)
        visit(frame.slots);
    check(delegates == 1, "Raw captured delegate identity split/missing");
}

void path(const std::filesystem::path &folder, const network::Value &row, unsigned route) {
    const auto name = row.get("name").text;
    const auto source = read(folder / "source.lsl");
    const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
    const auto wire = read(folder / "snapshot.bin"), object_wire = read(folder / "original.yobj");
    check(framework::sha256_hex(source) == row.get("sourceSha256").text &&
              framework::sha256_hex(wire) == row.get("snapshotSha256").text &&
              framework::sha256_hex(object_wire) == row.get("objectSha256").text &&
              framework::sha256_hex(read(folder / "metadata.json")) == row.get("metadataSha256").text,
          "Source/raw/YOBJ/metadata provenance changed");
    const auto snapshot = decode_yengine_snapshot(bytes(wire));
    const auto object = decode_yengine_object_code(bytes(object_wire));
    check(snapshot && object, "Original captured graph/YOBJ decode failed");
    raw(*snapshot, name);
    const auto compiled = compile_lsl(source);
    std::string diagnostics;
    for (const auto &d : compiled.diagnostics)
        diagnostics += d.message + "; ";
    check(bool(compiled), "Native source compile rejected: " + diagnostics);
    std::int64_t clock = 638000000000000000LL;
    unsigned sleeps = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](std::int32_t) { ++sleeps; };
    auto vm = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
    if (route == 3) {
        check(vm->restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *object),
              "Original source-bound snapshot import rejected");
        check(sleeps == 0, "Original load replayed API");
    } else {
        std::optional<LslCheckpoint> capture;
        for (unsigned step = 0; step < 10000; ++step) {
            const auto result = vm->run(1);
            check(result.error.empty(), "Native capture fault: " + result.error);
            if (result.status == LslRunStatus::Sleeping) {
                capture = vm->checkpoint();
                break;
            }
            check(result.status != LslRunStatus::Idle, "Native producer did not reach genuine Work Sleep");
        }
        check(capture && sleeps == 1, "Native genuine capture absent or replayed");
        state(*vm, *capture, metadata.get("initial"), name);
        if (route == 1 || route == 2) {
            const auto saved = route == 1 ? capture : vm->persistent_checkpoint();
            check(saved.has_value(), "Persistent capture absent");
            const auto encoded = route == 1 ? encode_lsl_checkpoint(*saved) : encode_persistent_lsl_checkpoint(*saved);
            const auto decoded = decode_lsl_checkpoint(encoded);
            check(decoded.has_value(), "Native checkpoint decode rejected");
            if (route == 1)
                check(encode_lsl_checkpoint(*decoded) == encoded, "Internal graph codec changed structure");
            const auto donor = capture->script_instance_owner;
            vm = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
            check(vm->restore_checkpoint(*decoded), "Native source-bound restore rejected");
            check(vm->checkpoint() && vm->checkpoint()->script_instance_owner != donor, "Restore kept donor owner");
        }
    }
    auto checkpoint = vm->checkpoint();
    check(checkpoint.has_value(), "Admitted source capture not inspectable");
    state(*vm, *checkpoint, metadata.get(route >= 2 ? "after_load" : "initial"), name);
    const auto sleep_count = sleeps;
    clock += 100000000;
    bool idle = false;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = vm->run(1);
        check(result.error.empty(), "Resume fault: " + result.error);
        check(result.status != LslRunStatus::Sleeping && sleeps == sleep_count, "Work body/Sleep replayed");
        if (result.status == LslRunStatus::Idle) {
            idle = true;
            break;
        }
    }
    check(idle, "Terminal execution bound");
    checkpoint = vm->checkpoint();
    check(checkpoint.has_value(), "Healthy terminal checkpoint absent");
    state(*vm, *checkpoint, metadata.get(route >= 2 ? "final" : "live_resume"), name);
    check(vm->run(1).status == LslRunStatus::Idle && sleeps == sleep_count, "Event replayed after completion");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected frozen phase126 reference root");
        const std::filesystem::path root = argv[1];
        check(framework::sha256_hex(read(root / "verification.json")) ==
                      "f9a44d7ef2da8257d3df524ac3b4d2530fc8060a9c5d8f193f8944abc52925c2" &&
                  framework::sha256_hex(read(root / "manifest.json")) ==
                      "02a3f350df5028dd8c7ad604e0ca8b7f3188ab9a52ee42b3f2ea5c55cb422930",
              "Original proof/manifest changed");
        const auto manifest = network::parse_osd_json(read(root / "manifest.json"));
        for (const auto &[relative, hash] : manifest.get("files").map)
            check(framework::sha256_hex(read(root / relative)) == hash.text, "Published original file changed");
        const auto proof = network::parse_osd_json(read(root / "verification.json"));
        unsigned passed = 0, fresh = 0;
        for (const auto &row : proof.get("cases").array) {
            const auto platform = row.get("platform").text, name = row.get("name").text;
            const auto relative_root = row.get("relativeFixtureRoot").text;
            check(relative_root.empty() || relative_root == "void-syntax-followup", "Unexpected original subroot");
            const auto case_root = root / relative_root;
            const auto folder = case_root / platform / name;
            const auto primary = network::parse_osd_json(read(folder / "metadata.json"));
            const auto imported_text = read(case_root / (platform + "-fresh") / name / "metadata.json");
            check(framework::sha256_hex(imported_text) == row.get("freshMetadataSha256").text,
                  "Fresh original record changed");
            const auto imported = network::parse_osd_json(imported_text);
            check(imported.get("imported_capture").boolean &&
                      imported.get("source_hash").text == primary.get("source_hash").text &&
                      network::osd_json(imported.get("initial").get("globals")) ==
                          network::osd_json(primary.get("final").get("globals")) &&
                      imported.get("initial_exception").kind == primary.get("resume_exception").kind &&
                      imported.get("initial_exception").get("type").text ==
                          primary.get("resume_exception").get("type").text &&
                      imported.get("initial_exception").get("message").text ==
                          primary.get("resume_exception").get("message").text,
                  "Independent original FIRST resume provenance/outcome differs");
            check(read(case_root / (platform + "-fresh") / name / "source.lsl") == read(folder / "source.lsl"),
                  "Fresh signature source bytes differ");
            for (const auto key : {"heap_used", "arrays_heap_used", "locals_heap_used"})
                check(imported.get("initial").get(key).kind == network::Value::Kind::Integer &&
                          primary.get("final").get(key).kind == network::Value::Kind::Integer &&
                          network::osd_integer(imported.get("initial").get(key)) ==
                              network::osd_integer(primary.get("final").get(key)),
                      "Fresh first-resume heap differs");
            ++fresh;
            for (unsigned route = 0; route < 4; ++route) {
                const std::string label = platform + "/" + name + "/" + std::to_string(route);
                try {
                    path(folder, row, route);
                    ++passed;
                    std::cout << "PASS " << label << '\n';
                } catch (const std::exception &error) {
                    std::cout << "FAIL " << label << " " << error.what() << '\n';
                }
            }
        }
        unsigned original_rejects = 0;
        for (const auto &row : proof.get("rejections").array) {
            const auto folder = root / row.get("platform").text / row.get("name").text;
            check(framework::sha256_hex(read(folder / "source.lsl")) == row.get("sourceSha256").text &&
                      framework::sha256_hex(read(root / row.get("platform").text / "metadata.json")) ==
                          row.get("summarySha256").text &&
                      !std::filesystem::exists(folder / "snapshot.bin") &&
                      !std::filesystem::exists(folder / "original.yobj") && !row.get("diagnostics").array.empty(),
                  "Explicit-void original compiler rejection provenance differs");
            ++original_rejects;
        }
        check(original_rejects == 2, "Explicit-void source rejection controls missing");
        std::cout << "RESULT " << passed << "/32 VM paths; " << fresh << "/8 original FIRST fresh proofs; "
                  << original_rejects << "/2 original explicit-void compiler rejections\n";
        return passed == 32 && fresh == 8 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
