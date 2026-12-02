#include "opensim/framework/text.hpp"
#include "opensim/script/yengine_object_code.hpp"
// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
// Future acceptance only: no native execution or build is claimed by this draft.
#define main phase73_baseline_main
#include "phase73_frozen_baseline.inc"
#undef main
#include <map>

namespace expanded {
using Delegate = std::shared_ptr<const LslScriptDelegate>;

std::vector<std::string> globals(const std::string &source) {
    const auto flat = global_declaration_source(source);
    const std::regex pattern(R"(\b(?:integer|Callback)\s+([A-Za-z_][A-Za-z_0-9]*)\s*;)");
    std::vector<std::string> result;
    for (auto i = std::sregex_iterator(flat.begin(), flat.end(), pattern); i != std::sregex_iterator(); ++i)
        result.push_back((*i)[1].str());
    return result;
}

std::string fault(const network::Value &expected) {
    if (expected.kind != network::Value::Kind::Map)
        return {};
    auto type = expected.get("type").text;
    if (type.starts_with("System."))
        type.erase(0, 7);
    return type + ": " + expected.get("message").text;
}

template <class State>
void compare_globals(const State &cp, const network::Value &expected, const std::vector<std::string> &names,
                     const std::string &where) {
    check(cp.globals.size() == names.size(), where + ": global cardinality differs");
    std::map<std::int64_t, const LslScriptDelegate *> definitions;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto &original = expected.get("globals").get(names[i]);
        if (original.get("type").text == "delegate") {
            const auto d = std::get_if<Delegate>(&cp.globals[i]);
            check(d && *d, where + ": delegate definition missing");
            definitions.emplace(network::osd_integer(original.get("reference_id")), d->get());
        }
    }
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto &original = expected.get("globals").get(names[i]);
        const auto type = original.get("type").text;
        if (type == "integer") {
            const auto value = std::get_if<std::int32_t>(&cp.globals[i]);
            check(value && *value == network::osd_integer(original.get("value")),
                  where + ": scalar differs: " + names[i]);
        } else if (type == "null") {
            check(std::holds_alternative<LslNullObject>(cp.globals[i]), where + ": null delegate differs: " + names[i]);
        } else if (type == "delegate" || type == "delegate_reference") {
            const auto d = std::get_if<Delegate>(&cp.globals[i]);
            check(d && *d && valid_lsl_script_delegate(**d) && !(*d)->receiving_instance &&
                      (*d)->target == cp.script_instance_owner && (*d)->program_hash == cp.program_hash &&
                      (*d)->target->script_source_hash() == cp.program_hash && !(*d)->native_function.empty() &&
                      (*d)->delegate_signature == "integer(integer)",
                  where + ": delegate owner/binding differs");
            if (type == "delegate")
                check((*d)->source_method == original.get("method").text, where + ": source helper differs");
            else
                check(definitions.at(network::osd_integer(original.get("reference_id"))) == d->get(),
                      where + ": measured alias identity differs");
        } else
            throw std::runtime_error(where + ": unhandled original global kind: " + type);
    }
}

void compare_state(const LslInstance &vm, const LslCheckpoint &cp, const network::Value &expected,
                   const std::vector<std::string> &names, const std::string &where) {
    compare_globals(cp, expected, names, where);
    check(cp.arrays_heap_usage && cp.locals_heap_usage &&
              *cp.arrays_heap_usage == network::osd_integer(expected.get("arrays_heap_used")) &&
              *cp.locals_heap_usage == network::osd_integer(expected.get("locals_heap_used")) &&
              vm.heap_bytes_used() == network::osd_integer(expected.get("heap_used")),
          where + ": heap differs");
}

void terminal(LslInstance &vm, const std::vector<std::string> &names, const network::Value &expected,
              const network::Value &expected_fault, unsigned &sleeps, bool allow_first_sleep,
              const std::string &where) {
    const auto before = sleeps;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = vm.run(1);
        if (!allow_first_sleep)
            check(sleeps == before, where + ": producer/callee Sleep replayed");
        if (result.status == LslRunStatus::Faulted || result.status == LslRunStatus::Idle) {
            check(result.error == fault(expected_fault), where + ": exact terminal fault differs: " + result.error);
            check((result.status == LslRunStatus::Faulted) == !fault(expected_fault).empty(),
                  where + ": terminal family differs");
            if (result.status == LslRunStatus::Faulted) {
                check(!vm.checkpoint(), where + ": faulted VM must not expose a restorable checkpoint");
                const auto view = vm.inspect_state();
                check(view.fault == result.error, where + ": diagnostic fault differs");
                compare_globals(view, expected, names, where);
                check(view.global_heap_bytes == network::osd_integer(expected.get("arrays_heap_used")) &&
                          view.local_heap_bytes == network::osd_integer(expected.get("locals_heap_used")) &&
                          view.total_heap_bytes == network::osd_integer(expected.get("heap_used")) &&
                          vm.heap_bytes_used() == view.total_heap_bytes,
                      where + ": retained fault heap differs");
            } else {
                const auto cp = vm.checkpoint();
                check(cp.has_value(), where + ": terminal checkpoint unavailable");
                compare_state(vm, *cp, expected, names, where);
            }
            return;
        }
        check(result.status != LslRunStatus::Sleeping, where + ": unexpected/replayed suspension");
    }
    throw std::runtime_error(where + ": terminal execution bound");
}

struct Context {
    std::int64_t clock = 638000000000000000LL;
    unsigned sleeps = 0;
    LslHost host;

    Context() {
        host.heap_limit_bytes = 100000000;
        host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
        host.request_sleep = [&](std::int32_t) { ++sleeps; };
    }
};

struct Case {
    std::string source;
    network::Value metadata;
    std::vector<std::string> names;
    LslCompileResult compiled;
};

Case source_case(const std::filesystem::path &folder) {
    const auto source = read(folder / "source.lsl");
    auto compiled = compile_lsl(source);
    std::string diagnostics;
    for (const auto &d : compiled.diagnostics)
        diagnostics += " " + d.message;
    check(bool(compiled), "REQUIRED expanded delegate source rejected:" + diagnostics);
    return {source, network::parse_osd_json(read(folder / "metadata.json")), globals(source), std::move(compiled)};
}

LslCheckpoint capture(LslInstance &vm, Context &context, const std::string &where) {
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = vm.run(1);
        check(result.error.empty() && result.status != LslRunStatus::Idle,
              where + ": failed before required Sleep: " + result.error);
        if (result.status == LslRunStatus::Sleeping) {
            const auto cp = vm.checkpoint();
            check(cp && context.sleeps == 1, where + ": capture missing or body/argument replayed");
            return *cp;
        }
    }
    throw std::runtime_error(where + ": capture bound");
}

std::unique_ptr<LslInstance> restore_native(const Case &test, Context &context, const LslCheckpoint &cp,
                                            unsigned encoding) {
    auto vm = std::make_unique<LslInstance>(test.compiled.program, LslContext{}, context.host);
    if (encoding == 0)
        check(vm->restore_checkpoint(cp), "Public checkpoint restore rejected");
    else {
        const auto wire = encoding == 1 ? encode_lsl_checkpoint(cp) : encode_persistent_lsl_checkpoint(cp);
        const auto decoded = decode_lsl_checkpoint(wire);
        check(decoded && vm->restore_checkpoint(*decoded), "Delegate codec/receiving restore rejected");
    }
    return vm;
}

std::unique_ptr<LslInstance> restore_original(const Case &test, Context &context, const std::filesystem::path &folder) {
    const auto wire = read(folder / "snapshot.bin"), object_wire = read(folder / "original.yobj");
    const auto snapshot = decode_yengine_snapshot(bytes(wire));
    const auto object = decode_yengine_object_code(bytes(object_wire));
    check(snapshot && object, "Original snapshot/object decode rejected");
    auto vm = std::make_unique<LslInstance>(test.compiled.program, LslContext{}, context.host);
    check(vm->restore_yengine_snapshot(*snapshot, test.metadata.get("source_hash").text, test.source, *object),
          "REQUIRED original continuation load rejected before wake");
    return vm;
}

void original_fresh(const std::filesystem::path &root, const network::Value &row, const network::Value &primary) {
    const auto metadata = network::parse_osd_json(
        read(root / (row.get("platform").text + "-fresh") / row.get("name").text / "metadata.json"));
    check(metadata.get("imported_capture").boolean, "Fresh original capture was not imported");
    check(!primary.get("source_hash").text.empty() &&
              metadata.get("source_hash").text == primary.get("source_hash").text,
          "Fresh original source identity differs");
    // The fresh harness resumes the imported capture before its initial observation.
    // Its later final/resume_exception fields describe a second event retry.
    const auto &expected = primary.get("final");
    const auto &first_resume = metadata.get("initial");
    check(expected.kind == network::Value::Kind::Map && first_resume.kind == network::Value::Kind::Map &&
              expected.get("globals").kind == network::Value::Kind::Map &&
              first_resume.get("globals").kind == network::Value::Kind::Map &&
              network::osd_json(expected.get("globals")) == network::osd_json(first_resume.get("globals")),
          "Fresh original first-resume globals differ");
    const auto &expected_fault = primary.get("resume_exception");
    const auto &first_fault = metadata.get("initial_exception");
    check(expected_fault.kind == first_fault.kind && expected_fault.get("type").text == first_fault.get("type").text &&
              expected_fault.get("message").text == first_fault.get("message").text,
          "Fresh original first-resume exception type/message differ");
    for (const auto key : {"arrays_heap_used", "locals_heap_used", "heap_used"})
        check(expected.get(key).kind == network::Value::Kind::Integer &&
                  first_resume.get(key).kind == network::Value::Kind::Integer &&
                  network::osd_integer(expected.get(key)) == network::osd_integer(first_resume.get(key)),
              std::string("Fresh original first-resume heap differs: ") + key);
}

unsigned argument_case(const std::filesystem::path &root, const network::Value &row, unsigned &fresh) {
    const auto folder = root / row.get("platform").text / row.get("name").text;
    const auto test = source_case(folder);
    Context context;
    auto live = std::make_unique<LslInstance>(test.compiled.program, LslContext{}, context.host);
    if (!row.get("captured").boolean) {
        terminal(*live, test.names, test.metadata.get("initial"), test.metadata.get("initial_exception"),
                 context.sleeps, false, row.get("name").text + "/normal");
        return 1;
    }
    const auto cp = capture(*live, context, row.get("name").text);
    compare_state(*live, cp, test.metadata.get("initial"), test.names, "argument capture");
    const auto persistent = live->persistent_checkpoint();
    check(persistent.has_value(), "Argument continuation persistent projection missing");
    std::vector<std::unique_ptr<LslInstance>> paths;
    paths.push_back(std::move(live));
    paths.push_back(restore_native(test, context, cp, 1));
    paths.push_back(restore_native(test, context, *persistent, 2));
    paths.push_back(restore_original(test, context, folder));
    check(context.sleeps == 1, "Migration admission replayed Arg/body Sleep");
    for (std::size_t i = 0; i < paths.size(); ++i) {
        const auto state = paths[i]->checkpoint();
        check(state.has_value(), "Restored argument state missing");
        compare_state(*paths[i], *state, test.metadata.get(i >= 2 ? "after_load" : "initial"), test.names,
                      "argument load");
        context.clock += 100000000;
        terminal(*paths[i], test.names, test.metadata.get(i >= 2 ? "final" : "live_resume"),
                 test.metadata.get(i >= 2 ? "resume_exception" : "live_resume_exception"), context.sleeps, false,
                 row.get("name").text + "/argument path" + std::to_string(i));
    }
    original_fresh(root, row, test.metadata);
    ++fresh;
    return 4;
}

void replace_receiver(LslCheckpoint &cp, const std::vector<std::string> &names, const std::string &name) {
    const bool null = name.ends_with("_null");
    const LslValue replacement = null ? LslValue{LslNullObject{}}
                                      : LslValue{make_lsl_receiving_script_delegate(
                                            "Other(integer)", "Callback", "integer(integer)", cp.program_hash)};
    if (name.starts_with("global_")) {
        const auto i = std::ranges::find(names, "held");
        check(i != names.end(), "Source global receiver slot missing");
        cp.globals.at(static_cast<std::size_t>(i - names.begin())) = replacement;
    } else {
        unsigned changed = 0;
        for (auto &frame : cp.call_stack)
            for (auto &slot : frame.locals)
                if (const auto delegate = std::get_if<Delegate>(&slot);
                    delegate && *delegate && (*delegate)->source_method == "Work(integer)") {
                    slot = replacement;
                    ++changed;
                }
        check(changed == 1, "Expected exactly one measured Echo local receiver slot");
    }
    check(cp.script_delegate_resume_pending, "Genuine Work Sleep must mark deferred delegate receiver reload");
}

void check_local_replacement(const LslCheckpoint &cp, const std::string &name) {
    if (!name.starts_with("local_"))
        return;
    unsigned found = 0;
    for (const auto &frame : cp.call_stack) {
        const auto base = frame.function.substr(0, frame.function.find_first_of("(:"));
        if (base != "Echo")
            continue;
        check(!frame.locals.empty(), "Measured Echo local held slot missing");
        const auto &value = frame.locals[0];
        if (name.ends_with("_null"))
            check(std::holds_alternative<LslNullObject>(value), "Echo held null not preserved at load");
        else {
            const auto d = std::get_if<Delegate>(&value);
            check(d && *d && (*d)->source_method == "Other(integer)" && (*d)->target == cp.script_instance_owner &&
                      !(*d)->receiving_instance && !(*d)->native_function.empty(),
                  "Echo held Other binding/owner not preserved at load");
        }
        ++found;
    }
    check(found == 1, "Measured Echo receiver frame cardinality differs");
}

unsigned wake_case(const std::filesystem::path &root, const network::Value &row, unsigned &fresh) {
    const auto name = row.get("name").text;
    const auto folder = root / row.get("platform").text / name;
    const auto test = source_case(folder);
    Context context;
    LslInstance donor(test.compiled.program, LslContext{}, context.host);
    auto cp = capture(donor, context, name);
    replace_receiver(cp, test.names, name);
    // Original PopObject/local replacement updates the corresponding saved heap.
    // Mirror that measured mutated snapshot, rather than inject stale donor accounting.
    cp.arrays_heap_usage =
        static_cast<std::int32_t>(network::osd_integer(test.metadata.get("after_load").get("arrays_heap_used")));
    cp.locals_heap_usage =
        static_cast<std::int32_t>(network::osd_integer(test.metadata.get("after_load").get("locals_heap_used")));

    std::vector<std::unique_ptr<LslInstance>> paths;
    for (unsigned encoding : {0u, 1u, 2u})
        paths.push_back(restore_native(test, context, cp, encoding));
    paths.push_back(restore_original(test, context, folder));
    // LOAD must succeed even when the replacement receiver mismatches saved Work.
    // Never dispatch Other or reject this valid original migration at admission.
    check(context.sleeps == 1, "Wake case admission replayed a body");
    for (auto &vm : paths) {
        const auto loaded = vm->checkpoint();
        check(loaded.has_value(), "Wake case load lost suspended state");
        compare_state(*vm, *loaded, test.metadata.get("after_load"), test.names, name + "/loaded before wake");
        check_local_replacement(*loaded, name);
        context.clock += 100000000;
        terminal(*vm, test.names, test.metadata.get("final"), test.metadata.get("resume_exception"), context.sleeps,
                 false, name + "/actual wake");
    }
    original_fresh(root, row, test.metadata);
    ++fresh;
    return 4;
}

std::size_t operation(const YEngineObjectMethod &method, std::size_t at, bool previous) {
    if (previous) {
        while (at) {
            --at;
            if (method.records[at].opcode)
                return at;
        }
    } else {
        while (at < method.records.size()) {
            if (method.records[at].opcode)
                return at;
            ++at;
        }
    }
    throw std::runtime_error("Measured argument producer opcode absent");
}

std::size_t argument_call(const YEngineObjectMethod &method) {
    std::optional<std::size_t> found;
    for (std::size_t i = 0; i < method.records.size(); ++i)
        if (method.records[i].kind == YEngineObjectRecordKind::EmitInternalMethod &&
            method.records[i].strings == std::vector<std::string>{"Arg()"}) {
            check(!found, "Measured Arg helper call is ambiguous");
            found = i;
        }
    check(found.has_value(), "Measured Arg helper call missing");
    return *found;
}

unsigned argument_admission_controls(const std::filesystem::path &root, const std::string &platform) {
    const auto folder = root / platform / "null_sleep_argument_sets_receiver";
    const auto test = source_case(folder);
    Context context;
    const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
    const auto object = decode_yengine_object_code(bytes(read(folder / "original.yobj")));
    check(snapshot && object, "Argument admission proof decode failed");
    LslInstance vm(test.compiled.program, LslContext{}, context.host);
    check(vm.restore_yengine_snapshot(*snapshot, test.metadata.get("source_hash").text, test.source, *object),
          "Healthy original Arg continuation must admit before negative controls");
    auto cp = vm.checkpoint();
    check(cp && context.sleeps == 0, "Healthy admission executed Arg/body");
    compare_state(vm, *cp, test.metadata.get("after_load"), test.names, "healthy Arg admission");
    const auto fingerprint = encode_lsl_checkpoint(*cp);
    unsigned rejected = 0;
    const auto reject = [&](std::string_view name, const std::function<void(YEngineObjectCode &)> &mutate) {
        auto changed = *object;
        mutate(changed);
        check(!vm.restore_yengine_snapshot(*snapshot, test.metadata.get("source_hash").text, test.source, changed),
              "Mutated argument producer admitted: " + std::string(name));
        const auto after = vm.checkpoint();
        check(after && encode_lsl_checkpoint(*after) == fingerprint && context.sleeps == 0,
              "Rejected argument producer changed VM or executed APIs");
        ++rejected;
    };
    reject("Arg qualified helper", [&](auto &code) {
        auto &method = code.methods.at("default state_entry");
        method.records[argument_call(method)].strings[0] = "MissingArg()";
    });
    reject("Arg call source coordinate", [&](auto &code) {
        auto &method = code.methods.at("default state_entry");
        ++method.records[argument_call(method)].location.column;
    });
    reject("Arg Instance producer role", [&](auto &code) {
        auto &method = code.methods.at("default state_entry");
        const auto call = argument_call(method);
        const auto store = operation(method, call + 1, false);
        check(method.records[store].kind == YEngineObjectRecordKind::EmitLocal &&
                  method.records[store].integers.size() == 1,
              "Expected retained int store");
        method.records[operation(method, call, true)].integers = method.records[store].integers;
    });
    reject("Arg retained int type", [&](auto &code) {
        auto &method = code.methods.at("default state_entry");
        const auto store = operation(method, argument_call(method) + 1, false);
        const auto number = method.records[store].integers.at(0);
        auto &local = method.locals.at(number);
        local.type = "double";
        unsigned changed = 0;
        for (auto &record : method.records)
            if (record.kind == YEngineObjectRecordKind::DeclareLocal &&
                record.integers == std::vector<std::int32_t>{number}) {
                record.strings = {local.name, local.type};
                ++changed;
            }
        check(changed == 1, "Expected one source local declaration");
    });
    reject("Duplicate preceding typed store", [&](auto &code) {
        auto &method = code.methods.at("default state_entry");
        const auto store_index = operation(method, argument_call(method) + 1, false);
        auto store = method.records[store_index], load = store;
        check(store.opcode && static_cast<std::uint16_t>(*store.opcode) == 0xfe0e, "Expected stloc producer");
        load.opcode = static_cast<std::int16_t>(0xfe0c);
        const auto at = store_index + 1;
        method.records.insert(method.records.begin() + static_cast<std::ptrdiff_t>(at), {load, store});
        for (auto &[label, record] : method.label_records)
            if (record >= at)
                record += 2;
    });
    reject("Future Invoke declaring type", [&](auto &code) {
        auto &method = code.methods.at("default state_entry");
        unsigned changed = 0;
        for (auto &record : method.records)
            if (record.kind == YEngineObjectRecordKind::EmitExternalMethod && !record.strings.empty() &&
                record.strings[0] == "Invoke") {
                check(record.strings.size() >= 2, "Expected Invoke type operand");
                record.strings[1] = "sdt$MissingCallback";
                ++changed;
            }
        check(changed == 1, "Expected one measured future Invoke");
    });
    return rejected;
}

network::Value authority(const std::filesystem::path &root, const std::string &proof_hash,
                         const std::string &manifest_hash) {
    const auto text = read(root / "verification.json"), manifest_text = read(root / "manifest.json");
    check(framework::sha256_hex(text) == proof_hash && framework::sha256_hex(manifest_text) == manifest_hash,
          "Expanded original source authority changed");
    const auto manifest = network::parse_osd_json(manifest_text);
    for (const auto &[name, hash] : manifest.get("files").map)
        check(framework::sha256_hex(read(root / name)) == hash.text, "Expanded original fixture changed: " + name);
    return network::parse_osd_json(text);
}
} // namespace expanded

int main(int argc, char **argv) {
    try {
        check(argc == 5, "Expected phase72, phase73alias, phase76 and phase77 frozen original roots");
        std::vector<std::string> failures;
        char *baseline_args[] = {argv[0], argv[1], argv[2]};
        if (phase73_baseline_main(3, baseline_args) != 0)
            failures.push_back("Frozen phase73 baseline failed");
        const auto arguments =
            expanded::authority(argv[3], "769ac70042e4fca8c6ed3f5a5f338d73cda24a07496181f277098e7b318ee814",
                                "d0960615576b0bc855ad98255c83f9730fe7f401382a21884fb772e02b7f4f05");
        const auto wakes =
            expanded::authority(argv[4], "3115c4fbca9999b64eff7c99b26e40ad5a54e4ff9897a61fad2963c4a6988ef3",
                                "eb452e8c19cc97b26456f698a6b6eac95271363be9176a9126bf92f31dd0408a");
        unsigned argument_paths = 0, wake_paths = 0, fresh = 0, compile_controls = 0, admission_rejections = 0;
        for (const auto &row : arguments.get("cases").array) {
            try {
                argument_paths += expanded::argument_case(argv[3], row, fresh);
            } catch (const std::exception &e) {
                failures.push_back("phase76/" + row.get("platform").text + "/" + row.get("name").text + ": " +
                                   e.what());
            }
        }
        for (const auto &row : arguments.get("rejections").array) {
            try {
                const auto source = read(std::filesystem::path(argv[3]) / row.get("platform").text /
                                         row.get("name").text / "source.lsl");
                const auto result = compile_lsl(source);
                check(!result, "Original delegate compiler rejection became accepted");
                if (!row.get("diagnostics").array.empty()) {
                    check(result.diagnostics.size() == row.get("diagnostics").array.size(),
                          "Original compiler diagnostic count differs");
                    for (std::size_t i = 0; i < result.diagnostics.size(); ++i)
                        check(result.diagnostics[i].message == row.get("diagnostics").array[i].text,
                              "Original delegate compiler diagnostic differs");
                }
                // Original wrong-arity controls can fail in its IL stack checker.
                // Require rejection without inventing a matching C++ exception class.
                ++compile_controls;
            } catch (const std::exception &e) {
                failures.push_back("phase76/compiler/" + row.get("platform").text + "/" + row.get("name").text + ": " +
                                   e.what());
            }
        }
        for (const auto &row : wakes.get("cases").array) {
            try {
                wake_paths += expanded::wake_case(argv[4], row, fresh);
            } catch (const std::exception &e) {
                failures.push_back("phase77/" + row.get("platform").text + "/" + row.get("name").text + ": " +
                                   e.what());
            }
        }
        for (const auto platform : {"windows", "linux"}) {
            try {
                admission_rejections += expanded::argument_admission_controls(argv[3], platform);
            } catch (const std::exception &e) {
                failures.push_back(std::string("phase79/admission/") + platform + ": " + e.what());
            }
        }
        std::cout << "OBSERVED primary-native phase76=" << argument_paths << "/40 phase77=" << wake_paths
                  << "/32; original-first-resume=" << fresh << "/16; compiler=" << compile_controls
                  << "/10; admission=" << admission_rejections << "/12" << '\n';
        for (const auto &message : failures)
            std::cerr << "FAIL " << message << '\n';
        check(argument_paths == 40 && wake_paths == 32 && fresh == 16 && compile_controls == 10 &&
                  admission_rejections == 12 && failures.empty(),
              "REQUIRED delegate coverage missing: phase76=" + std::to_string(argument_paths) +
                  "/40 phase77=" + std::to_string(wake_paths) + "/32 fresh=" + std::to_string(fresh) + "/16");
        std::cout << "PASS baseline24 + argument40 + wake32 executions; original fresh6+16; compiler6+10observations; "
                     "no broad parity claim\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
