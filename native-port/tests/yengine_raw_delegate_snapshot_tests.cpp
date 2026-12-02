// Copyright (c) Contributors, http://opensimulator.org/
// BSD license: native-port/LICENSE.txt.
#include "yengine_utf16_test_support.hpp"
#include "opensim/script/yengine_object_code.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <map>

using namespace utf16_test;

namespace {
using Kind = YEngineManagedValue::Kind;

std::span<const std::uint8_t> bytes(const std::string &wire) {
    return {reinterpret_cast<const std::uint8_t *>(wire.data()), wire.size()};
}

const YEngineManagedArray &array(const YEngineManagedRef &node) {
    check(node && node->kind == Kind::Array, "Expected raw array");
    return std::get<YEngineManagedArray>(node->value);
}

struct Match {
    const YEngineObjectCode &object;
    std::map<std::int32_t, const YEngineManagedValue *> ids;
    std::map<const YEngineManagedValue *, std::int32_t> reverse;

    void identity(const YEngineManagedRef &raw, const network::Value &expected) {
        const auto id = network::osd_integer(expected.get("reference_id"));
        check(id > 0, "Original identity missing");
        const auto [a, inserted] = ids.emplace(id, raw.get());
        const auto [b, distinct] = reverse.emplace(raw.get(), id);
        check((inserted || a->second == raw.get()) && (distinct || b->second == id),
              "Raw alias/distinct identity differs");
    }

    void value(const YEngineManagedRef &raw, const network::Value &expected) {
        check(bool(raw), "Raw node missing");
        const auto type = expected.get("type").text;
        if (type == "null") {
            check(raw->kind == Kind::Null, "Raw null differs");
            return;
        }
        if (type == "unsupported") {
            check(raw->kind == Kind::Instance && expected.get("clr").text == "EventHelpersInstance",
                  "Unexpected original receiver marker");
            return;
        }
        if (type == "integer") {
            check(raw->kind == Kind::Integer &&
                      std::get<std::int32_t>(raw->value) == network::osd_integer(expected.get("value")),
                  "Raw integer differs");
            return;
        }
        if (type == "array_reference" || type == "script_class_reference" || type == "delegate_reference") {
            identity(raw, expected);
            return;
        }
        identity(raw, expected);
        if (type == "clr_array") {
            const auto &items = array(raw);
            const auto &observed = expected.get("items").array;
            check(items.size() == observed.size(), "Raw array length differs");
            if (expected.get("element_type").text == "System.Delegate")
                check(raw->element_type == "de", "Interface table element ABI differs");
            for (std::size_t i = 0; i < items.size(); ++i)
                value(items[i], observed[i]);
        } else if (type == "delegate") {
            check(raw->kind == Kind::Delegate, "Raw delegate tag lost");
            const auto &delegate = std::get<YEngineManagedDelegate>(raw->value);
            check(delegate.method == expected.get("method").text, "Raw qualified delegate method differs");
            const auto found = object.types.find(delegate.delegate_type);
            check(found != object.types.end() && found->second.kind == 1,
                  "Raw delegate type lacks original DTO type metadata");
            std::string signature = found->second.return_type + "(";
            for (std::size_t i = 0; i < found->second.argument_types.size(); ++i) {
                if (i)
                    signature += ",";
                signature += found->second.argument_types[i];
            }
            signature += ")";
            check(signature == expected.get("delegate_type").text, "Raw delegate exact source type differs");
            value(delegate.target, expected.get("target"));
        } else if (type == "script_class") {
            check(raw->kind == Kind::ScriptClass, "Raw class tag differs");
            const auto &instance = std::get<YEngineManagedScriptClass>(raw->value);
            const auto found = object.types.find(expected.get("script_type").text);
            check(found != object.types.end() && found->second.kind == 0 && instance.class_index == found->second.index,
                  "Raw class type/index differs");
            constexpr std::array<const char *, 11> lanes{"iarArrays",  "iarChars",     "iarFloats",     "iarIntegers",
                                                         "iarLists",   "iarObjects",   "iarRotations",  "iarStrings",
                                                         "iarVectors", "iarSDTClObjs", "iarSDTIntfObjs"};
            check(instance.instance_arrays.size() == lanes.size(), "Raw class lane inventory differs");
            for (std::size_t i = 0; i < lanes.size(); ++i) {
                const auto &items = array(instance.instance_arrays[i]);
                const auto &observed = expected.get("instance_fields").get(lanes[i]).array;
                check(items.size() == observed.size(), "Raw class lane size differs");
                for (std::size_t n = 0; n < items.size(); ++n)
                    value(items[n], observed[n]);
            }
        } else
            throw std::runtime_error("Unreviewed original raw graph value: " + type);
    }
};

void graph(const YEngineSnapshot &snapshot, const YEngineObjectCode &object, const network::Value &observed) {
    Match matcher{object};
    constexpr std::array<const char *, 11> lanes{"iarArrays",  "iarChars",     "iarFloats",     "iarIntegers",
                                                 "iarLists",   "iarObjects",   "iarRotations",  "iarStrings",
                                                 "iarVectors", "iarSDTClObjs", "iarSDTIntfObjs"};
    check(observed.get("globals").map.size() == object.globals.size(), "Original global inventory differs");
    for (const auto &global : object.globals) {
        const auto lane = std::ranges::find_if(lanes, [&](const char *name) { return global.type == name; });
        check(lane != lanes.end(), "Unreviewed global lane");
        const auto &items = array(snapshot.managed_globals[static_cast<std::size_t>(lane - lanes.begin())]);
        check(global.index >= 0 && static_cast<std::size_t>(global.index) < items.size(), "Global index differs");
        matcher.value(items[global.index], observed.get("globals").get(global.name));
    }
    const auto &frames = observed.get("frames").array;
    check(frames.size() == snapshot.managed_frames.size(), "Raw frame inventory differs");
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const auto &frame = snapshot.managed_frames[i];
        check(frame.function == frames[i].get("function").text &&
                  frame.call_no == network::osd_integer(frames[i].get("call_no")),
              "Raw qualified frame identity differs");
        const auto &slots = array(frame.slots);
        const auto &expected = frames[i].get("slot_values").array;
        check(slots.size() == expected.size(), "Raw frame slot inventory differs");
        for (std::size_t n = 0; n < slots.size(); ++n)
            matcher.value(slots[n], expected[n]);
    }
}

void evidence(const std::filesystem::path &root, std::string_view manifest_hash, std::string_view proof_hash,
              unsigned expected_count) {
    const auto manifest_text = read(root / "manifest.json");
    check(framework::sha256_hex(manifest_text) == manifest_hash, "Original manifest changed");
    const auto manifest = network::parse_osd_json(manifest_text);
    for (const auto &[name, hash] : manifest.get("files").map)
        check(framework::sha256_hex(read(root / name)) == hash.text, "Frozen original artifact changed: " + name);
    const auto proof_text = read(root / "verification.json");
    check(framework::sha256_hex(proof_text) == proof_hash, "Original proof changed");
    const auto proof = network::parse_osd_json(proof_text);
    unsigned count = 0;
    for (const auto &row : proof.get("cases").array) {
        if (row.get("captured").kind == network::Value::Kind::Boolean && !row.get("captured").boolean)
            continue;
        const auto platform = row.get("platform").text;
        const auto name = row.get("name").text;
        const auto folder = root / platform / name;
        const auto wire = read(folder / "snapshot.bin");
        const auto object_wire = read(folder / "original.yobj");
        check(framework::sha256_hex(wire) == row.get("snapshotSha256").text &&
                  framework::sha256_hex(object_wire) == row.get("objectSha256").text,
              "Original capture bytes changed");
        const auto snapshot = decode_yengine_snapshot(bytes(wire));
        const auto object = decode_yengine_object_code(bytes(object_wire));
        check(snapshot && object && !snapshot->lsl_projection_complete,
              "Original raw capture rejected or flattened to scalar projection");
        const auto meta = network::parse_osd_json(read(folder / "metadata.json"));
        graph(*snapshot, *object, meta.get("initial"));
        graph(*snapshot, *object, meta.get("after_load"));
        const auto fresh_text = read(root / (platform + "-fresh") / name / "metadata.json");
        check(framework::sha256_hex(fresh_text) == row.get("freshMetadataSha256").text,
              "Original fresh import metadata changed");
        const auto fresh = network::parse_osd_json(fresh_text);
        check(fresh.get("imported_capture").boolean, "Original fresh process did not import captured graph");
        const auto imported = decode_yengine_snapshot(bytes(wire));
        check(imported.has_value(), "Fresh original import input no longer decodes");
        graph(*imported, *object, meta.get("initial"));
        for (std::size_t n = 0; n < wire.size(); ++n)
            check(!decode_yengine_snapshot(bytes(wire).first(n)), "Truncated actual delegate snapshot accepted");
        ++count;
    }
    check(count == expected_count, "Raw original capture inventory differs");
}

void number(std::vector<std::uint8_t> &wire, std::int32_t value) {
    const auto bits = std::bit_cast<std::uint32_t>(value);
    for (unsigned shift = 0; shift < 32; shift += 8)
        wire.push_back(static_cast<std::uint8_t>(bits >> shift));
}

void text(std::vector<std::uint8_t> &wire, std::string_view value) {
    check(value.size() < 128, "Synthetic test text too long");
    wire.push_back(static_cast<std::uint8_t>(value.size()));
    wire.insert(wire.end(), value.begin(), value.end());
}

std::vector<std::uint8_t> envelope(const std::vector<std::uint8_t> &payload) {
    std::vector<std::uint8_t> wire{12, 0, 0, 0};
    number(wire, 0);
    number(wire, -1);
    for (unsigned lane = 0; lane < 11; ++lane) {
        if (lane == 5)
            wire.insert(wire.end(), payload.begin(), payload.end());
        else
            wire.push_back(0);
    }
    wire.push_back(0);
    return wire;
}

std::vector<std::uint8_t> root_array(unsigned count = 1) {
    std::vector<std::uint8_t> wire{9};
    text(wire, "ob");
    number(wire, static_cast<std::int32_t>(count));
    return wire;
}

std::vector<std::uint8_t> delegate_prefix(std::string_view method = "Box.Read()",
                                          std::string_view type = "$anondel$integer()") {
    auto wire = root_array();
    wire.push_back(18);
    text(wire, method);
    text(wire, type);
    return wire;
}

void controls() {
    auto pending = root_array(2);
    pending.push_back(18);
    text(pending, "Unbound()");
    text(pending, "UnknownType");
    pending.push_back(15);
    number(pending, 1);
    pending.push_back(15);
    number(pending, 1);
    const auto null_placeholder = decode_yengine_snapshot(envelope(pending));
    check(null_placeholder.has_value(), "Original pending-null delegate reference rejected");
    const auto &items = array(null_placeholder->managed_globals[5]);
    check(items[0] == items[1] && items[0]->kind == Kind::Delegate, "Delegate DUPREF alias split");
    check(std::get<YEngineManagedDelegate>(items[0]->value).target->kind == Kind::Null,
          "Pending delegate reference should be original null placeholder");
    // The DTO does not activate unknown names or assume a receiver ABI. Static
    // null/Instance targets and unbound scalar targets remain raw metadata.
    for (const std::uint8_t tag : {std::uint8_t{0}, std::uint8_t{17}, std::uint8_t{12}}) {
        auto raw = delegate_prefix();
        raw.push_back(tag);
        if (tag == 12)
            number(raw, 7);
        const auto decoded = decode_yengine_snapshot(envelope(raw));
        check(decoded.has_value(), "Raw non-class target incorrectly required executable class binding");
        const auto &delegate = std::get<YEngineManagedDelegate>(array(decoded->managed_globals[5])[0]->value);
        check(delegate.target->kind == static_cast<Kind>(tag), "Raw delegate target tag changed");
    }
    for (const auto method : {"", "Box.Read()"})
        for (const auto type : {"", "$anondel$integer()"})
            if (!*method || !*type) {
                auto bad = delegate_prefix(method, type);
                bad.push_back(0);
                check(!decode_yengine_snapshot(envelope(bad)), "Empty delegate method/type accepted");
            }
    for (const std::int32_t ref : {-1, 2, 2147483647}) {
        auto bad = delegate_prefix();
        bad.push_back(15);
        number(bad, ref);
        check(!decode_yengine_snapshot(envelope(bad)), "Unbound/future delegate target reference accepted");
    }
    auto malformed = root_array();
    malformed.insert(malformed.end(), {18, 255, 255, 255, 255, 8});
    check(!decode_yengine_snapshot(envelope(malformed)), "Overflowed delegate text length accepted");
    auto trailing = delegate_prefix();
    trailing.push_back(0);
    auto trailing_wire = envelope(trailing);
    trailing_wire.push_back(0);
    check(!decode_yengine_snapshot(trailing_wire), "Trailing delegate wire accepted");
    auto unsupported = delegate_prefix();
    unsupported.push_back(21);
    check(!decode_yengine_snapshot(envelope(unsupported)), "BinaryFormatter target unexpectedly activated");
    auto deep = root_array();
    for (unsigned i = 0; i < 65; ++i) {
        deep.push_back(18);
        text(deep, "Read()");
        text(deep, "D");
    }
    deep.push_back(0);
    check(!decode_yengine_snapshot(envelope(deep)), "Delegate target nesting limit bypassed");
    // Published array -> delegate -> class -> same published array. The pending
    // delegate itself is never published early; the enclosing array is.
    auto cycle = delegate_prefix();
    cycle.push_back(19);
    cycle.push_back(12);
    number(cycle, 0);
    for (unsigned lane = 0; lane < 11; ++lane) {
        if (lane == 5) {
            cycle.push_back(15);
            number(cycle, 0);
        } else
            cycle.push_back(0);
    }
    std::weak_ptr<const YEngineManagedValue> array_life, delegate_life, class_life;
    YEngineManagedRef external;
    {
        const auto snapshot = decode_yengine_snapshot(envelope(cycle));
        check(snapshot.has_value(), "Valid delegate/class/array cycle rejected");
        const auto root = snapshot->managed_globals[5];
        external = array(root)[0];
        const auto target = std::get<YEngineManagedDelegate>(external->value).target;
        check(target->kind == Kind::ScriptClass &&
                  std::get<YEngineManagedScriptClass>(target->value).instance_arrays[5] == root,
              "Cycle alias target changed");
        array_life = root;
        delegate_life = external;
        class_life = target;
    }
    collect_yengine_managed_cycles();
    check(!array_life.expired() && !delegate_life.expired() && !class_life.expired() &&
              external->kind == Kind::Delegate,
          "Externally rooted delegate graph collected");
    external.reset();
    collect_yengine_managed_cycles();
    check(array_life.expired() && delegate_life.expired() && class_life.expired(),
          "Unreachable delegate target cycle leaked");
}
} // namespace

int main(int argc, char **argv) {
    try {
        check(argc == 3, "Expected phase54 and phase55 frozen original evidence directories");
        evidence(argv[1], "28d8a0518c96291878eaf64bdc754eef00f099f8b01e98b9b38488547a330da5",
                 "2cd6b41a46a7c45240b84e9f67654758e7120980c865f1cef05ddd52b5f2d3bd", 6);
        evidence(argv[2], "6760804180fd0946e85af502a3b95962b53388dbc10008ec71e4f532b471b1bf",
                 "8b821785960781538f63f5a150faa9dd13fab7a3bbfd5a075e80b84a600e5fb1", 18);
        controls();
        collect_yengine_managed_cycles();
        std::cout << "PASS 24 original raw capture graphs +24 recorded fresh-import inputs; delegate identity/targets, "
                     "cycles, limits and malformed controls; native execution remains separate\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
