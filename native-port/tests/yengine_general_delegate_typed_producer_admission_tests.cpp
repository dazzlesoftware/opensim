// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#define main signature_baseline_main
#include "typed_producer_baseline.inc"
#undef main
#include "opensim/script/yengine_continuation.hpp"
#include <algorithm>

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
    // The plain analyzer intentionally rejects ordinary-class methods without
    // trusted class context and supplies no partial call map. The genuine LOAD
    // above validates that context. Select this pinned fixture's portable
    // Invoke and its exact operand sequence directly, not from a partial map.
    const auto &declaration = object->types.at("Callback");
    check(declaration.kind == 1 && declaration.argument_types.size() == 1,
          "Measured source Callback declaration changed");
    const auto declared_signature = declaration.return_type + "(" + declaration.argument_types[0] + ")";
    check(declared_signature == signature(name).second, "Source Callback ABI differs from fixture");
    const auto parameter = declaration.argument_types[0] == "float"    ? "double"
                           : declaration.argument_types[0] == "vector" ? "lslvec"
                                                                       : "int";
    const std::vector<std::string> expected_invoke{"Invoke", "sdt$Callback", parameter};
    std::optional<std::size_t> selected;
    for (std::size_t index = 0; index < method.records.size(); ++index) {
        const auto &record = method.records[index];
        if (record.kind == YEngineObjectRecordKind::EmitExternalMethod && record.opcode == 0x6f &&
            record.strings == expected_invoke) {
            check(!selected, "Ambiguous source/ABI-qualified Invoke record");
            selected = index;
        }
    }
    check(selected.has_value(), "Source/ABI-qualified Invoke record absent");
    const auto invoke = *selected;
    const auto operation_count = name == "float_field" ? 12u : name == "vector_computed" ? 6u : 8u;
    std::vector<std::size_t> operations;
    for (std::size_t cursor = invoke + 1; cursor && operations.size() < operation_count;) {
        --cursor;
        if (method.records[cursor].opcode)
            operations.insert(operations.begin(), cursor);
        else
            check(method.records[cursor].kind == YEngineObjectRecordKind::DeclareLocal,
                  "Unexpected boundary inside source Invoke operands");
    }
    check(operations.size() == operation_count, "Measured source Invoke operand count differs");
    const auto callee = signature(name).first;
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
    reject("delegate typedef return", [&](auto &changed) {
        changed.types.at("Callback").return_type = name.starts_with("void_") ? "integer" : "void";
    });
    reject("delegate typedef argument", [&](auto &changed) {
        auto &arguments = changed.types.at("Callback").argument_types;
        if (arguments.empty())
            arguments.push_back("integer");
        else
            arguments[0] = arguments[0] == "integer" ? "string" : "integer";
    });
    reject("actual callee return storage",
           [&](auto &changed) { changed.methods.at(callee).return_type = name.starts_with("void_") ? "int" : "void"; });
    std::optional<std::int32_t> heap_number;
    for (const auto &[number, variable] : method.locals)
        if (variable.name == "__curHeap" && variable.type == "int") {
            check(!heap_number, "Ambiguous fixture heap local");
            heap_number = number;
        }
    check(heap_number.has_value(), "Measured caller heap local absent");
    reject("receiver load uses wrong saved role", [&](auto &changed) {
        changed.methods.at("default state_entry").records.at(operations.front()).integers = {*heap_number};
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
    if (name == "float_field") {
        check(operations.size() == 12, "Measured float field Invoke shape changed");
        reject("field global class bank", [&](auto &changed) {
            changed.methods.at("default state_entry").records.at(operations[2]).strings.back() = "iarObjects";
        });
        reject("field global class index", [&](auto &changed) {
            changed.methods.at("default state_entry").records.at(operations[3]).integers = {999};
        });
        reject("field callback bank", [&](auto &changed) {
            changed.methods.at("default state_entry").records.at(operations[6]).strings.back() = "iarStrings";
        });
        reject("field callback index", [&](auto &changed) {
            changed.methods.at("default state_entry").records.at(operations[7]).integers = {999};
        });
        reject("field delegate cast type", [&](auto &changed) {
            changed.methods.at("default state_entry").records.at(operations[9]).strings[0] = "sdt$WrongCallback";
        });
        reject("source Holder physical lane size",
               [&](auto &changed) { ++changed.types.at("Holder").instance_sizes[5]; });
        mutate_bits(operations[10]);
        for (const auto operand : {operations[3], operations[7]})
            reject("field integer operand portable writer kind", [&](auto &changed) {
                auto &record = changed.methods.at("default state_entry").records.at(operand);
                record.kind = YEngineObjectRecordKind::EmitString;
                record.opcode = 0x16;
                record.strings = {"junk"};
                record.integers.clear();
                record.floating_bits.reset();
            });
    } else if (name == "vector_computed") {
        check(caller.supported, "Class-free computed continuation metadata rejected");
        const YEngineSavedSlot *saved = nullptr;
        for (const auto &slot : caller.slots)
            if (slot.role == YEngineSavedRole::Temporary && slot.type == "sdt$Callback") {
                check(!saved, "Ambiguous completed Pick temporary");
                saved = &slot;
            }
        check(saved && saved->definition_records.size() == 1, "Completed Pick temporary absent");
        const auto definition = saved->definition_records[0];
        check(definition >= 2 && method.records.at(definition - 1).strings == std::vector<std::string>{"Pick()"},
              "Measured Pick source producer moved");
        reject("computed typed temporary declaration", [&](auto &changed) {
            auto &body = changed.methods.at("default state_entry");
            body.locals.at(saved->number).type = "object";
            for (auto &record : body.records)
                if (record.kind == YEngineObjectRecordKind::DeclareLocal &&
                    record.integers == std::vector<std::int32_t>{saved->number})
                    record.strings.at(1) = "object";
        });
        reject("duplicate completed Pick store", [&](auto &changed) {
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
        reject("computed source helper", [&](auto &changed) {
            changed.methods.at("default state_entry").records.at(definition - 1).strings[0] = "Missing()";
        });
        mutate_coordinate(definition - 1, "actual Pick call coordinate");
        reject("computed Instance role", [&](auto &changed) {
            changed.methods.at("default state_entry").records.at(definition - 2).integers = {*heap_number};
        });
        reject("computed Instance portable writer kind", [&](auto &changed) {
            auto &record = changed.methods.at("default state_entry").records.at(definition - 2);
            record.kind = YEngineObjectRecordKind::EmitString;
            record.opcode = 0x06;
            record.strings = {"junk"};
            record.integers.clear();
            record.floating_bits.reset();
        });
        reject("computed source return ABI",
               [&](auto &changed) { changed.methods.at("Pick()").return_type = "object"; });
        mutate_coordinate(definition, "computed return store coordinate");
        check(operations.size() == 6, "Measured computed vector Invoke shape changed");
        mutate_bits(operations[1]);
        reject("computed vector argument constructor", [&](auto &changed) {
            changed.methods.at("default state_entry").records.at(operations[4]).strings[0] = "lslrot";
        });
    } else {
        check(name == "void_implicit" || name == "void_typename", "Unexpected producer negative case");
        check(operations.size() == 8, "Measured global void Invoke shape changed");
        reject("void integer argument value", [&](auto &changed) {
            changed.methods.at("default state_entry").records.at(operations[6]).integers = {4};
        });
        reject("void argument portable writer kind", [&](auto &changed) {
            auto &record = changed.methods.at("default state_entry").records.at(operations[6]);
            record.kind = YEngineObjectRecordKind::EmitString;
            record.opcode = 0x19;
            record.strings = {"junk"};
            record.integers.clear();
            record.floating_bits.reset();
        });
        reject("void Invoke erased parameter arity",
               [&](auto &changed) { changed.methods.at("default state_entry").records.at(invoke).strings.resize(2); });
        reject("void receiver portable writer kind", [&](auto &changed) {
            auto &record = changed.methods.at("default state_entry").records.at(operations[0]);
            record.kind = YEngineObjectRecordKind::EmitString;
            record.opcode = 0x06;
            record.strings = {"junk"};
            record.integers.clear();
            record.floating_bits.reset();
        });
        reject("void Invoke opcode",
               [&](auto &changed) { changed.methods.at("default state_entry").records.at(invoke).opcode = 0x28; });
    }
    std::cout << "PASS healthy + rejection controls " << row.get("platform").text << '/' << name << '\n';
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 3, "Expected phase126 and phase131 reference roots");
        unsigned healthy = 0, rejected = 0;
        for (unsigned group = 0; group < 2; ++group) {
            const std::filesystem::path root = argv[group + 1];
            const std::string expected_proof = group == 0
                                                   ? "f9a44d7ef2da8257d3df524ac3b4d2530fc8060a9c5d8f193f8944abc52925c2"
                                                   : "a25bb38bf35aa5abeba1a2cc0a2a0fb62eece48b8ccfa1a3814222519f143f67";
            const std::string expected_manifest =
                group == 0 ? "02a3f350df5028dd8c7ad604e0ca8b7f3188ab9a52ee42b3f2ea5c55cb422930"
                           : "d4bd6baddad349e717151c4b8e812173e905ac700e8c43ebedd49ebbead1db2a";
            check(framework::sha256_hex(read(root / "verification.json")) == expected_proof &&
                      framework::sha256_hex(read(root / "manifest.json")) == expected_manifest,
                  "Typed producer proof changed");
            const auto manifest = network::parse_osd_json(read(root / "manifest.json"));
            for (const auto &[relative, digest] : manifest.get("files").map)
                check(framework::sha256_hex(read(root / relative)) == digest.text, "Published producer file changed");
            const auto proof = network::parse_osd_json(read(root / "verification.json"));
            for (const auto &row : proof.get("cases").array) {
                const auto name = row.get("name").text;
                if (name == "list_parameter")
                    continue;
                const auto base = name == "void_implicit" ? root / "void-syntax-followup" : root;
                controls(base, row, healthy, rejected);
            }
        }
        check(healthy == 8 && rejected == 130, "Required producer healthy/rejection coverage incomplete");
        std::cout << "RESULT " << healthy << "/8 healthy producer imports; " << rejected
                  << "/130 atomic-owner producer rejections\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
