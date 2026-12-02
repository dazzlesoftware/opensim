"""Generate wire-valid source-authority negatives; public registry controls follow."""

import hashlib
import json
from pathlib import Path
import struct

from portable_record_support import Reader, text
from type_fields import fields

ROOT = Path(__file__).resolve().parent


def main():
    output = ROOT / "wire"
    assert not output.exists()
    rows = []
    for platform in ("windows", "linux"):
        for name in ("ordinary_rank2", "interface_rank2", "delegate_rank2", "ordinary_nested"):
            original = (ROOT.parent / "script-reference-array-ranks-phase239-reference" /
                        platform / name / "original.yobj").read_bytes()
            layout = fields(original)
            wrapper = {"ordinary_rank2": "Item[,]", "interface_rank2": "Reader[,]",
                       "delegate_rank2": "Callback[,]", "ordinary_nested": "Item[][]"}[name]
            rank = layout[wrapper + ".rank"][2]
            changes = [("source_hash", "0" * 32), (wrapper + ".rank", rank + 1),
                       (wrapper + ".element", "Foreign"), (wrapper + ".lane3", rank + 1),
                       (wrapper + ".lane5", 2), (wrapper + ".base", "object"),
                       (wrapper + ".virtual", 1)]
            if name == "ordinary_nested":
                changes.extend([(wrapper + ".element", wrapper), ("Item[].rank", 2),
                                ("Item[].lane3", 2), ("Item[].lane5", 2),
                                ("Item[].name", "Other[]"), ("Item.name", "Other"),
                                ("Item[].index", layout[wrapper + ".index"][2])])
            elif name == "ordinary_rank2":
                changes.append(("Item.name", "Other"))
            elif name == "interface_rank2":
                changes.append(("Reader.kind", 3))
            else:
                changes.extend([("Callback.return", "string"), ("Callback.arg0", "string"),
                                ("Callback.name", "Other")])
            for number, (key, replacement) in enumerate(changes):
                start, end, before, kind = layout[key]
                assert before != replacement
                encoded = text(replacement) if kind is True else bytes([replacement]) if kind == "byte" else struct.pack("<i", replacement)
                payload = original[:start] + encoded + original[end:]
                Reader(payload).methods()
                label = key + "." + str(number)
                path = output / platform / name / (label.replace("[]", "Array").replace("[,]", "Rank2") + ".yobj")
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(payload)
                rows.append({"platform": platform, "name": name, "label": label,
                             "before": before, "after": replacement,
                             "path": path.relative_to(ROOT).as_posix(),
                             "sha256": hashlib.sha256(payload).hexdigest()})
    (ROOT / "inventory.json").write_bytes((json.dumps({
        "healthyGroups": 8, "negative": len(rows), "cases": rows
    }, indent=2) + "\n").encode("ascii"))


if __name__ == "__main__":
    main()
