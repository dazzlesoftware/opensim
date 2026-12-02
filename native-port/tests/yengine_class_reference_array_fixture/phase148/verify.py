from pathlib import Path
import hashlib
import json

ROOT = Path(__file__).resolve().parent
CASES = ["primitive_control", "ordinary_class", "source_interface", "named_delegate"]
HEAPS = ["heap_used", "arrays_heap_used", "locals_heap_used"]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def require(condition, message):
    if not condition:
        raise AssertionError(message)


def same_pair(state, left, right):
    pairs = state["object_reference_pairs"]
    return any({pair["left"], pair["right"]} == {left, right}
               and pair["same_reference"] and pair["object_equals"] for pair in pairs)


observations = []
for platform in ["windows", "linux"]:
    primary = json.loads((ROOT / platform / "metadata.json").read_text())
    fresh = json.loads((ROOT / (platform + "-fresh") / "metadata.json").read_text())
    require([row["name"] for row in primary] == CASES, "Unexpected primary inventory")
    require([row["name"] for row in fresh] == CASES, "Unexpected fresh inventory")
    for row, imported in zip(primary, fresh):
        name = row["name"]
        require(row["accepted"] and row["suspended"] and row["migrated"], name + " did not capture")
        require(not row["imported_capture"] and imported["imported_capture"], "Fresh import flag")
        require(row["process_id"] > 0 and imported["process_id"] > 0, "Invalid process ID")
        if platform == "windows":
            require(row["process_id"] != imported["process_id"], "Fresh process was reused")
        for record in [row, imported]:
            for field in ["compile_exception", "initial_exception", "binary_load_exception",
                          "production_write_exception", "queue_restore_exception"]:
                require(record[field] is None, name + " has " + field)
            require(record["sha256"]["generator_source"] == sha(ROOT / "Reference.cs"), "Generator drift")
            require(record["sha256"]["generator_assembly"] == sha(ROOT / "bin/Release/net8.0/Reference.dll"), "Assembly drift")
        require(row["resume_exception"] is None and row["live_resume_exception"] is None,
                name + " primary resume fault")
        require(row["source_hash"] == imported["source_hash"], "Source identity differs")
        require(row["final"]["globals"] == imported["initial"]["globals"], "FIRST fresh globals differ")
        require([row["final"][key] for key in HEAPS] == [imported["initial"][key] for key in HEAPS],
                "FIRST fresh heap ledgers differ")
        for stage in ["initial", "live_resume", "after_load", "final"]:
            state = row[stage]
            require(same_pair(state, "values", "arrayAlias"), "Lost array alias")
            if name != "primitive_control":
                require(state["globals"]["missing"]["type"] == "null", "Default element is not null")
                pair = ("view", "alias") if name == "source_interface" else ("held", "alias")
                require(same_pair(state, *pair), "Lost element alias")
        for state in [row["live_resume"], row["final"], imported["initial"]]:
            for variable, expected in [("result", 5), ("calls", 1), ("after", 1)]:
                require(state["globals"][variable]["value"] == expected, "Wrong terminal counter")
        for key, expected in row["sha256"].items():
            artifact = ROOT / platform / name / key
            if artifact.is_file():
                require(sha(artifact) == expected, "Artifact drift: " + str(artifact))
        observations.append({
            "platform": platform,
            "name": name,
            "sourceSha256": sha(ROOT / platform / name / "source.lsl"),
            "objectSha256": sha(ROOT / platform / name / "original.yobj"),
            "snapshotSha256": sha(ROOT / platform / name / "snapshot.bin"),
            "captureHeaps": {key: row["initial"][key] for key in HEAPS},
            "terminalHeaps": {key: row["final"][key] for key in HEAPS},
            "captureFrames": [frame["function"] for frame in row["initial"]["frames"]],
            "firstFreshVerified": True
        })

report = {
    "scope": "Unchanged original Windows/Linux rank-one primitive, ordinary-class, interface and named-delegate arrays.",
    "passed": True,
    "nativeParityVerified": False,
    "fullParity": False,
    "acceptedCasesPerPlatform": 4,
    "captures": 8,
    "firstFreshImports": 8,
    "compileRejections": 0,
    "methodology": "Only the harness source-case list changed. Original compiler/runtime DLLs were unchanged. Independent fresh processes load saved captures; FIRST fresh initial state is compared with primary final state, never a later retry.",
    "linuxProcessBoundary": "Primary and fresh runs use distinct disposable Docker containers; PID 1 equality is not process reuse.",
    "limitations": ["No native implementation or parity claims", "No subtype/covariance, ranked/jagged, initializer or conversion contracts measured", "No fault precedence or malformed YOBJ admission claims"],
    "observations": observations
}
(ROOT / "verification.json").write_text(json.dumps(report, indent=2) + "\n", encoding="ascii")
files = sorted(path for path in ROOT.rglob("*") if path.is_file()
               and "obj" not in path.relative_to(ROOT).parts
               and path.name != "manifest.json")
manifest = {"files": [{"path": path.relative_to(ROOT).as_posix(), "sha256": sha(path),
                       "size": path.stat().st_size} for path in files]}
(ROOT / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="ascii")
print(json.dumps({"verificationSha256": sha(ROOT / "verification.json"),
                  "manifestSha256": sha(ROOT / "manifest.json"), "files": len(files)}, indent=2))
