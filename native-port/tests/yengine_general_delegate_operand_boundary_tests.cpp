// Real-wire constant/load grammar and physical/logical local mapping controls.
#define main signature_baseline_main
#include "signature_baseline_v2.inc"
#undef main
#include <fstream>

int main(int argc, char **argv) {
    try {
        check(argc == 3, "Expected original reference root and generated-wire root");
        const std::filesystem::path root = argv[1], generated = argv[2];
        check(framework::sha256_hex(read(root / "verification.json")) ==
                      "1e4ddf3f9c7bd3e077e2f9e6cf17fdfd60cde8ddabf54961df89abbd65a16822" &&
                  framework::sha256_hex(read(root / "manifest.json")) ==
                      "c1efdc5c416b118cf1c90daa6d625e78fe2ce436cce765cf372dea99f6561d8f",
              "Original reference authority changed");
        const auto proof = network::parse_osd_json(read(root / "verification.json"));
        const auto manifest = network::parse_osd_json(read(generated / "manifest.json"));
        unsigned healthy = 0, positive = 0, negative = 0, failures = 0;
        std::set<std::pair<std::string, std::string>> checked;
        for (const auto &test : manifest.get("cases").array) {
            const auto platform = test.get("platform").text, fixture = test.get("fixture").text;
            const auto folder = root / platform / fixture;
            if (checked.emplace(platform, fixture).second) {
                const network::Value *row = nullptr;
                for (const auto &candidate : proof.get("cases").array)
                    if (candidate.get("platform").text == platform && candidate.get("name").text == fixture) {
                        check(!row, "Original row ambiguous");
                        row = &candidate;
                    }
                check(row, "Original reference row absent");
                path(folder, *row, 3); // A genuine import must work before controls are counted.
                ++healthy;
            }
            const auto label = platform + '/' + fixture + '/' + test.get("label").text;
            try {
                const auto source = read(folder / "source.lsl");
                const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
                const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
                const auto wire = read(generated / test.get("file").text);
                check(framework::sha256_hex(wire) == test.get("sha256").text, "Generated wire hash changed");
                const auto object = decode_yengine_object_code(bytes(wire));
                check(snapshot && object, "Real wire decode failed");
                const auto &record =
                    object->methods.at("default state_entry")
                        .records.at(static_cast<std::size_t>(network::osd_integer(test.get("target"))));
                check(static_cast<int>(record.kind) == network::osd_integer(test.get("kind")) && record.opcode &&
                          static_cast<std::uint16_t>(*record.opcode) == network::osd_integer(test.get("opcode")),
                      "Wire target kind/opcode did not survive decoder");
                check(record.integers.size() == test.get("integers").array.size() &&
                          record.strings.size() == test.get("strings").array.size(),
                      "Wire target operand cardinality changed");
                for (std::size_t i = 0; i < record.integers.size(); ++i)
                    check(record.integers[i] == network::osd_integer(test.get("integers").array[i]),
                          "Wire int changed");
                for (std::size_t i = 0; i < record.strings.size(); ++i)
                    check(record.strings[i] == test.get("strings").array[i].text, "Wire string changed");
                const auto compiled = compile_lsl(source);
                check(bool(compiled), "Original source no longer compiles");
                std::int64_t clock = 638000000000000000LL;
                unsigned sleeps = 0;
                LslHost host;
                host.heap_limit_bytes = 100000000;
                host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
                host.request_sleep = [&](std::int32_t) { ++sleeps; };
                LslInstance vm(compiled.program, {}, host);
                const auto before = vm.checkpoint();
                check(before.has_value(), "Destination checkpoint absent");
                const auto fingerprint = encode_lsl_checkpoint(*before);
                const bool admitted =
                    vm.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *object);
                const auto after = vm.checkpoint();
                check(after && after->script_instance_owner == before->script_instance_owner && sleeps == 0,
                      "Admission changed actual owner or executed API");
                check(admitted == test.get("accepted").boolean,
                      admitted ? "Malformed real wire admitted" : "Valid reader-normalized wire rejected");
                if (!admitted) {
                    check(encode_lsl_checkpoint(*after) == fingerprint, "Rejection changed destination bytes");
                    ++negative;
                } else {
                    state(vm, *after, metadata.get("after_load"), fixture);
                    clock += 100000000;
                    bool idle = false;
                    for (unsigned step = 0; step < 10000; ++step) {
                        const auto result = vm.run(1);
                        check(result.error.empty() && result.status != LslRunStatus::Sleeping && sleeps == 0,
                              "Accepted wire replayed API/body or faulted: " + result.error);
                        if (result.status == LslRunStatus::Idle) {
                            idle = true;
                            break;
                        }
                    }
                    check(idle && vm.checkpoint().has_value(), "Accepted wire did not terminate");
                    state(vm, *vm.checkpoint(), metadata.get("final"), fixture);
                    check(vm.run(1).status == LslRunStatus::Idle && sleeps == 0, "Accepted event replayed");
                    ++positive;
                }
                std::cout << "PASS " << label << '\n';
            } catch (const std::exception &error) {
                ++failures;
                std::cout << "FAIL " << label << ' ' << error.what() << '\n';
            }
        }
        std::cout << "RESULT healthy=" << healthy << " positive=" << positive << "/30 negative=" << negative
                  << "/68 failures=" << failures << '\n';
        return healthy == 4 && positive == 30 && negative == 68 && failures == 0 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
