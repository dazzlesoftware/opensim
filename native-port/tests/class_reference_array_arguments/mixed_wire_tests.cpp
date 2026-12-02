// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "mixed_argument_support.inc"

int main(int argc, char **argv) {
    try {
        check(argc == 3, "Expected genuine211 reference root and219 controls root");
        const std::filesystem::path reference = argv[1], controls = argv[2];
        verify_manifest(reference, "e1001ecf9788403650f27ec8ec43c84241c70e8eedea133f374c7c7857fcd7cf");
        check(framework::sha256_hex(read(controls / "inventory.json")) ==
                  "f636ef24079eb372948212f5b32daa1bdac9848ab12987566c45e97deda739af",
              "Frozen portable wire inventory changed");
        const auto inventory = network::parse_osd_json(read(controls / "inventory.json"));
        check(network::osd_integer(inventory.get("positive")) == 38 &&
                  network::osd_integer(inventory.get("negative")) == 216,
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
                    if (!(identity.starts_with("Echo(") || identity.starts_with("Leaf(")))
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
                    object->methods.at(row.get("method").text)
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
                  << "/38 canonical wire positives; " << negative << "/216 atomic wire rejections\n";
        return healthy == 8 && positive == 38 && negative == 216 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
