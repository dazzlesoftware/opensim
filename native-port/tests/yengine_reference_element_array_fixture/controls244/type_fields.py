"""Generate real object-wire mutations from immutable148 and227 references."""

import hashlib
import json
from pathlib import Path
import struct

from portable_record_support import Reader, text

ROOT = Path(__file__).resolve().parent


def fields(payload):
    reader = Reader(payload)
    result = {}

    def field(name, string=False):
        start = reader.position
        value = reader.string() if string else reader.number()
        result[name] = (start, reader.position, value, string)
        return value

    assert reader.take(11) == b"YObjectCode" and reader.number() == -11
    field("source_hash", True)
    for _ in range(11):
        reader.number()
    for _ in range(reader.number()):
        reader.string()
    while reader.string():
        reader.string()
        reader.number()
    while True:
        start = reader.position
        name = reader.string()
        if not name:
            break
        result[name + ".name"] = (start, reader.position, name, True)
        reader.string()
        reader.number()
        reader.number()
        start = reader.position
        kind = reader.take(1)[0]
        result[name + ".kind"] = (start, reader.position, kind, "byte")
        field(name + ".index")
        if kind in (2, 3):
            continue
        if kind == 1:
            field(name + ".return", True)
            for index in range(reader.number()):
                field(name + ".arg" + str(index), True)
            continue
        assert kind == 0
        for lane in range(11):
            field(name + ".lane" + str(lane))
        field(name + ".virtual")
        field(name + ".base", True)
        if field(name + ".rank"):
            field(name + ".element", True)
        while reader.number() >= 0:
            reader.string()
            reader.string()
        for _ in range(reader.number()):
            reader.string()
            for _ in range(reader.number()):
                reader.number()
                reader.string()
                reader.string()
    return result


def main():
    output = ROOT / "wire"
    assert not output.exists()
    rows = []
    sources = (("148", "script-reference-arrays-phase148-reference", ("source_interface", "named_delegate")),
               ("227", "script-interface-delegate-array-contexts-phase227-reference",
                ("interface_local", "interface_parameter", "delegate_local", "delegate_parameter")))
    for reference, folder, names in sources:
        for platform in ("windows", "linux"):
            for name in names:
                original = (ROOT.parent / folder / platform / name / "original.yobj").read_bytes()
                layout = fields(original)
                interface = name.startswith("interface") or name == "source_interface"
                wrapper = "Reader[]" if interface else "Callback[]"
                changes = [("source_hash", "0" * 32), (wrapper + ".rank", 2),
                           (wrapper + ".element", "object"), (wrapper + ".lane3", 2),
                           (wrapper + ".lane5", 2), (wrapper + ".base", "object"),
                           (wrapper + ".virtual", 1)]
                if interface:
                    changes.append(("Reader.kind", 3))
                else:
                    changes.extend([("Callback.return", "string"), ("Callback.arg0", "string"),
                                    ("Callback.name", "Other")])
                for key, replacement in changes:
                    start, end, before, kind = layout[key]
                    assert replacement != before
                    encoded = text(replacement) if kind is True else bytes([replacement]) if kind == "byte" else struct.pack("<i", replacement)
                    payload = original[:start] + encoded + original[end:]
                    Reader(payload).methods()
                    decoded = fields(payload)
                    if key != "Callback.name":
                        assert decoded[key][2] == replacement
                    path = output / reference / platform / name / (key.replace("[]", "Array") + ".yobj")
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_bytes(payload)
                    rows.append({"reference": reference, "platform": platform, "name": name,
                                 "label": key, "before": before, "after": replacement,
                                 "path": path.relative_to(ROOT).as_posix(),
                                 "sha256": hashlib.sha256(payload).hexdigest()})
                if name.endswith("parameter"):
                    reader = Reader(original)
                    reader.methods()
                    identity = "Echo(" + ("Reader" if interface else "Callback") + "[])"
                    for parameter in (True, False):
                        header = reader.declarations[identity]
                        arguments = list(header["arguments"])
                        result_type = header["return_type"]
                        if parameter:
                            arguments[1] = ("object", arguments[1][1])
                        else:
                            result_type = "string"
                        encoded = bytes([5]) + text(identity) + text(result_type)
                        encoded += struct.pack("<i", len(arguments))
                        for kind, argument_name in arguments:
                            encoded += text(kind) + text(argument_name)
                        payload = original[:header["start"]] + encoded + original[header["end"]:]
                        parsed = Reader(payload)
                        parsed.methods()
                        assert parsed.declarations[identity]["arguments"] == arguments
                        label = "callee_array_parameter_abi" if parameter else "callee_array_return_abi"
                        path = output / reference / platform / name / (label + ".yobj")
                        path.write_bytes(payload)
                        rows.append({"reference": reference, "platform": platform, "name": name,
                                     "label": label, "path": path.relative_to(ROOT).as_posix(),
                                     "sha256": hashlib.sha256(payload).hexdigest()})
    (ROOT / "inventory.json").write_bytes((json.dumps({"groups": 12, "negative": len(rows), "cases": rows}, indent=2) + "\n").encode("ascii"))


if __name__ == "__main__":
    main()
