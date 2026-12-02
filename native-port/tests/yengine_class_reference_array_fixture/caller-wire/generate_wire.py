"""Create portable caller-argument controls without executing original IL."""

import copy
import hashlib
import json
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parent
REFERENCES = {
    "storage": ROOT.parent / "script-class-array-contexts-phase155-reference",
    "retention": ROOT.parent / "script-class-array-retention-phase175-reference",
}


def text(value):
    payload = value.encode("utf-8")
    count = len(payload)
    prefix = bytearray()
    while count >= 128:
        prefix.append((count & 127) | 128)
        count >>= 7
    prefix.append(count)
    return bytes(prefix) + payload


class Reader:
    def __init__(self, payload):
        self.payload = payload
        self.position = 0
        self.source_file = ""

    def take(self, count):
        result = self.payload[self.position:self.position + count]
        assert len(result) == count
        self.position += count
        return result

    def number(self):
        return struct.unpack("<i", self.take(4))[0]

    def string(self):
        count = shift = 0
        while True:
            byte = self.take(1)[0]
            count |= (byte & 127) << shift
            if byte < 128:
                return self.take(count).decode("utf-8")
            shift += 7
            assert shift <= 28

    def methods(self):
        assert self.take(11) == b"YObjectCode" and self.number() == -11
        self.string()
        for _ in range(11):
            self.number()
        for _ in range(self.number()):
            self.string()
        while self.string():
            self.string()
            self.number()
        while self.string():
            self.string()
            self.number()
            self.number()
            kind = self.take(1)[0]
            self.number()
            if kind == 1:
                self.string()
                for _ in range(self.number()):
                    self.string()
                continue
            assert kind == 0, "Unexpected interface type in ordinary-class fixtures"
            for _ in range(11):
                self.number()
            self.number()
            self.string()
            if self.number():
                self.string()
            while self.number() >= 0:
                self.string()
                self.string()
            for _ in range(self.number()):
                self.string()
                for _ in range(self.number()):
                    self.number()
                    self.string()
                    self.string()
        result = {}
        method = None
        while True:
            start = self.position
            kind = self.take(1)[0]
            if kind == 2:
                assert method is None and self.position == len(self.payload)
                return result
            if kind == 5:
                self.string()
                self.string()
                for _ in range(self.number()):
                    self.string()
                    self.string()
                continue
            if kind == 0:
                name = self.string()
                method = {"start": self.position, "records": []}
                result[name] = method
                continue
            if kind == 1:
                method["end"] = start
                method = None
                continue
            assert method is not None
            record = {"kind": kind, "integers": [], "strings": []}
            if kind in (3, 4):
                record["integers"] = [self.number()]
                record["strings"] = [self.string() for _ in range(2 if kind == 4 else 1)]
            elif kind == 6:
                record["integers"] = [self.number()]
            elif kind == 21:
                record["strings"] = [self.string()]
            elif kind not in (20, 22, 23):
                assert 7 <= kind <= 19
                marker = self.string()
                if marker:
                    self.source_file = marker
                record.update(marker=marker, file=self.source_file, line=self.number(), column=self.number(),
                              opcode=struct.unpack("<H", self.take(2))[0])
                if kind == 8:
                    record["strings"] = [self.string(), self.string()]
                elif kind in (9, 11, 17):
                    record["integers"] = [self.number()]
                elif kind in (10, 13, 18):
                    record["strings"] = [self.string()]
                elif kind in (12, 14):
                    record["strings"] = [self.string() for _ in range(2 if kind == 12 else 1)]
                    record["strings"] += [self.string() for _ in range(self.number())]
                elif kind in (15, 16):
                    self.take(8 if kind == 15 else 4)
                elif kind == 19:
                    record["integers"] = [self.number() for _ in range(self.number())]
            record["raw"] = self.payload[start:self.position]
            method["records"].append(record)


def encode(record):
    kind = record["kind"]
    if kind == 4:
        return bytes([kind]) + struct.pack("<i", record["integers"][0]) + b"".join(map(text, record["strings"]))
    result = bytes([kind]) + text(record["marker"])
    result += struct.pack("<iiH", record["line"], record["column"], record["opcode"])
    if kind in (9, 17):
        result += struct.pack("<i", record["integers"][0])
    elif kind in (10, 13, 18):
        result += text(record["strings"][0])
    elif kind == 8:
        result += b"".join(map(text, record["strings"]))
    else:
        assert kind == 7
    return result


def main():
    output = ROOT / "wire-v3"
    assert not output.exists(), "Refusing to replace frozen controls"
    output.mkdir()
    inventory = []
    fixtures = [("storage", "array_parameter"), ("retention", "ephemeral_retained"),
                ("retention", "ephemeral_cleared"), ("retention", "all_roots_cleared"),
                ("retention", "all_roots_rebound")]
    for platform in ("windows", "linux"):
        for reference, name in fixtures:
            original = (REFERENCES[reference] / platform / name / "original.yobj").read_bytes()
            all_methods = Reader(original).methods()
            assert "Item.$new()" in all_methods
            method = all_methods["default state_entry"]
            records = method["records"]
            calls = [i for i, record in enumerate(records) if record.get("strings") == ["Echo(Item[])"]]
            assert len(calls) == 1
            call = calls[0]
            active = [i for i in range(call) if "opcode" in records[i]]
            load = active[-1]
            instance = active[-2]
            local_id = records[load]["integers"][0]
            stores = [i for i in range(call) if records[i]["kind"] == 9
                      and records[i].get("opcode") in (0x13, 0xFE0E)
                      and records[i]["integers"] == [local_id]]
            assert len(stores) == 1
            store = stores[0]
            producer_ops = [i for i in range(store) if "opcode" in records[i]]
            declarations = [record["integers"][0] for record in records if record["kind"] == 4]
            ordinal = declarations.index(local_id)
            renumber = {number: 1000 + 7 * i for i, number in enumerate(declarations)}

            def emit(label, accepted, mutate):
                changed = copy.deepcopy(records)
                mutate(changed)
                payload = original[:method["start"]] + b"".join(r["raw"] for r in changed)
                payload += original[method["end"]:]
                decoded = Reader(payload).methods()["default state_entry"]["records"]
                assert len(decoded) == len(changed)
                path = output / platform / name / (label + ".yobj")
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(payload)
                inventory.append({"reference": reference, "platform": platform, "name": name,
                                  "label": label, "accepted": accepted,
                                  "path": path.relative_to(ROOT).as_posix(),
                                  "sha256": hashlib.sha256(payload).hexdigest(),
                                  "record": load, "kind": decoded[load]["kind"],
                                  "opcode": decoded[load].get("opcode"),
                                  "integers": decoded[load]["integers"], "strings": decoded[load]["strings"]})

            def update(changed, index, **fields):
                changed[index].update(fields)
                changed[index]["raw"] = encode(changed[index])

            emit("canonical_original", True, lambda changed: None)
            emit("numeric_physical_local", True,
                 lambda changed: update(changed, load, kind=17, opcode=0xFE0C, integers=[ordinal], strings=[]))

            def renumbered(changed, wrong=False):
                for i, record in enumerate(changed):
                    if record["kind"] in (4, 9):
                        update(changed, i, integers=[renumber[record["integers"][0]]])
                update(changed, load, kind=17, opcode=0xFE0C,
                       integers=[renumber[local_id] if wrong else ordinal], strings=[])

            emit("renumbered_logical_numeric_physical", True, renumbered)
            emit("numeric_logical_id_is_not_physical", False, lambda changed: renumbered(changed, True))
            emit("string_local_load", False,
                 lambda changed: update(changed, load, kind=18, opcode=0xFE0C, integers=[], strings=["junk"]))
            emit("heap_instead_of_instance", False,
                 lambda changed: update(changed, instance, integers=[declarations[1]]))
            emit("instance_instead_of_argument_temp", False,
                 lambda changed: update(changed, load, integers=[declarations[0]]))
            emit("call_coordinate", False,
                 lambda changed: update(changed, call, column=changed[call]["column"] + 1))
            emit("store_coordinate", False,
                 lambda changed: update(changed, store, column=changed[store]["column"] + 1))
            emit("wrong_callee", False,
                 lambda changed: update(changed, call, strings=["Item.$new()"]))
            emit("string_temp_store", False,
                 lambda changed: update(changed, store, kind=18, opcode=0xFE0E, integers=[], strings=["junk"]))
            producer = producer_ops[-1]
            producer_instance = producer_ops[-2] if records[producer]["kind"] == 13 else producer_ops[-5]
            emit("producer_instance_coordinate", False,
                 lambda changed: update(changed, producer_instance,
                                        column=changed[producer_instance]["column"] + 1))
            emit("producer_coordinate", False,
                 lambda changed: update(changed, producer, column=changed[producer]["column"] + 1))
            if records[producer]["kind"] == 13:
                emit("wrong_completed_helper", False,
                     lambda changed: update(changed, producer, strings=["Item.$new()"] ))
            else:
                bank = producer_ops[-2]
                assert records[bank]["kind"] == 17
                emit("wrong_global_bank", False,
                     lambda changed: update(changed, bank, integers=[records[bank]["integers"][0] + 1]))
                emit("string_compact_bank", False,
                     lambda changed: update(changed, bank, kind=18, opcode=0x16, integers=[], strings=["junk"]))
    (ROOT / "inventory.json").write_text(json.dumps({"cases": inventory}, indent=2) + "\n", encoding="ascii")
    print(json.dumps({"positive": sum(row["accepted"] for row in inventory),
                      "negative": sum(not row["accepted"] for row in inventory)}, indent=2))


if __name__ == "__main__":
    main()
