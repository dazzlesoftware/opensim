// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#define main typed_producer_gap_main
#include "void_native_baseline.inc"
#include <algorithm>
#undef main

namespace {
network::Value proof(const std::filesystem::path &root, const std::string &verification, const std::string &manifest) {
    check(framework::sha256_hex(read(root / "verification.json")) == verification &&
              framework::sha256_hex(read(root / "manifest.json")) == manifest,
          "Void reference proof changed");
    const auto inventory = network::parse_osd_json(read(root / "manifest.json"));
    for (const auto &[relative, digest] : inventory.get("files").map)
        check(framework::sha256_hex(read(root / relative)) == digest.text, "Void original fixture changed");
    return network::parse_osd_json(read(root / "verification.json"));
}

void first_fresh(const std::filesystem::path &root, const network::Value &row) {
    const auto platform = row.get("platform").text, name = row.get("name").text;
    const auto folder = root / platform / name;
    const auto fresh_folder = root / (platform + "-fresh") / name;
    const auto primary = network::parse_osd_json(read(folder / "metadata.json"));
    const auto fresh_text = read(fresh_folder / "metadata.json");
    check(framework::sha256_hex(fresh_text) == row.get("freshMetadataSha256").text,
          "Void FIRST fresh metadata changed");
    const auto fresh = network::parse_osd_json(fresh_text);
    check(fresh.get("imported_capture").boolean && network::osd_json(fresh.get("initial_exception")) == "null" &&
              network::osd_json(primary.get("resume_exception")) == "null" &&
              fresh.get("source_hash").text == primary.get("source_hash").text &&
              read(folder / "source.lsl") == read(fresh_folder / "source.lsl") &&
              network::osd_json(primary.get("final").get("globals")) ==
                  network::osd_json(fresh.get("initial").get("globals")),
          "Void FIRST fresh outcome/source differs");
    for (const auto key : {"heap_used", "arrays_heap_used", "locals_heap_used"})
        check(primary.get("final").get(key).kind == network::Value::Kind::Integer &&
                  fresh.get("initial").get(key).kind == network::Value::Kind::Integer &&
                  network::osd_integer(primary.get("final").get(key)) ==
                      network::osd_integer(fresh.get("initial").get(key)),
              "Void FIRST fresh heap differs");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 3, "Expected original phase126 and phase131 roots");
        const std::filesystem::path base = argv[1], names = argv[2];
        const auto original = proof(base, "f9a44d7ef2da8257d3df524ac3b4d2530fc8060a9c5d8f193f8944abc52925c2",
                                    "02a3f350df5028dd8c7ad604e0ca8b7f3188ab9a52ee42b3f2ea5c55cb422930");
        const auto controls = proof(names, "a25bb38bf35aa5abeba1a2cc0a2a0fb62eece48b8ccfa1a3814222519f143f67",
                                    "d4bd6baddad349e717151c4b8e812173e905ac700e8c43ebedd49ebbead1db2a");
        unsigned passed = 0, fresh = 0, rejected = 0;
        const auto exercise = [&](const std::filesystem::path &root, const network::Value &row) {
            first_fresh(root, row);
            ++fresh;
            const auto folder = root / row.get("platform").text / row.get("name").text;
            for (unsigned route = 0; route < 3; ++route) {
                try {
                    path(folder, row, route);
                    ++passed;
                    std::cout << "PASS " << row.get("platform").text << '/' << row.get("name").text << '/' << route
                              << '\n';
                } catch (const std::exception &error) {
                    std::cout << "FAIL " << row.get("platform").text << '/' << row.get("name").text << '/' << route
                              << ' ' << error.what() << '\n';
                }
            }
        };
        for (const auto &row : original.get("cases").array)
            if (row.get("name").text == "void_implicit")
                exercise(base / "void-syntax-followup", row);
        for (const auto &row : controls.get("cases").array)
            exercise(names, row);
        for (const auto &row : controls.get("rejections").array) {
            const auto folder = names / row.get("platform").text / row.get("name").text;
            const auto source = read(folder / "source.lsl");
            check(framework::sha256_hex(source) == row.get("sourceSha256").text &&
                      framework::sha256_hex(read(names / row.get("platform").text / "metadata.json")) ==
                          row.get("summarySha256").text &&
                      !std::filesystem::exists(folder / "snapshot.bin"),
                  "Void original compiler rejection provenance differs");
            const auto compiled = compile_lsl(source);
            check(!compiled && !compiled.diagnostics.empty(), "Original-invalid void declaration/binding accepted");
            if (row.get("name").text == "wrong_return")
                check(std::ranges::any_of(compiled.diagnostics,
                                          [&](const auto &diagnostic) {
                                              return diagnostic.message == row.get("diagnostics").array.at(0).text;
                                          }),
                      "Void wrong-return diagnostic differs from original");
            ++rejected;
        }
        std::cout << "RESULT " << passed << "/12 native void routes; " << fresh << "/4 FIRST fresh proofs; " << rejected
                  << "/4 original/native compiler rejections\n";
        return passed == 12 && fresh == 4 && rejected == 4 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
