// Isolated malformed portable-record probe. Never executes decoded CLR code.
#define main signature_baseline_main
#include "signature_baseline_v2.inc"
#undef main
#include "opensim/script/yengine_continuation.hpp"
#include <fstream>

namespace {
template <class T> void little(std::string &out, T value) {
    using U = std::make_unsigned_t<T>;
    const auto bits = static_cast<U>(value);
    for (std::size_t i = 0; i < sizeof(T); ++i)
        out.push_back(static_cast<char>((bits >> (8 * i)) & 255));
}

void text_field(std::string &out, const std::string &value) {
    auto size = value.size();
    while (size >= 128) {
        out.push_back(static_cast<char>((size & 127) | 128));
        size >>= 7;
    }
    out.push_back(static_cast<char>(size));
    out += value;
}

std::string record_wire(const YEngineObjectRecord &record, const std::string &file_marker) {
    std::string out(1, static_cast<char>(record.kind));
    text_field(out, file_marker);
    little(out, record.location.line);
    little(out, record.location.column);
    check(record.opcode.has_value(), "Record opcode absent");
    little(out, *record.opcode);
    if (record.kind == YEngineObjectRecordKind::EmitInteger) {
        check(record.integers.size() == 1, "Integer record shape differs");
        little(out, record.integers[0]);
    } else {
        check(record.kind == YEngineObjectRecordKind::EmitString && record.strings.size() == 1,
              "String record shape differs");
        text_field(out, record.strings[0]);
    }
    return out;
}

void write_binary(const std::filesystem::path &path, const std::string &value) {
    std::ofstream stream(path, std::ios::binary);
    stream.write(value.data(), static_cast<std::streamsize>(value.size()));
    check(bool(stream), "Evidence write failed");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 3, "Expected reference root and new evidence directory");
        const std::filesystem::path root = argv[1], evidence = argv[2];
        check(framework::sha256_hex(read(root / "verification.json")) ==
                      "1e4ddf3f9c7bd3e077e2f9e6cf17fdfd60cde8ddabf54961df89abbd65a16822" &&
                  framework::sha256_hex(read(root / "manifest.json")) ==
                      "c1efdc5c416b118cf1c90daa6d625e78fe2ce436cce765cf372dea99f6561d8f",
              "Original authority changed");
        const auto manifest = network::parse_osd_json(read(root / "manifest.json"));
        for (const auto &[relative, digest] : manifest.get("files").map)
            check(framework::sha256_hex(read(root / relative)) == digest.text, "Frozen original file changed");
        const auto proof = network::parse_osd_json(read(root / "verification.json"));
        unsigned healthy = 0, roundtrips = 0, rejected = 0, admitted = 0;
        for (const auto &row : proof.get("cases").array) {
            if (row.get("name").text != "two_local")
                continue;
            path(root / row.get("platform").text / "two_local", row, 3);
            ++healthy;
            const auto folder = root / row.get("platform").text / "two_local";
            const auto source = read(folder / "source.lsl");
            const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
            const auto wire = read(folder / "original.yobj");
            const auto object = decode_yengine_object_code(bytes(wire));
            const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
            check(object && snapshot, "Healthy fixture decode failed");
            const auto continuations = analyze_yengine_continuations(*object);
            const auto &caller = continuations.methods.at("default state_entry");
            const auto &method = object->methods.at("default state_entry");
            std::optional<std::size_t> target;
            for (const auto &[number, call] : caller.calls) {
                if (call.callee != "sdt$Callback:Invoke")
                    continue;
                for (std::size_t i = call.resume_record; i < method.records.size(); ++i) {
                    const auto &record = method.records[i];
                    if (record.kind == YEngineObjectRecordKind::EmitExternalMethod)
                        break;
                    if (record.kind == YEngineObjectRecordKind::EmitInteger && record.opcode == 0x20 &&
                        record.integers == std::vector<std::int32_t>{2}) {
                        check(!target, "Measured integer literal ambiguous");
                        target = i;
                    }
                }
            }
            check(target.has_value(), "Measured literal2 absent");
            const auto &original = method.records[*target];
            auto changed = original;
            changed.kind = YEngineObjectRecordKind::EmitString;
            changed.opcode = 0x18; // ldc.i4.2 supplied to the string-operand overload.
            changed.strings = {"junk"};
            changed.integers.clear();
            changed.floating_bits.reset();
            std::optional<std::size_t> offset;
            std::string old_record, new_record;
            for (const auto &marker : std::vector<std::string>{"", original.location.file}) {
                const auto encoded = record_wire(original, marker);
                const auto found = wire.find(encoded);
                if (found == std::string::npos)
                    continue;
                check(wire.find(encoded, found + 1) == std::string::npos && !offset,
                      "Encoded integer record is not unique");
                offset = found;
                old_record = encoded;
                new_record = record_wire(changed, marker);
                if (original.location.file.empty())
                    break;
            }
            check(offset.has_value(), "Actual original record encoding not located");
            auto mutated_wire = wire;
            mutated_wire.replace(*offset, old_record.size(), new_record);
            const auto decoded = decode_yengine_object_code(bytes(mutated_wire));
            check(decoded && decoded->source_hash == object->source_hash &&
                      decoded->compiled_version == object->compiled_version,
                  "Mutated real wire failed decode or changed source authority");
            const auto &roundtrip = decoded->methods.at("default state_entry").records.at(*target);
            check(roundtrip.kind == YEngineObjectRecordKind::EmitString && roundtrip.opcode == 0x18 &&
                      roundtrip.strings == std::vector<std::string>{"junk"} && roundtrip.integers.empty() &&
                      roundtrip.location.line == original.location.line &&
                      roundtrip.location.column == original.location.column &&
                      decoded->methods.at("default state_entry").records.size() == method.records.size(),
                  "Malformed operand shape did not survive actual wire decode");
            ++roundtrips;
            const auto output = evidence / row.get("platform").text;
            std::filesystem::create_directories(output);
            write_binary(output / "mutated.yobj", mutated_wire);
            write_binary(output / "original-record.bin", old_record);
            write_binary(output / "mutated-record.bin", new_record);
            const auto compiled = compile_lsl(source);
            check(bool(compiled), "Healthy source no longer compiles");
            unsigned sleeps = 0;
            LslHost host;
            host.heap_limit_bytes = 100000000;
            host.clock_ticks = host.monotonic_ticks = [] { return 638000000000000000LL; };
            host.request_sleep = [&](std::int32_t) { ++sleeps; };
            LslInstance vm(compiled.program, {}, host);
            const auto before = vm.checkpoint();
            check(before.has_value(), "Destination baseline absent");
            const auto fingerprint = encode_lsl_checkpoint(*before);
            const bool accepted =
                vm.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *decoded);
            const auto after = vm.checkpoint();
            const bool owner_same = after && after->script_instance_owner == before->script_instance_owner;
            const bool bytes_same = after && encode_lsl_checkpoint(*after) == fingerprint;
            std::cout << "WIRE " << row.get("platform").text << " record=" << *target << " byte_offset=" << *offset
                      << " original_sha256=" << framework::sha256_hex(wire)
                      << " mutated_sha256=" << framework::sha256_hex(mutated_wire) << " decoded=1 admitted=" << accepted
                      << " owner_same=" << owner_same << " bytes_same=" << bytes_same << " api_calls=" << sleeps
                      << '\n';
            check(sleeps == 0 && owner_same, "Import ran API or changed actual receiving owner");
            if (accepted)
                ++admitted;
            else {
                check(bytes_same, "Rejected wire changed destination bytes");
                ++rejected;
            }
        }
        check(healthy == 2 && roundtrips == 2, "Two-host healthy/wire coverage incomplete");
        std::cout << "RESULT healthy=" << healthy << " roundtrips=" << roundtrips << " rejected=" << rejected
                  << " admitted=" << admitted << '\n';
        return rejected == 2 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
