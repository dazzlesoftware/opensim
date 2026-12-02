"""Reproduce the supplemental declaration wires without changing frozen219."""

import copy
import hashlib
import json
from pathlib import Path
import struct
import sys


def sha256(payload):
    return hashlib.sha256(payload).hexdigest()


def main():
    reference, controls, output = map(Path, sys.argv[1:])
    assert not output.exists(), "Refusing to overwrite provenance evidence"
    output.mkdir(parents=True)
    sys.path.insert(0, str(controls.resolve()))
    from portable_record_support import Reader, text

    mutations = {
        "forward_caller_return_abi": ("return_type", "string"),
        "forward_parameter_type": ("parameter_type", "object"),
        "forward_parameter_name": ("parameter_name", "wrong"),
        "forward_instance_type": ("instance_type", "object"),
    }
    observations = []
    for platform in ("windows", "linux"):
        original = (reference / platform / "forwarded_parameter" / "original.yobj").read_bytes()
        reader = Reader(original)
        reader.methods()
        before = reader.declarations["Forward(Item[])"]
        assert before["return_type"] == "int"
        assert before["arguments"] == [("xmrsuper", "$xmrthis"), ("sdtclobj", "items")]
        for label, (field, value) in mutations.items():
            declaration = copy.deepcopy(before)
            if field == "return_type":
                declaration["return_type"] = value
            else:
                index = 0 if field == "instance_type" else 1
                argument = list(declaration["arguments"][index])
                argument[1 if field == "parameter_name" else 0] = value
                declaration["arguments"][index] = tuple(argument)
            encoded = bytes([5]) + text(declaration["name"]) + text(declaration["return_type"])
            encoded += struct.pack("<i", len(declaration["arguments"]))
            for kind, name in declaration["arguments"]:
                encoded += text(kind) + text(name)
            payload = original[:before["start"]] + encoded + original[before["end"]:]
            decoded = Reader(payload)
            decoded.methods()
            after = decoded.declarations["Forward(Item[])"]
            assert after["arguments"] == declaration["arguments"]
            assert after["return_type"] == declaration["return_type"]
            for index in range(2):
                for component in range(2):
                    changed = (field == "parameter_name" and index == 1 and component == 1) or (
                        field == "parameter_type" and index == 1 and component == 0
                    ) or (field == "instance_type" and index == 0 and component == 0)
                    assert (after["arguments"][index][component] != before["arguments"][index][component]) == changed
            published = controls / "wire-v3" / platform / "forwarded_parameter" / (label + ".yobj")
            assert payload == published.read_bytes(), "Supplement differs from published219 wire"
            destination = output / platform / (label + ".yobj")
            destination.parent.mkdir(exist_ok=True)
            destination.write_bytes(payload)
            observations.append({
                "platform": platform,
                "label": label,
                "sourceSha256": sha256(original),
                "publishedSha256": sha256(payload),
                "before": {"return_type": before["return_type"], "arguments": before["arguments"]},
                "after": {"return_type": after["return_type"], "arguments": after["arguments"]},
                "byteExactPublishedMatch": True,
            })
    (output / "verification.json").write_bytes((json.dumps({
        "cases": observations,
        "count": 8,
        "frozen219Changed": False,
        "nativeExecuted": False,
    }, indent=2) + "\n").encode("ascii"))


if __name__ == "__main__":
    main()
