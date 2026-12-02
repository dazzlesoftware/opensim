// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "semantic_support.inc"

int main(int argc, char **argv) {
    try {
        check(argc == 3, "Expected immutable239 and244 controls roots");
        const std::filesystem::path root = argv[1], controls = argv[2];
        verify_manifest(root, "747942888dbaebeb047b21341cb6e547bb55f9d7f751eaf18dc0fd5aa078f031");
        const auto inventory_bytes = read(controls / "inventory.json");
        check(framework::sha256_hex(inventory_bytes) ==
                  "6efbb05c3f3d7a5fe37d03e3875b383be089610d9404676344baf02657d114fa",
              "Frozen wire inventory changed");
        const auto inventory = network::parse_osd_json(inventory_bytes);
        std::set<std::string> healthy;
        unsigned negatives = 0;
        for (const auto &row : inventory.get("cases").array) {
            const auto platform = row.get("platform").text, name = row.get("name").text;
            const auto folder = root / platform / name;
            if (healthy.insert(platform + "/" + name).second) {
                first_fresh(root, platform, name);
                route(folder, name, 3);
            }
            const auto payload = read(controls / row.get("path").text);
            check(framework::sha256_hex(payload) == row.get("sha256").text, "Real wire mutant changed");
            const auto object = decode_yengine_object_code(bytes(payload));
            check(object.has_value(), "Serialized negative failed public decode");
            const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
            const auto source = read(folder / "source.lsl");
            const auto compiled = compile_lsl(source);
            const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
            check(bool(compiled) && snapshot, "Healthy source/snapshot changed");
            unsigned apis = 0;
            LslHost host;
            host.heap_limit_bytes = 100000000;
            host.clock_ticks = host.monotonic_ticks = [] { return 638000000000000000LL; };
            host.request_sleep = [&](std::int32_t) { ++apis; };
            LslInstance vm(compiled.program, {}, host);
            const auto before = vm.checkpoint();
            check(before.has_value(), "Atomic baseline checkpoint missing");
            const auto owner = before->script_instance_owner;
            const auto fingerprint = encode_lsl_checkpoint(*before);
            check(!vm.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *object),
                  "Malformed source array admitted: " + row.get("label").text);
            const auto after = vm.checkpoint();
            check(after && after->script_instance_owner == owner && encode_lsl_checkpoint(*after) == fingerprint &&
                      apis == 0,
                  "Rejected source array changed bytes/actual owner or executed API");
            ++negatives;
        }
        std::cout << "RESULT " << healthy.size() << "/8 healthy FIRST-fresh/import groups; " << negatives
                  << "/80 real-wire atomic rejections; registry controls pending\n";
        return healthy.size() == 8 && negatives == 80 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
