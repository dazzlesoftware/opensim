// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#define main preserved_array_graph_main
#include "baseline_array_graph.inc"
#undef main

namespace {
std::vector<std::string> caller_names(const std::string &name) {
    if (name == "array_parameter")
        return {"values", "arrayAlias", "held", "alias", "missing", "result", "calls", "after"};
    if (name.starts_with("all_roots"))
        return {"made", "seen", "result", "after", "values", "arrayAlias"};
    return {"made", "seen", "result", "after"};
}

void validate_published(const std::filesystem::path &root, std::string_view hash) {
    check(framework::sha256_hex(read(root / "manifest.json")) == hash, "Frozen original manifest changed");
    const auto manifest = network::parse_osd_json(read(root / "manifest.json"));
    for (const auto &row : manifest.get("files").array)
        check(framework::sha256_hex(read(root / row.get("path").text)) == row.get("sha256").text,
              "Published original or wire file changed");
}

void healthy(const std::filesystem::path &folder, const YEngineObjectCode &object) {
    const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
    const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
    const auto compiled = compile_lsl(read(folder / "source.lsl"));
    check(snapshot && bool(compiled), "Healthy original decode/source rejected");
    std::int64_t clock = 638000000000000000LL;
    unsigned apis = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = host.monotonic_ticks = [&] { return clock; };
    host.request_sleep = [&](std::int32_t) { ++apis; };
    LslInstance vm(compiled.program, LslContext{}, host);
    check(vm.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, read(folder / "source.lsl"), object),
          "Genuine/canonical caller temporary import rejected");
    const auto cp = vm.checkpoint();
    check(cp && cp->script_instance_owner && apis == 0, "Import executed API or lost owner/state");
    const auto names = caller_names(metadata.get("name").text);
    compare(*cp, names, metadata.get("after_load"), "canonical admitted state");
    heap(vm, *cp, metadata.get("after_load"), "canonical admitted heap");
    clock += 100000000;
    bool idle = false;
    for (unsigned step = 0; step < 10000; ++step) {
        const auto result = vm.run(1);
        check(result.error.empty() && result.status != LslRunStatus::Sleeping && apis == 0,
              "Canonical source wake faulted or replayed API: " + result.error);
        if (result.status == LslRunStatus::Idle) {
            idle = true;
            break;
        }
    }
    const auto terminal = vm.checkpoint();
    check(idle && terminal, "Canonical source did not finish");
    compare(*terminal, names, metadata.get("final"), "canonical terminal globals");
    heap(vm, *terminal, metadata.get("final"), "canonical terminal heap");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 4, "Expected storage155, retention175 and controls179 roots");
        const std::filesystem::path storage = argv[1], retention = argv[2], controls = argv[3];
        validate_published(storage, "71bc3d3ede267bd5fcb1280fe6d340251c52f81bd557830c4e7b0e543f2b9de4");
        validate_published(retention, "8b6164ac6ad24d2a23fa813c68ebea8afb00d09c5437d1c14fec876856285ac0");
        check(framework::sha256_hex(read(controls / "inventory.json")) ==
                  "7c529f2c796a2a99b0f5b625b5113c96d285c3594e6953394b5e40758a1513db",
              "Frozen wire inventory changed");
        const auto inventory = network::parse_osd_json(read(controls / "inventory.json"));
        std::set<std::string> proven;
        unsigned originals = 0, positives = 0, negatives = 0;
        for (const auto &row : inventory.get("cases").array) {
            const auto root = row.get("reference").text == "storage" ? storage : retention;
            const auto key = row.get("platform").text + "/" + row.get("name").text;
            const auto folder = root / row.get("platform").text / row.get("name").text;
            if (proven.insert(key).second) {
                const auto original = decode_yengine_object_code(bytes(read(folder / "original.yobj")));
                check(original.has_value(), "Genuine object decode rejected");
                healthy(folder, *original);
                ++originals;
            }
            const auto wire = read(controls / row.get("path").text);
            check(framework::sha256_hex(wire) == row.get("sha256").text, "Encoded wire control changed");
            const auto object = decode_yengine_object_code(bytes(wire));
            check(object.has_value(), "Wire-expressible control failed portable decode");
            const auto &load = object->methods.at("default state_entry")
                                   .records.at(static_cast<std::size_t>(network::osd_integer(row.get("record"))));
            check(static_cast<unsigned>(load.kind) == network::osd_integer(row.get("kind")) && load.opcode &&
                      static_cast<std::uint16_t>(*load.opcode) == network::osd_integer(row.get("opcode")),
                  "Portable decoder changed control kind/opcode");
            check(load.integers.size() == row.get("integers").array.size() &&
                      load.strings.size() == row.get("strings").array.size(),
                  "Portable decoder changed operand shape");
            for (std::size_t index = 0; index < load.integers.size(); ++index)
                check(load.integers[index] == network::osd_integer(row.get("integers").array[index]),
                      "Portable decoder changed integer operand");
            for (std::size_t index = 0; index < load.strings.size(); ++index)
                check(load.strings[index] == row.get("strings").array[index].text,
                      "Portable decoder changed string operand");
            if (row.get("accepted").boolean) {
                healthy(folder, *object);
                ++positives;
            } else {
                const auto source = read(folder / "source.lsl");
                const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
                const auto compiled = compile_lsl(source);
                const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
                check(bool(compiled) && snapshot, "Source/snapshot changed after healthy group");
                unsigned apis = 0;
                LslHost host;
                host.heap_limit_bytes = 100000000;
                host.clock_ticks = host.monotonic_ticks = [] { return 638000000000000000LL; };
                host.request_sleep = [&](std::int32_t) { ++apis; };
                LslInstance vm(compiled.program, LslContext{}, host);
                const auto before = vm.checkpoint();
                check(before.has_value(), "Atomic control baseline absent");
                const auto owner = before->script_instance_owner;
                const auto fingerprint = encode_lsl_checkpoint(*before);
                check(!vm.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, *object),
                      "Malformed caller provenance admitted: " + key + "/" + row.get("label").text);
                const auto after = vm.checkpoint();
                check(after && after->script_instance_owner == owner && apis == 0 &&
                          encode_lsl_checkpoint(*after) == fingerprint,
                      "Rejected caller provenance changed VM/owner or executed an API");
                ++negatives;
            }
            std::cout << "PASS " << key << '/' << row.get("label").text << '\n';
        }
        std::cout << "RESULT " << originals << "/10 genuine imports; " << positives << "/30 canonical wire positives; "
                  << negatives << "/116 atomic wire rejections\n";
        return originals == 10 && positives == 30 && negatives == 116 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
