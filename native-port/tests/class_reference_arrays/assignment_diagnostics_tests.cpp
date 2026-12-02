// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include <iostream>

using namespace utf16_test;

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected genuine phase167 assignment reference root");
        const std::filesystem::path root = argv[1];
        check(framework::sha256_hex(read(root / "manifest.json")) ==
                  "809e59266bd124ef2910205f6531f28bbc19a79edcef545829ec8f912ae4d13a",
              "Original diagnostic manifest changed");
        const auto manifest = network::parse_osd_json(read(root / "manifest.json"));
        for (const auto &file : manifest.get("files").array)
            check(framework::sha256_hex(read(root / file.get("path").text)) == file.get("sha256").text,
                  "Published original diagnostic evidence changed");
        unsigned matches = 0, valid = 0;
        for (const auto &platform : {"windows", "linux"}) {
            const auto observations = network::parse_osd_json(read(root / platform / "metadata.json"));
            check(observations.array.size() == 7, "Original diagnostic inventory changed");
            for (const auto &row : observations.array) {
                const auto name = row.get("name").text;
                const auto native = compile_lsl(read(root / platform / name / "source.lsl"));
                if (name == "same_class_control") {
                    check(row.get("accepted").boolean && row.get("suspended").boolean && bool(native),
                          "Valid same-class assignment rejected");
                    ++valid;
                    continue;
                }
                const auto &original = row.get("diagnostics").array;
                check(!row.get("accepted").boolean && original.size() == 1 &&
                          original.front().text == "illegal to cast from Other to Gadget",
                      "Original ordinary-class diagnostic changed");
                const bool same = !native.program && native.diagnostics.size() == 1 &&
                                  native.diagnostics.front().message == original.front().text;
                std::cout << (same ? "PASS " : "FAIL ") << platform << '/' << name
                          << " original=" << original.front().text << " native=";
                for (const auto &message : native.diagnostics)
                    std::cout << '[' << message.message << ']';
                std::cout << '\n';
                if (same)
                    ++matches;
            }
        }
        std::cout << "RESULT " << matches << "/12 exact ordinary-class diagnostics; " << valid
                  << "/2 valid same-class source controls\n";
        return matches == 12 && valid == 2 ? 0 : 1;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
