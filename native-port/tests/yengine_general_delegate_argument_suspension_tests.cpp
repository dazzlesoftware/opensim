// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#define main strict_producers_baseline_main
#include "computed_order_baseline.inc"
#undef main
#include "opensim/script/yengine_continuation.hpp"

namespace {
void controls(const std::filesystem::path &root, const network::Value &row, unsigned &healthy, unsigned &rejections) {
    const auto name = row.get("name").text;
    const auto folder = root / row.get("platform").text / name;
    // Actual healthy LOAD and wake must pass before any mutation is counted.
    path(folder, row, 3);
    ++healthy;
    const auto source = read(folder / "source.lsl");
    const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
    const auto raw_wire = read(folder / "snapshot.bin"), object_wire = read(folder / "original.yobj");
    const auto snapshot = decode_yengine_snapshot(bytes(raw_wire));
    const auto object = decode_yengine_object_code(bytes(object_wire));
    check(snapshot && object, "Guard fixture decode failed");
    const auto analyzed = analyze_yengine_continuations(*object);
    const auto &caller = analyzed.methods.at("default state_entry");
    const YEngineSavedSlot *temporary = nullptr;
    for (const auto &slot : caller.slots)
        if (slot.role == YEngineSavedRole::Temporary && slot.type == "sdt$Callback") {
            check(!temporary, "Ambiguous source delegate temporary");
            temporary = &slot;
        }
    check(temporary && temporary->definition_records.size() == 1, "Expected unique measured typed temporary");
    const auto definition = temporary->definition_records.at(0);
    const auto reject = [&](const std::string &label, const std::function<void(YEngineObjectCode &)> &mutate) {
        auto changed = *object;
        mutate(changed);
        const auto compiled = compile_lsl(source);
        check(bool(compiled), "Healthy guard source no longer compiles");
        unsigned sleeps = 0;
        LslHost host;
        host.heap_limit_bytes = 100000000;
        host.clock_ticks = host.monotonic_ticks = [] { return 638000000000000000LL; };
        host.request_sleep = [&](std::int32_t) { ++sleeps; };
        LslInstance vm(compiled.program, {}, host);
        const auto before = vm.checkpoint();
        check(before.has_value(), "Guard baseline checkpoint absent");
        const auto fingerprint = encode_lsl_checkpoint(*before);
        check(!vm.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, changed),
              "Malformed source producer admitted: " + label);
        const auto after = vm.checkpoint();
        check(after && after->script_instance_owner == before->script_instance_owner &&
                  encode_lsl_checkpoint(*after) == fingerprint && sleeps == 0,
              "Rejected producer mutated receiving VM or replayed API: " + label);
        ++rejections;
    };
    const auto duplicate_store = [&](YEngineObjectCode &changed) {
        auto &method = changed.methods.at("default state_entry");
        auto store = method.records.at(definition);
        auto load = store;
        load.opcode = static_cast<std::int16_t>(0xfe0c);
        const std::array<YEngineObjectRecord, 2> operations{load, store};
        const auto position = definition + 1;
        method.records.insert(method.records.begin() + static_cast<std::ptrdiff_t>(position), operations.begin(),
                              operations.end());
        for (auto &[label, index] : method.label_records)
            if (index >= position)
                index += operations.size();
    };
    reject("typed local declaration", [&](auto &changed) {
        auto &method = changed.methods.at("default state_entry");
        method.locals.at(temporary->number).type = "object";
        bool found = false;
        for (auto &record : method.records)
            if (record.kind == YEngineObjectRecordKind::DeclareLocal &&
                record.integers == std::vector<std::int32_t>{temporary->number}) {
                check(record.strings.size() == 2, "Local declaration ABI changed");
                record.strings[1] = "object";
                found = true;
            }
        check(found, "Typed local declaration absent");
    });
    reject("duplicate completed delegate store", duplicate_store);
    if (name == "argument_sleep") {
        auto changed = *snapshot;
        auto slots_node = std::make_shared<YEngineManagedValue>(*changed.managed_frames.at(0).slots);
        auto &values = std::get<YEngineManagedArray>(slots_node->value);
        YEngineManagedRef instance;
        for (const auto &value : values)
            if (value && value->kind == YEngineManagedValue::Kind::Instance)
                instance = value;
        check(bool(instance), "Pending Pick Instance absent");
        auto premature = std::make_shared<YEngineManagedValue>();
        premature->kind = YEngineManagedValue::Kind::Delegate;
        premature->value = YEngineManagedDelegate{"Work(integer)", "Callback", instance};
        values.at(temporary->index) = premature;
        changed.managed_frames.at(0).slots = slots_node;
        const auto compiled = compile_lsl(source);
        check(bool(compiled), "Pending Pick guard source failed");
        unsigned sleeps = 0;
        LslHost host;
        host.heap_limit_bytes = 100000000;
        host.clock_ticks = host.monotonic_ticks = [] { return 638000000000000000LL; };
        host.request_sleep = [&](std::int32_t) { ++sleeps; };
        LslInstance vm(compiled.program, {}, host);
        const auto before = vm.checkpoint();
        check(before.has_value(), "Pending Pick guard baseline absent");
        const auto fingerprint = encode_lsl_checkpoint(*before);
        check(!vm.restore_yengine_snapshot(changed, metadata.get("source_hash").text, source, *object),
              "Pending Pick accepted premature delegate result");
        const auto after = vm.checkpoint();
        check(after && after->script_instance_owner == before->script_instance_owner &&
                  encode_lsl_checkpoint(*after) == fingerprint && sleeps == 0,
              "Premature Pick rejection changed VM or invoked API");
        ++rejections;
    }
    const auto &records = object->methods.at("default state_entry").records;
    std::optional<std::size_t> arg_call;
    for (std::size_t index = 0; index < records.size(); ++index)
        if (records[index].kind == YEngineObjectRecordKind::EmitInternalMethod &&
            records[index].strings == std::vector<std::string>{"Arg()"}) {
            check(!arg_call, "Arg call ambiguous");
            arg_call = index;
        }
    check(arg_call && *arg_call > 0 && *arg_call + 1 < records.size(), "Arg producer absent");
    reject("Arg source helper", [&](auto &changed) {
        changed.methods.at("default state_entry").records.at(*arg_call).strings[0] = "Missing()";
    });
    reject("actual Arg call coordinate",
           [&](auto &changed) { ++changed.methods.at("default state_entry").records.at(*arg_call).location.column; });
    reject("Arg return store coordinate", [&](auto &changed) {
        ++changed.methods.at("default state_entry").records.at(*arg_call + 1).location.column;
    });
    reject("Arg Instance role", [&](auto &changed) {
        auto &record = changed.methods.at("default state_entry").records.at(*arg_call - 1);
        for (const auto &slot : caller.slots)
            if (slot.role == YEngineSavedRole::Heap) {
                record.integers = {slot.number};
                return;
            }
        throw std::runtime_error("Heap local absent");
    });
    auto &body = object->methods.at("default state_entry");
    if (false) {
        const auto creation = definition - 2;
        check(body.records.at(creation).strings.front() == "GetScriptMethodDelegate", "Measured creation chain moved");
        reject("GetScriptMethodDelegate helper", [&](auto &changed) {
            changed.methods.at("default state_entry").records.at(creation).strings[0] = "MissingDelegateHelper";
        });
        reject("bound source method", [&](auto &changed) {
            changed.methods.at("default state_entry").records.at(creation - 3).strings[0] = "Missing(integer)";
        });
        reject("bound source coordinate", [&](auto &changed) {
            ++changed.methods.at("default state_entry").records.at(creation).location.column;
        });
        reject("binding target Instance role", [&](auto &changed) {
            auto &record = changed.methods.at("default state_entry").records.at(creation - 1);
            for (const auto &slot : caller.slots)
                if (slot.role == YEngineSavedRole::Heap) {
                    record.integers = {slot.number};
                    return;
                }
            throw std::runtime_error("Heap local absent");
        });
    } else {
        check(body.records.at(definition - 1).strings == std::vector<std::string>{"Pick()"},
              "Measured computed producer moved");
        reject("computed source helper", [&](auto &changed) {
            changed.methods.at("default state_entry").records.at(definition - 1).strings[0] = "Missing()";
        });
        reject("computed return ABI", [&](auto &changed) { changed.methods.at("Pick()").return_type = "int"; });
        reject("computed source coordinate", [&](auto &changed) {
            ++changed.methods.at("default state_entry").records.at(definition - 1).location.column;
        });
        reject("computed Instance role", [&](auto &changed) {
            auto &record = changed.methods.at("default state_entry").records.at(definition - 2);
            for (const auto &slot : caller.slots)
                if (slot.role == YEngineSavedRole::Heap) {
                    record.integers = {slot.number};
                    return;
                }
            throw std::runtime_error("Heap local absent");
        });
    }
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected frozen phase103 reference root");
        const std::filesystem::path root = argv[1];
        check(framework::sha256_hex(read(root / "verification.json")) ==
                  "34b8421b3ab716ad8e87790ca2cd0ac2bc02d7d26428e90cdb9beeb10c83d98f",
              "Original proof changed");
        const auto proof = network::parse_osd_json(read(root / "verification.json"));
        unsigned healthy = 0, rejections = 0;
        for (const auto &row : proof.get("cases").array)
            if (row.get("name").text == "argument_sleep")
                controls(root, row, healthy, rejections);
        check(healthy == 2 && rejections == 22, "Required healthy/rejection controls incomplete");
        std::cout << "PASS2 healthy unfinished receiver imports and22 source producer rejection controls\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
