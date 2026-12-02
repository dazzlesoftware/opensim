import hashlib
import json
from pathlib import Path


ROOT = Path(__file__).resolve().parent


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def fault(value):
    return None if value is None else {key: value[key] for key in ("type", "message")}


def heaps(state):
    keys = ("heap_used", "arrays_heap_used", "locals_heap_used")
    result = {key: state[key] for key in keys}
    assert all(type(value) is int for value in result.values())
    return result


rows = []
for platform in ("windows", "linux"):
    for name in ("null_base", "replaced_other", "replaced_null"):
        directory = ROOT / platform / name
        fresh_directory = ROOT / (platform + "-fresh") / name
        primary = json.loads((directory / "metadata.json").read_text())
        fresh = json.loads((fresh_directory / "metadata.json").read_text())
        assert primary["accepted"] and primary["suspended"] and primary["migrated"]
        assert fresh["accepted"] and fresh["imported_capture"]
        assert primary["binary_load_exception"] is None
        assert primary["queue_restore_exception"] is None
        assert primary["source_hash"] == fresh["source_hash"]
        assert (directory / "source.lsl").read_bytes() == (fresh_directory / "source.lsl").read_bytes()
        expected = {"type": "System.Exception", "message": "frame mismatch Work(integer) vs Other(integer)"} if name == "replaced_other" else {"type": "System.NullReferenceException", "message": "Object reference not set to an instance of an object."}
        for error in (primary["resume_exception"], primary["live_resume_exception"], fresh["initial_exception"]):
            assert fault(error) == expected, (platform, name, fault(error))
        for stage in (primary["initial"], primary["after_load"], primary["live_resume"], primary["final"], fresh["initial"]):
            assert {key: stage["globals"][key]["value"] for key in ("calls", "otherCalls", "result", "after")} == {"calls": 1, "otherCalls": 0, "result": 0, "after": 0}
        assert primary["final"]["globals"] == fresh["initial"]["globals"]
        assert heaps(primary["final"]) == heaps(fresh["initial"])
        holder = primary["initial"]["globals"]["h"]
        if name == "null_base":
            assert holder["type"] == "null"
            own_heap = None
        else:
            own_heap = holder["arrays_heap_use"]
            field = holder["instance_fields"]["iarObjects"][0]
            assert own_heap == (8 if name == "replaced_other" else 0)
            assert field["method"] == "Other(integer)" if name == "replaced_other" else field["type"] == "null"
        rows.append({"platform": platform, "name": name, "sourceSha256": sha(directory / "source.lsl"), "snapshotSha256": sha(directory / "snapshot.bin"), "objectSha256": sha(directory / "original.yobj"), "metadataSha256": sha(directory / "metadata.json"), "freshMetadataSha256": sha(fresh_directory / "metadata.json"), "fault": expected, "captureHeaps": heaps(primary["initial"]), "finalHeaps": heaps(primary["final"]), "currentHolderOwnHeap": own_heap, "firstFreshResumeMatches": True})

report = {"scope": "Actual original normal-source null/replaced global Holder base before Work Sleep; no native parity claim.", "passed": True, "nativeParityVerified": False, "captures": 6, "firstFreshImports": 6, "sourceGeneratorSha256": sha(ROOT / "Reference.cs"), "portableDllSha256": sha(ROOT / "bin/Release/net8.0/Reference.dll"), "observed": "Wake rereads current global h, then its field. Null h or replacement Holder with null field faults NRE; replacement Holder containing Other faults Work-vs-Other before Other body. LOAD succeeds; calls1/otherCalls0/result0/after0. All FIRST fresh globals, source bytes/hash, faults and three integer heap ledgers match primary final.", "cases": rows}
for name in ("verification.json", "manifest.json"):
    assert not (ROOT / name).exists(), "Frozen output already exists"
(ROOT / "verification.json").write_text(json.dumps(report, indent=2) + "\n")
files = {path.relative_to(ROOT).as_posix(): sha(path) for path in sorted(ROOT.rglob("*")) if path.is_file() and "obj" not in path.relative_to(ROOT).parts and path.name != "manifest.json"}
(ROOT / "manifest.json").write_text(json.dumps({"files": files}, indent=2) + "\n")
print(json.dumps({"captures": len(rows), "verification": sha(ROOT / "verification.json"), "manifest": sha(ROOT / "manifest.json")}, indent=2))
