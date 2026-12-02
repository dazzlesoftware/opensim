// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#define main signature_baseline_main
#include "signature_baseline_v2.inc"
#undef main
#include "opensim/script/yengine_continuation.hpp"

namespace {
void controls(const std::filesystem::path &root, const network::Value &row, unsigned &healthy, unsigned &rejected) {
    const auto name = row.get("name").text;
    const auto folder = root / row.get("platform").text / name;
    std::cout << "HEALTHY " << row.get("platform").text << '/' << name << std::endl;
    // Do not count rejection controls until this exact genuine import wakes.
    path(folder, row, 3);
    ++healthy;
    const auto source = read(folder / "source.lsl");
    const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
    const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
    const auto object = decode_yengine_object_code(bytes(read(folder / "original.yobj")));
    check(snapshot && object, "Typed control fixture decode failed");
    const auto analyzed = analyze_yengine_continuations(*object);
    const auto &caller = analyzed.methods.at("default state_entry");
    const auto &method = object->methods.at("default state_entry");
    const YEngineCallContinuation *continuation = nullptr;
    for (const auto &[number, call] : caller.calls)
        if (call.kind == YEngineContinuationKind::ExternalCall && call.callee == "sdt$Callback:Invoke") {
            check(!continuation, "Ambiguous measured Invoke continuation");
            continuation = &call;
        }
    check(continuation, "Measured Invoke continuation absent");
    std::vector<std::size_t> operations;
    for (std::size_t index = continuation->resume_record; index < method.records.size(); ++index) {
        const auto &record = method.records[index];
        if (!record.opcode) {
            check(record.kind == YEngineObjectRecordKind::DeclareLocal, "Unexpected Invoke boundary");
            continue;
        }
        operations.push_back(index);
        if (record.kind == YEngineObjectRecordKind::EmitExternalMethod)
            break;
    }
    check(!operations.empty(), "Invoke operations absent");
    const auto invoke = operations.back();
    check(method.records[invoke].strings.size() >= 2 && method.records[invoke].strings[0] == "Invoke",
          "Actual Invoke operand changed");
    const auto [callee, abi] = signature(name);
    const auto compiled = compile_lsl(source);
    check(bool(compiled), "Healthy typed source no longer compiles");
    const auto reject = [&](const std::string &label, const std::function<void(YEngineObjectCode &)> &mutate) {
        auto changed = *object;
        mutate(changed);
        unsigned sleeps = 0;
        LslHost host;
        host.heap_limit_bytes = 100000000;
        host.clock_ticks = host.monotonic_ticks = [] { return 638000000000000000LL; };
        host.request_sleep = [&](std::int32_t) { ++sleeps; };
        LslInstance vm(compiled.program, {}, host);
        const auto before = vm.checkpoint();
        check(before.has_value(), "Typed negative baseline checkpoint absent");
        const auto owner = before->script_instance_owner;
        const auto fingerprint = encode_lsl_checkpoint(*before);
        check(!vm.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, changed),
              name + ": malformed typed import admitted: " + label);
        const auto after = vm.checkpoint();
        check(after && after->script_instance_owner == owner && encode_lsl_checkpoint(*after) == fingerprint &&
                  sleeps == 0,
              name + ": rejected import changed VM/owner or executed API: " + label);
        ++rejected;
    };
    reject("actual Invoke method", [&](auto &changed) {
        changed.methods.at("default state_entry").records.at(invoke).strings[0] = "WrongInvoke";
    });
    reject("actual Invoke declaring type", [&](auto &changed) {
        changed.methods.at("default state_entry").records.at(invoke).strings[1] = "sdt$WrongCallback";
    });
    reject("actual Invoke parameter ABI", [&](auto &changed) {
        auto &strings = changed.methods.at("default state_entry").records.at(invoke).strings;
        if (strings.size() == 2)
            strings.push_back("int");
        else
            strings[2] = strings[2] == "int" ? "string" : "int";
    });
    reject("actual Invoke source coordinate",
           [&](auto &changed) { ++changed.methods.at("default state_entry").records.at(invoke).location.column; });
    reject("delegate typedef kind", [&](auto &changed) { changed.types.at("Callback").kind = 2; });
    reject("delegate typedef return", [&](auto &changed) { changed.types.at("Callback").return_type = "void"; });
    reject("delegate typedef argument", [&](auto &changed) {
        auto &arguments = changed.types.at("Callback").argument_types;
        if (arguments.empty())
            arguments.push_back("integer");
        else
            arguments[0] = arguments[0] == "integer" ? "string" : "integer";
    });
    reject("actual callee return storage", [&](auto &changed) { changed.methods.at(callee).return_type = "void"; });
    const auto heap = std::ranges::find_if(caller.slots, [](const auto &slot) {
        return slot.role == YEngineSavedRole::Heap && slot.storage == YEngineSavedStorage::Local;
    });
    check(heap != caller.slots.end(), "Measured caller heap slot absent");
    reject("receiver load uses wrong saved role", [&](auto &changed) {
        changed.methods.at("default state_entry").records.at(operations.front()).integers = {heap->number};
    });

    const auto mutate_bits = [&](std::size_t record) {
        reject("argument double bits", [&](auto &changed) {
            auto &bits = changed.methods.at("default state_entry").records.at(record).floating_bits;
            check(bits.has_value(), "Measured argument double bits absent");
            *bits ^= 1;
        });
    };
    const auto mutate_coordinate = [&](std::size_t record, const std::string &label) {
        reject(label,
               [&](auto &changed) { ++changed.methods.at("default state_entry").records.at(record).location.column; });
    };
    if (name == "float_global" || name == "two_local" || name == "vector_local" || name == "rotation_global") {
        const auto number = std::ranges::find_if(
            operations, [&](auto index) { return method.records[index].kind == YEngineObjectRecordKind::EmitDouble; });
        check(number != operations.end(), "Measured direct double absent");
        mutate_bits(*number);
        mutate_coordinate(*number, "direct argument coordinate");
        if (name == "two_local") {
            const auto integer = std::ranges::find_if(operations, [&](auto index) {
                return method.records[index].kind == YEngineObjectRecordKind::EmitInteger;
            });
            check(integer != operations.end(), "Second integer argument absent");
            reject("second argument integer", [&](auto &changed) {
                changed.methods.at("default state_entry").records.at(*integer).integers = {3};
            });
        } else if (name == "vector_local" || name == "rotation_global") {
            const auto constructor = std::ranges::find_if(operations, [&](auto index) {
                return method.records[index].kind == YEngineObjectRecordKind::EmitConstructor;
            });
            check(constructor != operations.end(), "Argument vector/rotation constructor absent");
            reject("vector/rotation constructor", [&](auto &changed) {
                changed.methods.at("default state_entry").records.at(*constructor).strings[0] = "lslint";
            });
        }
    } else if (name == "string_local") {
        const auto text = std::ranges::find_if(
            operations, [&](auto index) { return method.records[index].kind == YEngineObjectRecordKind::EmitString; });
        check(text != operations.end(), "Direct string argument absent");
        reject("argument string text", [&](auto &changed) {
            changed.methods.at("default state_entry").records.at(*text).strings[0] = "different";
        });
        mutate_coordinate(*text, "direct string coordinate");
    } else if (name == "key_global" || name == "list_local") {
        const auto type = name == "key_global" ? "string" : "lsllist";
        const YEngineSavedSlot *saved = nullptr;
        for (const auto &slot : caller.slots)
            if (slot.role == YEngineSavedRole::Temporary && slot.type == type) {
                check(!saved, "Ambiguous measured key/list temporary");
                saved = &slot;
            }
        check(saved && saved->storage == YEngineSavedStorage::Local && saved->definition_records.size() == 1,
              "Measured key/list temporary absent");
        const auto definition = saved->definition_records[0];
        check(definition > 0 && definition < continuation->label_record, "Key/list producer not completed");
        reject("retained argument slot type", [&](auto &changed) {
            auto &body = changed.methods.at("default state_entry");
            body.locals.at(saved->number).type = "object";
            for (auto &record : body.records)
                if (record.kind == YEngineObjectRecordKind::DeclareLocal &&
                    record.integers == std::vector<std::int32_t>{saved->number}) {
                    check(record.strings.size() == 2, "Typed temporary declaration shape changed");
                    record.strings[1] = "object";
                }
        });
        mutate_coordinate(definition, "retained argument store coordinate");
        reject("duplicate retained argument store", [&](auto &changed) {
            auto &body = changed.methods.at("default state_entry");
            auto load = body.records.at(definition);
            load.opcode = static_cast<std::int16_t>(0xfe0c);
            const std::array<YEngineObjectRecord, 2> duplicate{load, body.records.at(definition)};
            const auto position = definition + 1;
            body.records.insert(body.records.begin() + static_cast<std::ptrdiff_t>(position), duplicate.begin(),
                                duplicate.end());
            for (auto &[label, index] : body.label_records)
                if (index >= position)
                    index += duplicate.size();
        });
        if (name == "key_global") {
            check(definition >= 5, "Key producer prefix absent");
            const auto instance = definition - 5, bank = definition - 3, index = definition - 2;
            check(method.records[bank].strings.back() == "iarStrings", "Measured key bank moved");
            mutate_coordinate(instance, "key first Instance coordinate");
            mutate_coordinate(bank, "key producer bank coordinate");
            reject("key producer global bank", [&](auto &changed) {
                changed.methods.at("default state_entry").records.at(bank).strings.back() = "iarObjects";
            });
            reject("key producer global index", [&](auto &changed) {
                changed.methods.at("default state_entry").records.at(index).integers = {999};
            });
        } else {
            check(definition >= 15, "List producer prefix absent");
            const auto allocation = definition - 15;
            check(method.records[allocation].kind == YEngineObjectRecordKind::EmitInteger &&
                      method.records[definition - 1].kind == YEngineObjectRecordKind::EmitConstructor,
                  "Measured list producer moved");
            mutate_coordinate(allocation, "list allocation coordinate");
            reject("list array length", [&](auto &changed) {
                changed.methods.at("default state_entry").records.at(allocation).integers = {3};
            });
            reject("list argument constructor", [&](auto &changed) {
                changed.methods.at("default state_entry").records.at(definition - 1).strings[0] = "lslvec";
            });
            const auto text = std::ranges::find_if(
                method.records.begin() + static_cast<std::ptrdiff_t>(allocation),
                method.records.begin() + static_cast<std::ptrdiff_t>(definition),
                [](const auto &record) { return record.kind == YEngineObjectRecordKind::EmitString; });
            check(text != method.records.begin() + static_cast<std::ptrdiff_t>(definition), "List string leaf absent");
            const auto text_index = static_cast<std::size_t>(text - method.records.begin());
            mutate_coordinate(text_index, "list scalar leaf coordinate");
            reject("list string leaf text", [&](auto &changed) {
                changed.methods.at("default state_entry").records.at(text_index).strings[0] = "different";
            });
        }
    }
    std::cout << "PASS healthy + rejection controls " << row.get("platform").text << '/' << name << '\n';
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected frozen phase107 signature reference root");
        const std::filesystem::path root = argv[1];
        check(framework::sha256_hex(read(root / "verification.json")) ==
                      "1e4ddf3f9c7bd3e077e2f9e6cf17fdfd60cde8ddabf54961df89abbd65a16822" &&
                  framework::sha256_hex(read(root / "manifest.json")) ==
                      "c1efdc5c416b118cf1c90daa6d625e78fe2ce436cce765cf372dea99f6561d8f",
              "Signature proof changed");
        const auto manifest = network::parse_osd_json(read(root / "manifest.json"));
        for (const auto &[relative, digest] : manifest.get("files").map)
            check(framework::sha256_hex(read(root / relative)) == digest.text, "Published signature fixture changed");
        const auto proof = network::parse_osd_json(read(root / "verification.json"));
        unsigned healthy = 0, rejected = 0;
        for (const auto &row : proof.get("cases").array)
            controls(root, row, healthy, rejected);
        check(healthy == 16 && rejected == 200, "Typed healthy/rejection coverage incomplete");
        std::cout << "RESULT " << healthy << "/16 healthy original imports; " << rejected
                  << "/200 atomic-owner rejections\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
