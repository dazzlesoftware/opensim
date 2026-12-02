// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
// Frozen positive oracle and state/owner checks remain unchanged.
#define main phase95_frozen_producer_main
#include "delegate_producers_strict_frozen.inc"
#undef main
#include <algorithm>
#include <functional>

namespace {
using Mutator = std::function<void(YEngineObjectCode &)>;

std::vector<std::size_t> field_operations(YEngineObjectCode &code) {
    auto &records = code.methods.at("default state_entry").records;
    std::optional<std::size_t> invoke;
    for (std::size_t index = 0; index < records.size(); ++index)
        if (records[index].kind == YEngineObjectRecordKind::EmitExternalMethod && records[index].opcode == 0x6f &&
            records[index].strings == std::vector<std::string>{"Invoke", "sdt$Callback", "int"}) {
            check(!invoke, "Field Invoke must be unique in the frozen method");
            invoke = index;
        }
    check(invoke.has_value(), "Frozen field Invoke missing");
    std::vector<std::size_t> result;
    for (auto index = *invoke + 1; index && result.size() < 12;) {
        --index;
        if (records[index].opcode)
            result.insert(result.begin(), index);
    }
    check(result.size() == 12, "Frozen field producer has fewer than twelve operations");
    return result;
}

YEngineObjectRecord &field_operation(YEngineObjectCode &code, std::size_t relative) {
    const auto operations = field_operations(code);
    return code.methods.at("default state_entry").records.at(operations.at(relative));
}

void set_integer(YEngineObjectRecord &record, std::int32_t value) {
    record.kind = YEngineObjectRecordKind::EmitInteger;
    record.opcode = 0x20;
    record.integers = {value};
    record.strings.clear();
}

void rejected_atomically(const std::filesystem::path &folder, const Mutator &mutate, const std::string &label) {
    const auto source = read(folder / "source.lsl");
    const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
    const auto wire = read(folder / "snapshot.bin");
    const auto object_wire = read(folder / "original.yobj");
    const auto snapshot = decode_yengine_snapshot(bytes(wire));
    auto object = decode_yengine_object_code(bytes(object_wire));
    check(snapshot && object, "Frozen field original decode failed");
    mutate(*object);
    const auto compiled = compile_lsl(source);
    check(bool(compiled), "Frozen field native source did not compile");
    unsigned sleeps = 0;
    std::int64_t clock = 638000000000000000LL;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](std::int32_t) { ++sleeps; };
    LslInstance vm(compiled.program, {}, host);
    const auto before = vm.checkpoint();
    check(before.has_value(), label + ": fresh receiver checkpoint unavailable");
    const auto original_bytes = encode_lsl_checkpoint(*before);
    check(!vm.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *object),
          label + ": mutated original field producer was admitted");
    const auto after = vm.checkpoint();
    check(after && encode_lsl_checkpoint(*after) == original_bytes && sleeps == 0 &&
              after->script_instance_owner == before->script_instance_owner,
          label + ": rejected field producer changed receiver state/owner or replayed source");
}

std::vector<std::pair<std::string, Mutator>> mutations() {
    return {
        {"global-name",
         [](auto &code) {
             const auto found = std::ranges::find(code.globals, std::string("h"), &YEngineObjectGlobal::name);
             check(found != code.globals.end(), "Frozen h global missing");
             found->name = "different_h";
         }},
        {"global-lane",
         [](auto &code) {
             const auto found = std::ranges::find(code.globals, std::string("h"), &YEngineObjectGlobal::name);
             check(found != code.globals.end(), "Frozen h global missing");
             found->type = "iarObjects";
         }},
        {"global-index", [](auto &code) { set_integer(field_operation(code, 3), 1); }},
        {"global-bank", [](auto &code) { field_operation(code, 2).strings.back() = "iarObjects"; }},
        {"global-element-type", [](auto &code) { field_operation(code, 4).strings = {"object"}; }},
        {"instance-field-owner", [](auto &code) { field_operation(code, 5).strings = {"object", "instVars"}; }},
        {"field-bank", [](auto &code) { field_operation(code, 6).strings.back() = "iarSDTIntfObjs"; }},
        {"field-index", [](auto &code) { set_integer(field_operation(code, 7), 1); }},
        {"field-element-type", [](auto &code) { field_operation(code, 8).strings = {"sdtclobj"}; }},
        {"delegate-cast", [](auto &code) { field_operation(code, 9).strings = {"sdt$Other"}; }},
        {"invoke-return-ABI", [](auto &code) { field_operation(code, 11).strings.back() = "string"; }},
        {"literal-argument", [](auto &code) { set_integer(field_operation(code, 10), 4); }},
        {"class-object-width", [](auto &code) { ++code.types.at("Holder").instance_sizes[5]; }},
        {"class-other-lane-width", [](auto &code) { ++code.types.at("Holder").instance_sizes[3]; }},
        {"class-index", [](auto &code) { code.types.at("Holder").index += 7; }},
        {"receiver-instance",
         [](auto &code) {
             const auto &locals = code.methods.at("default state_entry").locals;
             std::optional<std::int32_t> heap;
             for (const auto &[number, local] : locals)
                 if (local.name.find("curHeap") != std::string::npos) {
                     check(!heap, "Frozen heap local is ambiguous");
                     heap = number;
                 }
             check(heap.has_value(), "Frozen heap local missing");
             auto &operation = field_operation(code, 0);
             operation.kind = YEngineObjectRecordKind::EmitLocal;
             operation.opcode = static_cast<std::int16_t>(0xfe0c);
             operation.integers = {*heap};
             operation.strings.clear();
         }},
    };
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected frozen phase93 reference root");
        const std::filesystem::path root = argv[1];
        check(framework::sha256_hex(read(root / "verification.json")) ==
                      "9ae0c0e941acf11615b208d138b3e1fb2324f5d3ce85d9f5dda20134f3684e79" &&
                  framework::sha256_hex(read(root / "manifest.json")) ==
                      "c750f7d34dd3410151931b1db43b0d82433e4e0ae45ee7dd55dbe1d4c0d17613",
              "Frozen field proof/manifest changed");
        const auto manifest = network::parse_osd_json(read(root / "manifest.json"));
        for (const auto &[relative, hash] : manifest.get("files").map)
            check(framework::sha256_hex(read(root / relative)) == hash.text, "Published field proof file changed");
        const auto proof = network::parse_osd_json(read(root / "verification.json"));
        unsigned positive = 0, negative = 0;
        for (const auto &row : proof.get("cases").array) {
            if (row.get("name").text != "class_field")
                continue;
            const auto folder = root / row.get("platform").text / "class_field";
            path(folder, row, 3); // Source-bound original positive, including wake/owner/heap checks.
            ++positive;
            for (const auto &[label, mutate] : mutations()) {
                rejected_atomically(folder, mutate, row.get("platform").text + "/" + label);
                ++negative;
            }
        }
        check(positive == 2 && negative == 32, "Required field admission coverage missing");
        std::cout << "PASS2 source-bound original field continuations +32 atomic producer admission rejects\n";
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
