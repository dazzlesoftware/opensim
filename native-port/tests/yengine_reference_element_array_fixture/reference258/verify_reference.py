"""Verify field storage and a suspended producer without inventing captures."""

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
            field = name == "interface_ranked_field"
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
                for key, value in (("sleeps", 1), ("calls", int(terminal)), ("result", 5 if terminal else 0),
                                   ("after", int(terminal))):
                    assert globals[key]["value"] == value
                graph = {}
                definitions(state, graph)
                if field:
                    holder = graph[globals["holder"]["reference_id"]]
                    outer = graph[globals["arrayAlias"]["reference_id"]]
                    assert holder["script_type"] == "Holder"
                    assert holder["instance_fields"]["iarSDTClObjs"][0]["reference_id"] == outer["reference_id"]
                    assert outer["script_type"] == "Reader[,]" and outer["rank"] == 2
                    assert outer["integers"] == [2, 3] and outer["arrays_heap_use"] == (16 if received else 8)
                    backing = graph[outer["objects"][0]["reference_id"]]
                    assert backing["length"] == 6 and all(cell["type"] == "null" for cell in backing["items"][:5])
                    table = graph[globals["alias"]["reference_id"]]
                    assert backing["items"][5]["reference_id"] == globals["view"]["reference_id"] == table["reference_id"]
                    assert table["clr"] == "System.Delegate[]" and table["items"][0]["method"] == "Item.Read()"
                    assert table["items"][0]["target"]["reference_id"] == globals["held"]["reference_id"]
                    assert globals["flat"]["value"] == 5 and globals["total"]["value"] == 6
                    heap = 48
                else:
                    assert globals["makes"]["value"] == 1
                    child = graph[globals["child"]["reference_id"]]
                    assert globals["childAlias"]["reference_id"] == child["reference_id"]
                    assert child["script_type"] == "Callback[]" and child["arrays_heap_use"] == (12 if received else 4)
                    if terminal:
                        outer = graph[globals["values"]["reference_id"]]
                        assert globals["arrayAlias"]["reference_id"] == outer["reference_id"]
                    else:
                        assert globals["values"]["type"] == globals["arrayAlias"]["type"] == "null"
                        assert len(state["frames"]) == 2 and state["frames"][1]["function"] == "Make()"
                        outer = state["frames"][1]["slot_values"][0]
                        assert outer["type"] == "script_class"
                        assert state["frames"][0]["slots"] == 2
                    assert outer["script_type"] == "Callback[][]" and outer["integers"] == [3]
                    assert outer["arrays_heap_use"] == 4
                    backing = graph[outer["objects"][0]["reference_id"]]
                    assert backing["length"] == 3
                    assert backing["items"][0]["reference_id"] == backing["items"][1]["reference_id"] == child["reference_id"]
                    assert backing["items"][2]["type"] == globals["missingChild"]["type"] == "null"
                    cells = graph[child["objects"][0]["reference_id"]]
                    assert cells["length"] == 2 and cells["items"][0]["type"] == "null"
                    node = graph[globals["alias"]["reference_id"]]
                    assert cells["items"][1]["reference_id"] == globals["held"]["reference_id"] == node["reference_id"]
                    assert node["method"] == "Work(integer)" and node["target"]["clr"] == "EventHelpersInstance"
                    heap = 36
                assert globals["missing"]["type"] == "null"
                assert [state[key] for key in ("heap_used", "arrays_heap_used", "locals_heap_used")] == [heap, heap, 0]
                stages.append({"stage": stage, "globals": globals, "frames": state["frames"],
                               "VMledgers": [heap, heap, 0]})
            rows.append({"platform": platform, "name": name, "captured": True, "firstFreshImported": True,
                         "sourceHash": row["source_hash"], "stages": stages, "pins": row["sha256"]})
    proof = {"cases": rows, "actualCaptures": 4, "independentFirstFreshImports": 4, "allAccepted": True,
             "sourceSleepEntryCount": 1, "callCountAtCapture": 0, "callCountAtFinal": 1,
             "suspendedProducerCount": 1, "nativeVerified": False, "fullParity": False,
             "distinctionFrom254": "254 passes global arrays as parameters. Here Holder stores the ranked wrapper, and Make retains an unfinished returned outer array in its own frame while caller values/arrayAlias remain null."}
    (ROOT / "verification.json").write_bytes((json.dumps(proof, indent=2) + "\n").encode("ascii"))
    files = [{"path": path.relative_to(ROOT).as_posix(), "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
              "bytes": path.stat().st_size} for path in sorted(ROOT.rglob("*")) if path.is_file()
             and "obj" not in path.relative_to(ROOT).parts and path.name != "manifest.json"]
    (ROOT / "manifest.json").write_bytes((json.dumps({"files": files}, indent=2) + "\n").encode("ascii"))
    for name in ("verification.json", "manifest.json"):
        print(name, hashlib.sha256((ROOT / name).read_bytes()).hexdigest())


if __name__ == "__main__":
    main()
