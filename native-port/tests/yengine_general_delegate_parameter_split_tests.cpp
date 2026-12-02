// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_script_delegate.hpp"
#include "opensim/script/yengine_object_code.hpp"
#include <iostream>
using namespace utf16_test;

namespace {
using Delegate = std::shared_ptr<const LslScriptDelegate>;

std::span<const std::uint8_t> bytes(const std::string &s) {
    return {reinterpret_cast<const std::uint8_t *>(s.data()), s.size()};
}

std::string fault(const network::Value &value) {
    auto type = value.get("type").text;
    if (type.starts_with("System."))
        type.erase(0, 7);
    return type + ": " + value.get("message").text;
}

void globals(const std::vector<LslValue> &values, const network::Value &expected) {
    const std::array<std::string_view, 4> names{"calls", "otherCalls", "result", "after"};
    check(values.size() == names.size(), "Split parameter global count differs");
    for (std::size_t i = 0; i < names.size(); ++i)
        check(std::holds_alternative<std::int32_t>(values[i]) &&
                  std::get<std::int32_t>(values[i]) ==
                      network::osd_integer(expected.get("globals").get(names[i]).get("value")),
              "Split parameter counter differs");
}

void one(const std::filesystem::path &root, const network::Value &row) {
    const auto name = row.get("name").text, platform = row.get("platform").text;
    const auto folder = root / platform / name;
    const auto source = read(folder / "source.lsl");
    const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
    const auto fresh_text = read(root / (platform + "-fresh") / name / "metadata.json");
    check(framework::sha256_hex(source) == row.get("sourceSha256").text &&
              framework::sha256_hex(read(folder / "metadata.json")) == row.get("metadataSha256").text &&
              framework::sha256_hex(fresh_text) == row.get("freshMetadataSha256").text,
          "Split source/metadata provenance differs");
    const auto fresh = network::parse_osd_json(fresh_text);
    check(fresh.get("imported_capture").boolean && fresh.get("source_hash").text == metadata.get("source_hash").text &&
              network::osd_json(fresh.get("initial").get("globals")) ==
                  network::osd_json(metadata.get("final").get("globals")) &&
              fresh.get("initial_exception").get("type").text == metadata.get("resume_exception").get("type").text &&
              fresh.get("initial_exception").get("message").text ==
                  metadata.get("resume_exception").get("message").text,
          "Split FIRST original fresh resume differs");
    const auto wire = read(folder / "snapshot.bin"), yobj = read(folder / "original.yobj");
    check(framework::sha256_hex(wire) == row.get("snapshotSha256").text &&
              framework::sha256_hex(yobj) == row.get("objectSha256").text,
          "Split original wire/YOBJ changed");
    const auto snapshot = decode_yengine_snapshot(bytes(wire));
    const auto object = decode_yengine_object_code(bytes(yobj));
    const auto compiled = compile_lsl(source);
    check(snapshot && object && compiled, "Split source/raw decode failed");
    std::int64_t clock = 638000000000000000LL;
    unsigned sleeps = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](std::int32_t) { ++sleeps; };
    LslInstance vm(compiled.program, {}, host);
    check(vm.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *object),
          "Valid split parameter LOAD rejected");
    check(sleeps == 0, "Split LOAD executed API");
    const auto cp = vm.checkpoint();
    check(cp && cp->call_stack.size() == 2 && cp->script_delegate_resume_pending,
          "Split captured frame/pending metadata lost");
    globals(cp->globals, metadata.get("after_load"));
    const auto caller = std::get_if<Delegate>(&cp->call_stack[0].locals.at(0));
    check(caller && *caller && (*caller)->source_method == "Work(integer)" &&
              (*caller)->target == cp->script_instance_owner,
          "Split caller source local no longer holds Work");
    const auto &parameter = cp->call_stack[1].locals.at(0);
    if (name == "parameter_other") {
        const auto cb = std::get_if<Delegate>(&parameter);
        check(cb && *cb && *cb != *caller && (*cb)->source_method == "Other(integer)" &&
                  (*cb)->target == cp->script_instance_owner,
              "Split current parameter was folded into caller Work");
    } else
        check(std::holds_alternative<LslNullObject>(parameter), "Split null parameter was rebound to caller Work");
    clock += 100000000;
    bool failed = false;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = vm.run(1);
        check(sleeps == 0 && result.status != LslRunStatus::Sleeping, "Split wake replayed Work/Other Sleep");
        if (result.status == LslRunStatus::Faulted) {
            check(result.error == fault(metadata.get("resume_exception")), "Split first-wake fault differs");
            failed = true;
            break;
        }
        check(result.status != LslRunStatus::Idle, "Split wake incorrectly completed saved Work");
    }
    check(failed && !vm.checkpoint(), "Split fault did not remain nonrestorable");
    const auto view = vm.inspect_state();
    globals(view.globals, metadata.get("final"));
    check(view.global_heap_bytes == network::osd_integer(metadata.get("final").get("arrays_heap_used")) &&
              view.local_heap_bytes == network::osd_integer(metadata.get("final").get("locals_heap_used")) &&
              view.total_heap_bytes == network::osd_integer(metadata.get("final").get("heap_used")),
          "Split fault heap differs");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected frozen phase97 split reference root");
        const std::filesystem::path root = argv[1];
        check(framework::sha256_hex(read(root / "verification.json")) ==
                      "7ea0f1eecdbdceea3d068972a5534fcf0a799b7015e29f31af9a5f46426009bb" &&
                  framework::sha256_hex(read(root / "manifest.json")) ==
                      "6bd0b0df8e541ce49d0d3c3e85b8722bf8cff0082506d1f2604f9d8ad3b951b8",
              "Split authority changed");
        const auto manifest = network::parse_osd_json(read(root / "manifest.json"));
        for (const auto &[relative, digest] : manifest.get("files").map)
            check(framework::sha256_hex(read(root / relative)) == digest.text, "Split published original file changed");
        const auto proof = network::parse_osd_json(read(root / "verification.json"));
        unsigned passed = 0;
        for (const auto &row : proof.get("cases").array) {
            one(root, row);
            ++passed;
        }
        check(passed == 4, "Split parameter coverage incomplete");
        std::cout << "PASS4 split parameter valid LOAD/first-wake faults +4 original FIRST fresh proofs\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
