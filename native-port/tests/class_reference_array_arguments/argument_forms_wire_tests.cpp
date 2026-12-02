// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "argument_forms_support.inc"

int main(int argc, char **argv) {
    try {
        check(argc == 3, "Expected genuine187 reference root and216 controls root");
        const std::filesystem::path reference = argv[1], controls = argv[2];
        verify_manifest(reference, "2bce6f4338822a658cee14b1a2695560c891707429cfd236cd9afa6fed825418");
        check(framework::sha256_hex(read(controls / "inventory.json")) ==
                  "5f2e575b4e1474c38d9a62580e6d68a261115899beccf8a9a3245c649ad85987",
              "Frozen portable wire inventory changed");
        const auto inventory = network::parse_osd_json(read(controls / "inventory.json"));
        check(network::osd_integer(inventory.get("positive")) == 36 &&
                  network::osd_integer(inventory.get("negative")) == 164,
              "Wire inventory scope changed");
        std::set<std::string> proven;
        unsigned healthy = 0, positive = 0, negative = 0;
        for (const auto &row : inventory.get("cases").array) {
            const auto name = row.get("name").text;
            const auto key = row.get("platform").text + "/" + name;
            const auto folder = reference / row.get("platform").text / name;
            if (proven.insert(key).second) {
                first_fresh(reference, row.get("platform").text, name);
                route(folder, name, 3);
                ++healthy;
            }
            const auto wire = read(controls / row.get("path").text);
            check(framework::sha256_hex(wire) == row.get("sha256").text, "Serialized control bytes changed");
            const auto object = decode_yengine_object_code(bytes(wire));
            check(object.has_value(), "Real portable control failed public decode");
            if (row.get("label").text == "callee_parameter_abi") {
                const auto original = decode_yengine_object_code(bytes(read(folder / "original.yobj")));
                check(original.has_value(), "Genuine original object failed decode");
                unsigned compared = 0;
                for (const auto &[identity, method] : original->methods) {
                    if (!identity.starts_with("Echo("))
                        continue;
                    const auto &mutant = object->methods.at(identity);
                    check(!method.arguments.empty() && mutant.arguments.size() == method.arguments.size(),
                          "Callee parameter mutation changed arity");
                    for (std::size_t i = 0; i < method.arguments.size(); ++i) {
                        check(mutant.arguments[i].name == method.arguments[i].name,
                              "Callee ABI mutation changed a parameter name");
                        check(mutant.arguments[i].type ==
                                  (i + 1 == method.arguments.size() ? "object" : method.arguments[i].type),
                              "Public decoder did not preserve exact callee type mutation");
                    }
                    check(method.arguments.back().type != "object", "Genuine callee already used object ABI");
                    ++compared;
                }
                check(compared == 1, "Expected one genuine Echo callee declaration");
            }
            for (const auto &expected : row.get("loads").array) {
                const auto &actual =
                    object->methods.at("default state_entry")
                        .records.at(static_cast<std::size_t>(network::osd_integer(expected.get("record"))));
                check(static_cast<unsigned>(actual.kind) == network::osd_integer(expected.get("kind")) &&
                          actual.opcode &&
                          static_cast<std::uint16_t>(*actual.opcode) == network::osd_integer(expected.get("opcode")) &&
                          actual.integers.size() == expected.get("integers").array.size() &&
                          actual.strings.size() == expected.get("strings").array.size(),
                      "Public decoder changed portable operand kind/shape");
                for (std::size_t i = 0; i < actual.integers.size(); ++i)
                    check(actual.integers[i] == network::osd_integer(expected.get("integers").array[i]),
                          "Public decoder changed integer operand");
                for (std::size_t i = 0; i < actual.strings.size(); ++i)
                    check(actual.strings[i] == expected.get("strings").array[i].text,
                          "Public decoder changed string operand");
            }
            if (row.get("accepted").boolean) {
                route(folder, name, 3, &*object);
                ++positive;
            } else {
                const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
                const auto source = read(folder / "source.lsl");
                const auto compiled = compile_lsl(source);
                const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
                check(bool(compiled) && snapshot, "Genuine source/snapshot changed after healthy proof");
                unsigned apis = 0;
                LslHost host;
                host.heap_limit_bytes = 100000000;
                host.clock_ticks = host.monotonic_ticks = [] { return 638000000000000000LL; };
                host.request_sleep = [&](std::int32_t) { ++apis; };
                LslInstance vm(compiled.program, {}, host);
                const auto before = vm.checkpoint();
                check(before.has_value(), "Atomic wire baseline checkpoint missing");
                const auto owner = before->script_instance_owner;
                const auto fingerprint = encode_lsl_checkpoint(*before);
                check(!vm.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *object),
                      "Malformed argument source admitted: " + key + "/" + row.get("label").text);
                const auto after = vm.checkpoint();
                check(after && after->script_instance_owner == owner && encode_lsl_checkpoint(*after) == fingerprint &&
                          apis == 0,
                      "Rejected argument source changed bytes/owner or executed API");
                ++negative;
            }
            std::cout << "PASS " << key << '/' << row.get("label").text << '\n';
        }
        std::cout << "RESULT " << healthy << "/8 genuine import/fresh groups; " << positive
                  << "/36 canonical wire positives; " << negative << "/164 atomic wire rejections\n";
        return healthy == 8 && positive == 36 && negative == 164 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
