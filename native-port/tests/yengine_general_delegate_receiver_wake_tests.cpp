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

std::string fault(const network::Value &v) {
    auto type = v.get("type").text;
    if (type.starts_with("System."))
        type.erase(0, 7);
    return type + ": " + v.get("message").text;
}

void compare(const std::vector<LslValue> &values, const network::Value &expected, bool field,
             const std::shared_ptr<const LslScriptInstanceTarget> &owner) {
    const std::vector<std::string_view> names =
        field ? std::vector<std::string_view>{"h", "empty", "calls", "otherCalls", "result", "after"}
              : std::vector<std::string_view>{"calls", "otherCalls", "result", "after", "picks"};
    check(values.size() == names.size(), "Receiver wake global cardinality differs");
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto &original = expected.get("globals").get(names[i]);
        if (original.get("type").text == "integer")
            check(std::holds_alternative<std::int32_t>(values[i]) &&
                      std::get<std::int32_t>(values[i]) == network::osd_integer(original.get("value")),
                  "Receiver wake counter/Pick replay differs");
    }
    if (field) {
        check(std::holds_alternative<LslNullObject>(values[1]), "Typed-null empty global changed");
        const auto holder = std::get<Class>(values[0]);
        check(holder && holder->descriptor->canonical_name == "Holder" &&
                  holder->arrays_heap_usage ==
                      network::osd_integer(expected.get("globals").get("h").get("arrays_heap_use")),
              "Holder own ledger differs");
        const auto current = lsl_script_class_field(holder, 5, 0);
        const auto &original = expected.get("globals").get("h").get("instance_fields").get("iarObjects").array.at(0);
        if (original.get("type").text == "null")
            check(std::holds_alternative<LslNullObject>(current), "Current null field was rebound");
        else {
            const auto cb = std::get<Delegate>(current);
            check(cb && cb->source_method == "Other(integer)" && !cb->receiving_instance && cb->target == owner,
                  "Current field is not Other");
        }
    }
}

void run(const std::filesystem::path &root, const network::Value &row, unsigned route) {
    const auto name = row.get("name").text, platform = row.get("platform").text;
    const bool field = name.starts_with("field_");
    const auto folder = root / platform / name;
    const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
    const auto source = read(folder / "source.lsl");
    check(framework::sha256_hex(source) == row.get("sourceSha256").text &&
              framework::sha256_hex(read(folder / "metadata.json")) == row.get("metadataSha256").text,
          "Receiver source/metadata changed");
    const auto compiled = compile_lsl(source);
    check(bool(compiled), "Receiver source did not compile");
    std::int64_t clock = 638000000000000000LL;
    unsigned sleeps = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](std::int32_t) { ++sleeps; };
    auto vm = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
    if (route == 3) {
        const auto wire = read(folder / "snapshot.bin"), yobj = read(folder / "original.yobj");
        check(framework::sha256_hex(wire) == row.get("snapshotSha256").text &&
                  framework::sha256_hex(yobj) == row.get("objectSha256").text,
              "Receiver raw/YOBJ changed");
        const auto snapshot = decode_yengine_snapshot(bytes(wire));
        const auto object = decode_yengine_object_code(bytes(yobj));
        check(snapshot && object &&
                  vm->restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *object),
              "Valid receiver LOAD rejected");
        check(sleeps == 0, "Receiver LOAD invoked API");
    } else {
        std::optional<LslCheckpoint> captured;
        for (unsigned step = 0; step < 10000; ++step) {
            const auto result = vm->run(1);
            check(result.error.empty() && result.status != LslRunStatus::Idle,
                  "Receiver faulted/completed before genuine Sleep");
            if (result.status == LslRunStatus::Sleeping) {
                captured = vm->checkpoint();
                break;
            }
        }
        check(captured && sleeps == 1 && captured->script_delegate_resume_pending,
              "Genuine receiver Sleep not captured");
        if (route == 2) {
            captured = vm->persistent_checkpoint();
            check(captured.has_value(), "Genuine persistent receiver capture absent");
        }
        if (!field) {
            unsigned replaced = 0;
            for (auto &caller : captured->call_stack)
                if (caller.function.empty())
                    for (auto &entry : caller.evaluations)
                        if (const auto d = std::get_if<Delegate>(&entry.value);
                            d && *d && (*d)->source_method == "Work(integer)") {
                            entry.value =
                                name.ends_with("_other")
                                    ? LslValue{make_lsl_receiving_script_delegate(
                                          "Other(integer)", "Callback", "integer(integer)", captured->program_hash)}
                                    : LslValue{LslNullObject{}};
                            ++replaced;
                        }
            check(replaced == 1, "Computed source did not retain exactly one Pick delegate journal");
        }
        if (route == 0 && field) {
            // This is the actual normal-source live self-mutation path.
        } else if (route == 0) {
            check(vm->restore_checkpoint(*captured), "Same-owner computed journal replacement rejected");
        } else {
            auto saved = captured;
            check(saved.has_value(), "Receiver persistent capture absent");
            const auto encoded = route == 1 ? encode_lsl_checkpoint(*saved) : encode_persistent_lsl_checkpoint(*saved);
            const auto decoded = decode_lsl_checkpoint(encoded);
            check(decoded.has_value(), "Receiver checkpoint decode rejected");
            vm = std::make_unique<LslInstance>(compiled.program, LslContext{}, host);
            check(vm->restore_checkpoint(*decoded), "Receiver checkpoint restore rejected");
        }
    }
    const auto loaded = vm->checkpoint();
    check(loaded && loaded->script_delegate_resume_pending, "Receiver pending wake metadata lost");
    compare(loaded->globals, metadata.get("after_load"), field, loaded->script_instance_owner);
    const auto &after_load = metadata.get("after_load");
    check(loaded->arrays_heap_usage && loaded->locals_heap_usage &&
              *loaded->arrays_heap_usage == network::osd_integer(after_load.get("arrays_heap_used")) &&
              *loaded->locals_heap_usage == network::osd_integer(after_load.get("locals_heap_used")) &&
              vm->heap_bytes_used() == network::osd_integer(after_load.get("heap_used")),
          "Loaded receiver heap differs");
    std::set<const void *> seen;
    std::function<void(const LslValue &)> owner_check = [&](const LslValue &value) {
        if (const auto d = std::get_if<Delegate>(&value); d && *d)
            check(valid_lsl_script_delegate(**d) && !(*d)->receiving_instance &&
                      (*d)->target == loaded->script_instance_owner && (*d)->program_hash == loaded->program_hash &&
                      (*d)->target->script_source_hash() == loaded->program_hash && !(*d)->native_function.empty(),
                  "Loaded delegate lost actual receiving owner/source helper");
        else if (const auto c = std::get_if<Class>(&value); c && *c && seen.insert(c->get()).second)
            for (const auto &lane : (*c)->instance_arrays)
                for (const auto &field_value : lane)
                    owner_check(field_value);
    };
    for (const auto &value : loaded->globals)
        owner_check(value);
    for (const auto &value : loaded->locals)
        owner_check(value);
    for (const auto &entry : loaded->evaluations)
        owner_check(entry.value);
    for (const auto &caller : loaded->call_stack) {
        for (const auto &value : caller.locals)
            owner_check(value);
        for (const auto &entry : caller.evaluations)
            owner_check(entry.value);
    }
    const auto sleep_count = sleeps;
    clock += 100000000;
    bool failed = false;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = vm->run(1);
        check(sleeps == sleep_count && result.status != LslRunStatus::Sleeping,
              "Receiver or Work/Other Sleep replayed");
        if (result.status == LslRunStatus::Faulted) {
            check(result.error == fault(metadata.get("resume_exception")), "Receiver exact first-wake fault differs");
            failed = true;
            break;
        }
        check(result.status != LslRunStatus::Idle, "Receiver wake incorrectly completed old Work");
    }
    check(failed && !vm->checkpoint(), "Receiver fault did not remain nonrestorable");
    const auto view = vm->inspect_state();
    compare(view.globals, metadata.get("final"), field, view.script_instance_owner);
    check(view.global_heap_bytes == network::osd_integer(metadata.get("final").get("arrays_heap_used")) &&
              view.local_heap_bytes == network::osd_integer(metadata.get("final").get("locals_heap_used")) &&
              view.total_heap_bytes == network::osd_integer(metadata.get("final").get("heap_used")),
          "Receiver fault heap differs");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected frozen phase98 receiver reference root");
        const std::filesystem::path root = argv[1];
        check(framework::sha256_hex(read(root / "verification.json")) ==
                      "d588f978ed9a321c35c76cc85cbf1293cee2ed51a9becb8dad695ab380a06328" &&
                  framework::sha256_hex(read(root / "manifest.json")) ==
                      "b61c2468b5a30609f07ee4e76310517737d01ad95f4bd17348ccacb0fe7d9fd6",
              "Receiver proof changed");
        const auto manifest = network::parse_osd_json(read(root / "manifest.json"));
        for (const auto &[relative, digest] : manifest.get("files").map)
            check(framework::sha256_hex(read(root / relative)) == digest.text,
                  "Receiver published original file changed");
        const auto proof = network::parse_osd_json(read(root / "verification.json"));
        unsigned passed = 0, fresh = 0;
        for (const auto &row : proof.get("cases").array) {
            const auto folder = root / row.get("platform").text / row.get("name").text;
            const auto primary = network::parse_osd_json(read(folder / "metadata.json"));
            const auto imported_text =
                read(root / (row.get("platform").text + "-fresh") / row.get("name").text / "metadata.json");
            check(framework::sha256_hex(imported_text) == row.get("freshMetadataSha256").text,
                  "Receiver FIRST fresh metadata changed");
            const auto imported = network::parse_osd_json(imported_text);
            check(imported.get("imported_capture").boolean &&
                      imported.get("source_hash").text == primary.get("source_hash").text &&
                      network::osd_json(imported.get("initial").get("globals")) ==
                          network::osd_json(primary.get("final").get("globals")) &&
                      imported.get("initial_exception").get("type").text ==
                          primary.get("resume_exception").get("type").text &&
                      imported.get("initial_exception").get("message").text ==
                          primary.get("resume_exception").get("message").text,
                  "Receiver FIRST fresh outcome differs");
            check(framework::sha256_hex(read(folder / "source.lsl")) == row.get("sourceSha256").text &&
                      read(root / (row.get("platform").text + "-fresh") / row.get("name").text / "source.lsl") ==
                          read(folder / "source.lsl"),
                  "Receiver FIRST fresh exact source differs");
            for (const auto key : {"heap_used", "arrays_heap_used", "locals_heap_used"})
                check(imported.get("initial").get(key).kind == network::Value::Kind::Integer &&
                          primary.get("final").get(key).kind == network::Value::Kind::Integer &&
                          network::osd_integer(imported.get("initial").get(key)) ==
                              network::osd_integer(primary.get("final").get(key)),
                      "Receiver FIRST fresh heap differs");
            ++fresh;
            for (unsigned route = 0; route < 4; ++route) {
                try {
                    run(root, row, route);
                    ++passed;
                } catch (const std::exception &error) {
                    std::cout << "FAIL " << row.get("platform").text << '/' << row.get("name").text << '/' << route
                              << ' ' << error.what() << '\n';
                }
            }
        }
        std::cout << "RESULT " << passed << "/32 receiver routes and " << fresh << "/8 original FIRST fresh proofs\n";
        return passed == 32 && fresh == 8 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
