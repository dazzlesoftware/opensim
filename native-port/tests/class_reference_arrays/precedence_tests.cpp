// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include <iostream>
#include <map>

using namespace utf16_test;

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected genuine phase176 reference root");
        const std::filesystem::path root = argv[1];
        check(framework::sha256_hex(read(root / "manifest.json")) ==
                  "db8ed12209168eb5ade257f5b41470a1afe7c02b811b963094b62881771607ec",
              "Frozen original precedence manifest changed");
        const auto manifest = network::parse_osd_json(read(root / "manifest.json"));
        check(!manifest.get("files").array.empty(), "Original inventory absent");
        for (const auto &file : manifest.get("files").array) {
            const std::filesystem::path relative = file.get("path").text;
            check(!relative.is_absolute() && relative.generic_string().find("..") == std::string::npos,
                  "Unsafe published fixture path");
            check(framework::sha256_hex(read(root / relative)) == file.get("sha256").text,
                  "Published original evidence changed: " + relative.string());
        }
        const std::map<std::string, std::string> expected{
            {"primitive_first", "illegal to cast from vector to integer"},
            {"primitive_last", "illegal to cast from Other to Gadget"},
            {"array_reference_first", "illegal to cast from Other to Item[]"},
            {"array_reference_last", "illegal to cast from Other to Gadget"},
            {"two_classes", "illegal to cast from Other to Gadget"},
            {"two_classes_reversed", "illegal to cast from Fourth to Item"}};
        unsigned matches = 0, measured = 0;
        for (const auto &platform : {"windows", "linux"}) {
            const auto observations = network::parse_osd_json(read(root / platform / "metadata.json"));
            check(observations.array.size() == expected.size(), "Original source inventory changed");
            std::map<std::string, bool> seen;
            for (const auto &row : observations.array) {
                const auto name = row.get("name").text;
                check(expected.contains(name) && seen.emplace(name, true).second, "Unexpected/duplicate case");
                const auto &diagnostics = row.get("diagnostics").array;
                check(!row.get("accepted").boolean && diagnostics.size() == 1 &&
                          diagnostics.front().text == expected.at(name),
                      "Original first-invalid-argument diagnostic changed");
                const auto native = compile_lsl(read(root / platform / name / "source.lsl"));
                const bool same = !native.program && native.diagnostics.size() == 1 &&
                                  native.diagnostics.front().message == diagnostics.front().text;
                std::cout << (same ? "PASS " : "FAIL ") << platform << '/' << name
                          << " original=" << diagnostics.front().text << " nativeAccepted=" << bool(native.program)
                          << " native=";
                for (const auto &diagnostic : native.diagnostics)
                    std::cout << '[' << diagnostic.message << ']';
                std::cout << '\n';
                ++measured;
                matches += same;
            }
        }
        std::cout << "RESULT " << matches << "/12 exact first-invalid-argument diagnostics; " << measured
                  << "/12 original source rows verified\n";
        return matches == 12 && measured == 12 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
