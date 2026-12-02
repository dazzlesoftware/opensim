"""Reproduce final219 record corrections; preserve all frozen inputs."""

import hashlib
import json
from pathlib import Path
import sys


def main():
    reference, controls, output = map(Path, sys.argv[1:])
    assert not output.exists()
    output.mkdir(parents=True)
    sys.path.insert(0, str(controls.resolve()))
    from portable_record_support import Reader, encode

    rows = []
    cases = (("mixed_local_global", "wrong_second_source_bank"),
             ("global_holder_field", "holder_global_bank"),
             ("forwarded_parameter", "wrong_instance_role"))
    for platform in ("windows", "linux"):
        for name, label in cases:
            original = (reference / platform / name / "original.yobj").read_bytes()
            forwarded = name == "forwarded_parameter"
            method_name = "Forward(Item[])" if forwarded else "default state_entry"
            method = Reader(original).methods()[method_name]
            records = method["records"]
            call = next(i for i, record in enumerate(records) if record["kind"] == 13
                        and record["strings"][0].startswith("Leaf(" if forwarded else "Echo("))
            operations = [i for i in range(call) if "opcode" in records[i]]
            if forwarded:
                record_index = operations[-2]
                record = records[record_index]
                assert record["kind"] == 7 and record["opcode"] == 2
                record["opcode"] = 3
                before, after = {"kind": 7, "opcode": 2}, {"kind": 7, "opcode": 3}
            else:
                temporary = records[operations[-1]]["integers"][0]
                store = next(i for i in range(call) if records[i]["kind"] == 9
                             and records[i].get("opcode") == 0xFE0E
                             and records[i]["integers"] == [temporary])
                preceding = [i for i in range(store) if "opcode" in records[i]]
                record_index = preceding[-2] if name == "mixed_local_global" else preceding[-6]
                record = records[record_index]
                expected = 0 if name == "mixed_local_global" else 1
                assert record["integers"] == [expected]
                before = {"integers": [expected]}
                record["integers"] = [1 - expected]
                after = {"integers": [1 - expected]}
            record["raw"] = encode(record)
            payload = original[:method["start"]] + b"".join(r["raw"] for r in records) + original[method["end"]:]
            decoded = Reader(payload).methods()[method_name]["records"][record_index]
            for key, value in after.items():
                assert decoded[key] == value
            published = controls / "wire-v3" / platform / name / (label + ".yobj")
            assert payload != original and payload == published.read_bytes()
            destination = output / platform / name / (label + ".yobj")
            destination.parent.mkdir(parents=True, exist_ok=True)
            destination.write_bytes(payload)
            rows.append({"platform": platform, "name": name, "label": label, "record": record_index,
                         "before": before, "after": after, "byteExactPublishedMatch": True,
                         "sha256": hashlib.sha256(payload).hexdigest()})
    (output / "verification.json").write_bytes((json.dumps({"cases": rows, "count": 6,
        "nativeExecuted": False, "frozenInputsChanged": False}, indent=2) + "\n").encode("ascii"))


if __name__ == "__main__":
    main()
