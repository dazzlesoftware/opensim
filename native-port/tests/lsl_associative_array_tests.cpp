// Isolated draft API acceptance; no source compilation/checkpoint claim.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/lsl_associative_array.hpp"
#include <iostream>
using namespace utf16_test;

namespace {
using Assoc = std::shared_ptr<const LslAssociativeArray>;

LslValue list(std::initializer_list<LslValue> entries) {
    auto p = std::make_shared<LslList>();
    p->items = entries;
    return std::shared_ptr<const LslList>(p);
}

Assoc create() {
    return std::get<Assoc>(make_lsl_associative_array());
}

std::int32_t number(const LslValue &v) {
    return std::get<std::int32_t>(unbox_lsl_value(v));
}

void measured_cases() {
    auto a = create();
    check(a->own_heap == 64, "Empty associative ownheap must64");
    lsl_associative_set(a, std::string("b"), 2);
    lsl_associative_set(a, std::string("a"), 1);
    lsl_associative_set(a, std::string("b"), 3);
    check(lsl_associative_count(a) == 2 && a->own_heap == 76 && number(lsl_associative_value(a, 0)) == 1,
          "Insert/replace originalstate mismatch");
    lsl_associative_set(a, std::string("a"), LslNullObject{});
    check(lsl_associative_count(a) == 1 && a->own_heap == 70 &&
              std::holds_alternative<LslNullObject>(lsl_associative_get(a, std::string("a"))),
          "Remove/missing mismatch");
    a = create();
    lsl_associative_set(a, 1, 10);
    lsl_associative_set(a, 1.0, 20);
    lsl_associative_set(a, std::string("1"), 30);
    lsl_associative_set(a, framework::Vector3d{1, 2, 3}, 40);
    lsl_associative_set(a, LslRotation{0, 0, 0, 1}, 50);
    lsl_associative_set(a, list({LslBoxedInteger{1}, LslBoxedInteger{2}}), 60);
    check(a->own_heap == 182 && lsl_associative_count(a) == 6, "Measured mixedkey ledger mismatch");
    const std::array<std::string_view, 6> order{"Double", "Int32",   "Quaternion",
                                                "String", "Vector3", "XMRArrayListKey"};
    for (std::size_t i = 0; i < order.size(); ++i)
        check(a->entries[i].key->type_name == order[i], "CLRtypename keyorder mismatch");
    a = create();
    lsl_associative_set(a, 1, 10);
    lsl_associative_set(a, list({LslBoxedInteger{1}}), 20);
    lsl_associative_set(a, std::string("x"), 30);
    lsl_associative_set(a, list({LslBoxedString{"x"}}), 40);
    check(lsl_associative_count(a) == 2 && a->own_heap == 78 && number(lsl_associative_get(a, 1)) == 20 &&
              number(lsl_associative_get(a, std::string("x"))) == 40,
          "SingletonList normalization mismatch");
    a = create();
    const auto alias = a;
    const auto payload = list({LslBoxedInteger{1}, LslBoxedInteger{2}});
    lsl_associative_set(a, std::string("k"), payload);
    check(a->own_heap == 90 && std::get<std::shared_ptr<const LslList>>(lsl_associative_get(alias, std::string("k"))) ==
                                   std::get<std::shared_ptr<const LslList>>(payload),
          "StoredListreference wascopied");
    lsl_associative_clear(alias);
    check(lsl_associative_count(a) == 0 && a->own_heap == 64, "Aliasclear mismatch");
    a = create();
    lsl_associative_set(a, 3, std::string("c"));
    lsl_associative_set(a, 1, std::string("a"));
    lsl_associative_set(a, 2, std::string("b"));
    check(a->own_heap == 82 && number(lsl_associative_index(a, 1)) == 2 && number(lsl_associative_index(a, 2)) == 3,
          "Ordinalenumeration mismatch");
    check(std::holds_alternative<LslNullObject>(lsl_associative_index(a, 3)), "Outofrangeordinal mustundef");
    bool failed = false;
    try {
        lsl_associative_get(a, LslNullObject{});
    } catch (const std::exception &e) {
        failed = std::string(e.what()) == "ArgumentNullException: Value cannot be null. (Parameter 'key')";
    }
    check(failed, "Exact nullkey fault mismatch");
    failed = false;
    try {
        lsl_associative_value(a, -1);
    } catch (const std::exception &e) {
        failed = std::string(e.what()) == "IndexOutOfRangeException: Index was outside the bounds of the array.";
    }
    check(failed, "Exactnegativeordinalfault mismatch");
}

void policy_and_identity() {
    auto a = create();
    const auto key = list({LslBoxedInteger{1}, LslBoxedInteger{2}});
    const auto boxed = make_lsl_object_box(LslBoxedInteger{19});
    lsl_associative_set(a, key, boxed);
    check(std::get<std::shared_ptr<const LslList>>(lsl_associative_index(a, 0)) ==
              std::get<std::shared_ptr<const LslList>>(key),
          "Compositeindex didnotreturnoriginalList");
    check(std::get<std::shared_ptr<const LslObjectBox>>(lsl_associative_get(a, key)) ==
              std::get<std::shared_ptr<const LslObjectBox>>(boxed),
          "Objectbox reference wasnormalized asvalue");
    const auto before = a->own_heap;
    const auto stored = a->entries[0].value;
    unsigned calls = 0;
    LslAssociativeHeapHooks reject;
    reject.check_delta = [&](std::int32_t) {
        ++calls;
        throw std::runtime_error("quota");
    };
    bool failed = false;
    try {
        lsl_associative_set(a, std::string("reject"), std::string("large"), reject);
    } catch (const std::exception &) {
        failed = true;
    }
    check(failed && calls == 1 && a->own_heap == before && a->entries.size() == 1 &&
              std::get<std::shared_ptr<const LslObjectBox>>(a->entries[0].value) ==
                  std::get<std::shared_ptr<const LslObjectBox>>(stored),
          "Policyrejection changedledger orcontent");
    failed = false;
    try {
        lsl_associative_clear(a, reject);
    } catch (const std::exception &) {
        failed = true;
    }
    check(failed && a->own_heap == before && a->entries.size() == 1, "Rejectedclear changedstate");
    const auto shorter = lsl_associative_key(list({99, 99})), longer = lsl_associative_key(list({0, 0, 0}));
    check(lsl_associative_compare(*shorter, *longer) < 0, "Compositekey mustlengthbeforecontents");
    // A direct associative Object reference has zero recursive value size: its
    // own64 is independently owned, never aggregated into this container ledger.
    auto child = create();
    a = create();
    lsl_associative_set(a, 1, child);
    check(a->own_heap == 68, "Nestedassoc ownheap incorrectlyaggregated");
}

void boxed_key_identity() {
    auto a = create();
    const auto raw = make_lsl_object_box(std::int32_t{17});
    lsl_associative_set(a, raw, raw);
    const auto pointer = std::get<std::shared_ptr<const LslObjectBox>>(raw);
    for (unsigned i = 0; i < 3; ++i)
        check(std::get<std::shared_ptr<const LslObjectBox>>(lsl_associative_index(a, 0)) == pointer,
              "Raw CLR key box identity lost or reboxed by index");
    check(std::get<std::shared_ptr<const LslObjectBox>>(lsl_associative_value(a, 0)) == pointer,
          "Shared original key/value ObjectBox alias split");
    const auto equivalent = make_lsl_object_box(std::int32_t{17});
    const auto replacement = std::get<std::shared_ptr<const LslObjectBox>>(equivalent);
    check(replacement != pointer, "Equivalent raw key probe must use distinct CLR box");
    lsl_associative_set(a, equivalent, equivalent);
    check(lsl_associative_count(a) == 1 &&
              std::get<std::shared_ptr<const LslObjectBox>>(lsl_associative_index(a, 0)) == pointer &&
              std::get<std::shared_ptr<const LslObjectBox>>(lsl_associative_value(a, 0)) == replacement &&
              std::get<std::shared_ptr<const LslObjectBox>>(lsl_associative_get(a, raw)) == replacement,
          "Equivalent-key replacement must retain original key box and exact new value box");
    const auto sdk = make_lsl_object_box(LslBoxedInteger{19});
    lsl_associative_set(a, sdk, std::int32_t{1});
    const auto cleaned = std::get<std::shared_ptr<const LslObjectBox>>(lsl_associative_index(a, 1));
    check(cleaned != std::get<std::shared_ptr<const LslObjectBox>>(sdk) &&
              std::holds_alternative<std::int32_t>(cleaned->value) &&
              std::get<std::shared_ptr<const LslObjectBox>>(lsl_associative_index(a, 1)) == cleaned,
          "SDK normalization did not cache one cleaned raw key box");
}

void restore_entry_admission() {
    auto a = create();
    std::vector<std::int32_t> deltas;
    LslAssociativeHeapHooks hooks;
    hooks.check_delta = [&](std::int32_t delta) { deltas.push_back(delta); };
    lsl_associative_restore_entry(a, std::string("x"), LslNullObject{}, hooks);
    check(a->own_heap == 66 && lsl_associative_count(a) == 1 &&
              std::holds_alternative<LslNullObject>(lsl_associative_value(a, 0)) &&
              deltas == std::vector<std::int32_t>{2},
          "Migration Add must retain storednull andpreflightkeybytes");
    bool duplicate = false;
    try {
        lsl_associative_restore_entry(a, std::string("x"), std::int32_t{7}, hooks);
    } catch (const std::invalid_argument &) {
        duplicate = true;
    }
    check(duplicate && deltas == std::vector<std::int32_t>({2, 6}) && a->own_heap == 72 && a->entries.size() == 1 &&
              std::holds_alternative<LslNullObject>(a->entries[0].value),
          "Duplicate migration Add must preflight/debit before duplicatefailure, preservingoldentry");
    hooks.check_delta = [](std::int32_t) { throw std::runtime_error("quota"); };
    bool rejected = false;
    try {
        lsl_associative_restore_entry(a, std::string("y"), std::int32_t{9}, hooks);
    } catch (const std::runtime_error &) {
        rejected = true;
    }
    check(rejected && a->own_heap == 72 && a->entries.size() == 1, "Rejected migration preflight mutatedstate");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected frozenphase42assoc reference directory");
        const auto proof = read(std::filesystem::path(argv[1]) / "verification.json");
        check(framework::sha256_hex(proof) == "bd7b77207fe01845b060fe70415e7d8088db75ea18f8bf9e15c84b8792d1d1a9",
              "Frozenoriginalproof changed");
        measured_cases();
        policy_and_identity();
        restore_entry_admission();
        boxed_key_identity();
        std::cout << "Bounded associative API controls; no source/checkpoint/runtimequota parity claim.\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
