// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "class_array_support.inc"

namespace {
void admission_controls(const std::filesystem::path &folder, const std::string &element, unsigned &healthy,
                        unsigned &rejected) {
    const auto metadata = network::parse_osd_json(read(folder / "metadata.json"));
    class_array_route(folder, metadata, metadata.get("name").text, 3);
    ++healthy;
    const auto source = read(folder / "source.lsl");
    const auto compiled = compile_lsl(source);
    check(bool(compiled), "Healthy class-array source rejected");
    const auto snapshot = decode_yengine_snapshot(bytes(read(folder / "snapshot.bin")));
    const auto object = decode_yengine_object_code(bytes(read(folder / "original.yobj")));
    check(snapshot && object, "Original class-array graph/object decode failed");
    unsigned apis = 0;
    LslHost host;
    host.heap_limit_bytes = 100000000;
    host.clock_ticks = [] { return std::int64_t{0}; };
    host.monotonic_ticks = [] { return std::int64_t{0}; };
    host.request_sleep = [&](std::int32_t) { ++apis; };
    LslInstance destination(compiled.program, LslContext{}, host);
    const auto initial = destination.checkpoint();
    check(initial.has_value(), "Initial receiving checkpoint unavailable");
    const auto before = encode_lsl_checkpoint(*initial);
    const auto owner = initial->script_instance_owner;
    const auto array_name = element + "[]";
    const auto reject = [&](const std::string &label, const std::function<void(YEngineObjectCode &)> &mutate) {
        auto changed = *object;
        mutate(changed);
        check(!destination.restore_yengine_snapshot(*snapshot, metadata.get("source_hash").text, source, changed),
              "Malformed source metadata admitted: " + label);
        const auto after = destination.checkpoint();
        check(after && after->script_instance_owner == owner && encode_lsl_checkpoint(*after) == before && apis == 0,
              "Rejected source metadata changed state/owner or executed an API: " + label);
        ++rejected;
    };
    reject("unknown element", [&](auto &value) { value.types.at(array_name).element_type = "MissingClass"; });
    reject("primitive substitution", [&](auto &value) { value.types.at(array_name).element_type = "integer"; });
    reject("nested element", [&](auto &value) { value.types.at(array_name).element_type = array_name; });
    reject("rank two", [&](auto &value) { value.types.at(array_name).array_rank = 2; });
    reject("unexpected array binding",
           [&](auto &value) { value.types.at(array_name).bindings.push_back({0, element + ".Read()", "integer()"}); });
    reject("extra field lane", [&](auto &value) { value.types.at(array_name).instance_sizes[9] = 1; });
    reject("dimension width", [&](auto &value) { value.types.at(array_name).instance_sizes[3] = 2; });
    reject("missing backing", [&](auto &value) { value.types.at(array_name).instance_sizes[5] = 0; });
    reject("duplicate original type index",
           [&](auto &value) { value.types.at(array_name).index = value.types.at(element).index; });
    reject("virtual array", [&](auto &value) { value.types.at(array_name).virtual_methods = 1; });
    reject("array base class", [&](auto &value) { value.types.at(array_name).base_type = element; });
    reject("element physical layout", [&](auto &value) { ++value.types.at(element).instance_sizes[9]; });
    reject("element becomes array", [&](auto &value) {
        value.types.at(element).array_rank = 1;
        value.types.at(element).element_type = "integer";
    });
    reject("element source hierarchy", [&](auto &value) { value.types.at(element).base_type = "MissingClass"; });
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 3, "Expected phase148 and phase150 reference roots");
        const std::filesystem::path baseline = argv[1], names = argv[2];
        verify_manifest(baseline, "b15557a86a2da0217b39083909db6f1b09781a3d7c726e09b0933d0bfc220a53");
        verify_manifest(names, "0e936d7089e7a5cd02c01247604d51acef8f916053cdc52a4182da9a2bb77eb8");
        unsigned healthy = 0, rejected = 0;
        for (const auto &platform : {"windows", "linux"}) {
            admission_controls(baseline / platform / "ordinary_class", "Item", healthy, rejected);
            admission_controls(names / platform / "second_class_name", "Gadget", healthy, rejected);
        }
        std::cout << "RESULT " << healthy << "/4 healthy original imports; " << rejected
                  << "/56 source-metadata atomic-owner rejections\n";
        return healthy == 4 && rejected == 56 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
