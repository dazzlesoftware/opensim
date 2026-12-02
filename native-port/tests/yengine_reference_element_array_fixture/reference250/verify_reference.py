"""Verify the four genuine captures and their independent first fresh imports."""

import hashlib
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parent


def definitions(value, found):
    if isinstance(value, dict):
        if "reference_id" in value and value.get("type") in ("script_class", "clr_array", "delegate"):
            found[value["reference_id"]] = value
        for child in value.values():
            definitions(child, found)
    elif isinstance(value, list):
        for child in value:
            definitions(child, found)


def main():
    rows = []
    for platform in ("windows", "linux"):
        fresh = {row["name"]: row for row in json.loads((ROOT / (platform + "-fresh") / "metadata.json").read_bytes())}
        for row in json.loads((ROOT / platform / "metadata.json").read_bytes()):
            name = row["name"]
            other = fresh[name]
            interface = name == "interface_nested"
            assert row["accepted"] and row["suspended"] and row["migrated"] and other["imported_capture"]
            assert other["initial_exception"] is None
            for key in ("initial_exception", "live_resume_exception", "resume_exception",
                        "production_write_exception", "binary_load_exception", "queue_restore_exception"):
                assert row[key] is None
            for key in ("globals", "heap_used", "arrays_heap_used", "locals_heap_used"):
                assert row["final"][key] == other["initial"][key]
            assert row["source_hash"] == other["source_hash"]
            assert (ROOT / platform / name / "source.lsl").read_bytes() == (
                ROOT / (platform + "-fresh") / name / "source.lsl").read_bytes()
            if platform == "windows":
                assert row["process_id"] != other["process_id"]
            for key, value in row["sha256"].items():
                if key.startswith(("original_", "generator_")):
                    assert other["sha256"][key] == value
            stages = []
            for stage in ("initial", "after_load", "live_resume", "final"):
                state = row[stage]
                globals = state["globals"]
                terminal = stage in ("live_resume", "final")
                received = stage in ("after_load", "final")
                for key, value in (("flat", 1), ("total", 3), ("sleeps", 1), ("calls", int(terminal)),
                                   ("result", 5 if terminal else 0), ("after", int(terminal))):
                    assert globals[key]["value"] == value
                graph = {}
                definitions(state, graph)
                outer = graph[globals["values"]["reference_id"]]
                child = graph[globals["child"]["reference_id"]]
                backing = graph[outer["objects"][0]["reference_id"]]
                cells = graph[child["objects"][0]["reference_id"]]
                element = "Reader" if interface else "Callback"
                assert outer["script_type"] == element + "[][]" and outer["rank"] == 1
                assert outer["integers"] == [3] and outer["arrays_heap_use"] == 4
                assert child["script_type"] == element + "[]" and child["rank"] == 1
                assert child["integers"] == [2] and child["arrays_heap_use"] == (12 if received else 4)
                assert backing["clr"] == cells["clr"] == "System.Object[]"
                assert backing["length"] == 3 and cells["length"] == 2
                assert backing["items"][0]["reference_id"] == backing["items"][1]["reference_id"] == (
                    globals["childAlias"]["reference_id"]) == child["reference_id"]
                assert globals["arrayAlias"]["reference_id"] == outer["reference_id"]
                assert backing["items"][2]["type"] == globals["missingChild"]["type"] == "null"
                assert cells["items"][0]["type"] == globals["missing"]["type"] == "null"
                node = graph[globals["alias"]["reference_id"]]
                assert cells["items"][1]["reference_id"] == node["reference_id"]
                if interface:
                    assert node["clr"] == "System.Delegate[]" and node["length"] == 1
                    assert globals["view"]["reference_id"] == node["reference_id"]
                    assert node["items"][0]["method"] == "Item.Read()"
                    assert node["items"][0]["target"]["reference_id"] == globals["held"]["reference_id"]
                else:
                    assert node["type"] == "delegate" and node["method"] == "Work(integer)"
                    assert node["target"]["clr"] == "EventHelpersInstance"
                    assert node["reference_id"] == globals["held"]["reference_id"]
                heap = 48 if interface else 40
                assert [state[key] for key in ("heap_used", "arrays_heap_used", "locals_heap_used")] == [heap, heap, 0]
                if not terminal:
                    assert len(state["frames"]) == 1 and state["frames"][0]["function"] == "default state_entry"
                stages.append({"stage": stage, "globals": globals, "frames": state["frames"],
                               "outerOwnLedger": 4, "childOwnLedger": child["arrays_heap_use"],
                               "VMledgers": [heap, heap, 0]})
            rows.append({"platform": platform, "name": name, "captured": True,
                         "firstFreshImported": True, "sourceHash": row["source_hash"],
                         "stages": stages, "pins": row["sha256"]})
    proof = {"cases": rows, "actualCaptures": 4, "independentFirstFreshImports": 4,
             "allAccepted": True, "sourceSleepEntryCount": 1, "callCountAtCapture": 0,
             "callCountAtFinal": 1, "nativeVerified": False, "fullParity": False,
             "ledgerObservation": "Outer own4 remains4; child own4 live becomes12 received. VM Reader48/48/0 and Callback40/40/0 unchanged."}
    (ROOT / "verification.json").write_bytes((json.dumps(proof, indent=2) + "\n").encode("ascii"))
    files = [{"path": path.relative_to(ROOT).as_posix(),
              "sha256": hashlib.sha256(path.read_bytes()).hexdigest(), "bytes": path.stat().st_size}
             for path in sorted(ROOT.rglob("*")) if path.is_file()
             and "obj" not in path.relative_to(ROOT).parts and path.name != "manifest.json"]
    (ROOT / "manifest.json").write_bytes((json.dumps({"files": files}, indent=2) + "\n").encode("ascii"))
    for name in ("verification.json", "manifest.json"):
        print(name, hashlib.sha256((ROOT / name).read_bytes()).hexdigest())


if __name__ == "__main__":
    main()
