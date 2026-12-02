// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
// Raw managed graph decoding; associative runtime restoration is tested separately.
#include "yengine_utf16_test_support.hpp"
#include <iostream>
using namespace utf16_test;

namespace {
using Kind = YEngineManagedValue::Kind;
using Wire = std::vector<std::uint8_t>;

void integer(Wire &w, std::int32_t n) {
    for (unsigned shift = 0; shift < 32; shift += 8)
        w.push_back(static_cast<std::uint32_t>(n) >> shift);
}

void text(Wire &w, std::string_view s) {
    check(s.size() < 128, "bounded text");
    w.push_back(s.size());
    w.insert(w.end(), s.begin(), s.end());
}

Wire snapshot(std::int32_t count, bool mixed = false) {
    Wire w{12, 0, 0, 0};
    integer(w, 0);
    integer(w, 1);
    w.push_back(9);
    text(w, "xa");
    integer(w, 2); // backing reference0
    w.push_back(14);
    w.push_back(12);
    integer(w, count); // associative reference1
    if (count > 0 && count < 3) {
        w.push_back(13);
        text(w, "self"); // String reference2
        if (mixed) {
            w.push_back(9);
            text(w, "ob");
            integer(w, 1);
        } // backing reference3
        w.push_back(15);
        integer(w, 1);
    }
    w.push_back(15);
    integer(w, 1); // second global aliases same associative object
    for (unsigned lane = 1; lane < 11; ++lane)
        w.push_back(0);
    w.push_back(0);
    return w;
}

void controls() {
    for (bool mixed : {false, true}) {
        auto wire = snapshot(1, mixed);
        std::weak_ptr<const YEngineManagedValue> observed;
        {
            auto saved = decode_yengine_snapshot(wire);
            check(saved.has_value(), "Associative cycle wire rejected");
            const auto &globals = std::get<YEngineManagedArray>(saved->managed_globals[0]->value);
            check(globals.size() == 2 && globals[0] == globals[1], "Associative alias split");
            observed = globals[0];
            collect_yengine_managed_cycles();
            const auto &array = std::get<YEngineManagedAssociativeArray>(globals[0]->value);
            check(globals[0]->kind == Kind::AssociativeArray && array.wire_count == 1 && array.entries.size() == 1,
                  "Associative count/carrier differs");
            const auto child =
                mixed ? std::get<YEngineManagedArray>(array.entries[0].value->value).at(0) : array.entries[0].value;
            check(child == globals[0], "Associative mixed/self cycle split");
            check(!saved->lsl_projection_complete,
                  "Raw associative carrier silently advertised runtime value projection");
            wire.pop_back();
            check(!decode_yengine_snapshot(wire), "Truncated associative capture accepted");
        }
        collect_yengine_managed_cycles();
        check(observed.expired(), "Unrooted associative managed cycle leaked");
    }
    check(!decode_yengine_snapshot(snapshot(2147483647)), "Unbounded associative count accepted");
    check(!decode_yengine_snapshot(snapshot(-2147483647 - 1)), "Wrapped INT_MIN iteration count accepted");
    check(decode_yengine_snapshot(snapshot(-1)).has_value(), "Original negative-count empty loop rejected");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected frozen phase42 associative reference root");
        controls();
        const std::filesystem::path root = argv[1];
        const auto proof_wire = read(root / "verification.json");
        check(framework::sha256_hex(proof_wire) == "bd7b77207fe01845b060fe70415e7d8088db75ea18f8bf9e15c84b8792d1d1a9",
              "Frozen original associative proof changed");
        const auto proof = network::parse_osd_json(proof_wire);
        unsigned captures = 0;
        for (const auto &row : proof.get("cases").array) {
            const auto platform = row.get("platform").text;
            if (platform != "windows" && platform != "linux")
                continue;
            const auto path = root / platform / row.get("name").text / "snapshot.bin";
            const auto wire = read(path);
            check(framework::sha256_hex(wire) == row.get("snapshotSha256").text,
                  "Frozen original associative snapshot changed");
            check(
                decode_yengine_snapshot({reinterpret_cast<const std::uint8_t *>(wire.data()), wire.size()}).has_value(),
                "Actual original associative managed capture rejected");
            ++captures;
        }
        check(captures == 16, "Actual original associative capture inventory changed");
        collect_yengine_managed_cycles();
        std::cout << "Decoded16 actual original raw associative captures and bounded graph controls; runtime "
                     "projection not claimed.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
