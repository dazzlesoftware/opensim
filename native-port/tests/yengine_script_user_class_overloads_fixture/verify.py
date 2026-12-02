"""Freeze actual original public-method overload observations, not native parity."""
from pathlib import Path
import hashlib
import json
import runpy

ROOT = Path(__file__).resolve().parent
REPO = ROOT.parents[2]
SUPPORT = runpy.run_path(str(ROOT / "wire_support.py"))
READER = SUPPORT["Reader"]
OBJECT_READER = runpy.run_path(str(ROOT / "decode.py"))["ObjectReader"]
SEMANTIC = SUPPORT["semantic"]


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


EXPECTED = {
    "numeric_integer_sleep": {"trace": 21, "frame": "Box.Pick(integer)", "completed": "floating", "pending": "result", "final": {"floating": 22.5, "result": 13}},
    "numeric_float_sleep": {"trace": 12, "frame": "Box.Pick(float)", "completed": "result", "pending": "floating", "final": {"floating": 22.5, "result": 13}},
    "leaf_overload_sleep": {"trace": 65, "frame": "Box.Pick(Leaf)", "completed": "branch_result", "pending": "leaf_result", "final": {"leaf_result": 55, "branch_result": 66}},
    "branch_overload_sleep": {"trace": 56, "frame": "Box.Pick(Branch)", "completed": "leaf_result", "pending": "branch_result", "final": {"leaf_result": 55, "branch_result": 66}},
    "key_arity_sleep": {"trace": 43, "frame": "Box.Pick(key)", "completed": "string_result", "pending": "key_result", "final": {"key_result": 33, "string_result": 44}},
    "string_arity_sleep": {"trace": 34, "frame": "Box.Pick(string,integer)", "completed": "key_result", "pending": "string_result", "final": {"key_result": 33, "string_result": 44}},
}
REJECTED = {
    "key_string_duplicate": "duplicate method name Pick(string)",
    "ambiguous_numeric": "more than one matching member",
}


def expected_methods(name):
    if name.startswith("numeric_"):
        return {"Box.Pick(integer)": ("int", ["sdtclobj", "int"]), "Box.Pick(float)": ("double", ["sdtclobj", "double"])}
    if name.startswith(("leaf_", "branch_")):
        return {"Box.Pick(Leaf)": ("int", ["sdtclobj", "sdtclobj"]), "Box.Pick(Branch)": ("int", ["sdtclobj", "sdtclobj"])}
    return {"Box.Pick(key)": ("int", ["sdtclobj", "string"]), "Box.Pick(string,integer)": ("int", ["sdtclobj", "string", "int"])}


report = {
    "schemaVersion": 1,
    "passed": True,
    "fullParityVerified": False,
    "nativeParityVerified": False,
    "scope": "Six accepted original public-method overload scripts and two compiler rejection controls, unchanged original backend, Windows/Linux x64, real Sleep and production migration plus separate-process imports",
    "acceptedSourceCases": 6,
    "rejectedSourceCases": 2,
    "sourceCaptures": 12,
    "freshProcessImports": 12,
    "rejectedCompileObservations": 8,
    "generatorSha256": sha(ROOT / "Reference.cs"),
    "generatorAssemblySha256": sha(ROOT / "bin-final/Reference.dll"),
    "decoderSha256": sha(ROOT / "decode.py"),
    "wireSupportSha256": sha(ROOT / "wire_support.py"),
    "sourceCasesSha256": sha(ROOT / "source-cases.json"),
    "verifierSha256": sha(Path(__file__)),
    "platforms": {},
    "freshProcessImportsByPlatform": {},
}
baseline = {}
for platform in ("windows", "linux"):
    folder = ROOT / (platform + "-final")
    rows = json.loads((folder / "metadata.json").read_text())
    assert len(rows) == 8 and {row["name"] for row in rows} == set(EXPECTED) | set(REJECTED)
    captures, rejected = [], []
    for row in rows:
        name = row["name"]
        case = folder / name
        if name in REJECTED:
            assert not row["accepted"] and row["diagnostics"] == [REJECTED[name]] and row["compile_exception"] is None
            assert not (case / "original.yobj").exists() and not (case / "snapshot.bin").exists()
            rejected.append({"name": name, "diagnostics": row["diagnostics"], "sourceSha256": sha(case / "source.lsl")})
            continue
        expected = EXPECTED[name]
        assert row["accepted"] and row["suspended"] and row["migrated"] and not row["imported_capture"] and not row["diagnostics"]
        assert row["runtime"] == ".NET 8.0.34" and row["architecture"] == "X64"
        for error in ("compile_exception", "initial_exception", "production_write_exception", "binary_load_exception", "queue_restore_exception", "live_resume_exception", "resume_exception"):
            assert row[error] is None, (name, error)
        for stage in ("initial", "after_binary_load", "after_load", "live_resume", "final"):
            state = row[stage]
            globals_ = state["globals"]
            assert globals_["trace"]["value"] == expected["trace"] and globals_["calls"]["value"] == 2
            assert state["heap_used"] == state["arrays_heap_used"] + state["locals_heap_used"]
            if stage in ("initial", "after_binary_load", "after_load"):
                assert globals_["after"]["value"] == 0 and globals_[expected["pending"]]["value"] == 0
                assert globals_[expected["completed"]]["value"] == expected["final"][expected["completed"]]
                assert [frame["function"] for frame in state["frames"]] == ["default state_entry", expected["frame"]]
            else:
                assert globals_["after"]["value"] == 1 and not state["frames"]
                for key, value in expected["final"].items():
                    assert globals_[key]["value"] == value
        source = (case / "source.lsl").read_text()
        decoded = READER((case / "snapshot.bin").read_bytes()).read()
        references = SUPPORT["verify_wire"](source, row["initial"], decoded)
        code = OBJECT_READER((case / "original.yobj").read_bytes()).read()
        method_map = expected_methods(name)
        actual = {key: value for key, value in code.methods.items() if key.startswith("Box.Pick(")}
        assert set(actual) == set(method_map)
        for signature, (result, parameters) in method_map.items():
            assert actual[signature]["result"] == result and [arg[0] for arg in actual[signature]["args"]] == parameters
        for file, digest in row["sha256"].items():
            if (case / file).is_file():
                assert sha(case / file) == digest
        assert row["sha256"]["generator_source"] == report["generatorSha256"]
        assert row["sha256"]["generator_assembly"] == report["generatorAssemblySha256"]
        assert row["sha256"]["original_yengine_assembly"] == sha(REPO / "bin/OpenSim.Region.ScriptEngine.YEngine.dll")
        if platform == "windows":
            baseline[name] = row
        else:
            for stage in ("initial", "after_binary_load", "after_load", "live_resume", "final"):
                assert SEMANTIC(row[stage]) == SEMANTIC(baseline[name][stage]), (name, stage)
            for file in ("source.lsl", "original.yobj", "snapshot.bin"):
                assert (case / file).read_bytes() == (ROOT / "windows-final" / name / file).read_bytes()
        captures.append({"name": name, "sourceSha256": sha(case / "source.lsl"), "objectSha256": sha(case / "original.yobj"), "snapshotSha256": sha(case / "snapshot.bin"), "metadataSha256": sha(case / "metadata.json"), "capturedQualifiedSignature": expected["frame"], "methodAbi": {key: {"result": value[0], "arguments": value[1]} for key, value in method_map.items()}, "independentReferences": references, "expectedFinal": expected["final"], "trace": expected["trace"]})
    assert len(captures) == 6 and len(rejected) == 2
    report["platforms"][platform] = {"cases": captures, "rejected": rejected, "processId": rows[0]["process_id"], "metadataSha256": sha(folder / "metadata.json"), "originalBackendSha256": {key: value for key, value in rows[0]["sha256"].items() if key.startswith("original_")}}

for platform, folder_name in (("windows", "windows-imported-final"), ("linux", "linux-imported-windows-final")):
    folder = ROOT / folder_name
    rows = json.loads((folder / "metadata.json").read_text())
    assert len(rows) == 8
    for row in rows:
        name = row["name"]
        if name in REJECTED:
            assert not row["accepted"] and row["diagnostics"] == [REJECTED[name]]
            continue
        assert row["accepted"] and row["imported_capture"] and not row["suspended"] and not row["migrated"] and row["initial_exception"] is None
        assert SEMANTIC(row["initial"]) == SEMANTIC(baseline[name]["final"])
        assert row["process_id"] != baseline[name]["process_id"]
    report["freshProcessImportsByPlatform"][platform] = {"cases": 6, "rejectedCompileControls": 2, "processId": rows[0]["process_id"], "metadataSha256": sha(folder / "metadata.json")}

historical = []
for platform in ("windows", "linux"):
    rows = json.loads((ROOT / platform / "metadata.json").read_text())
    row = next(item for item in rows if item["name"] == "return_only_duplicate")
    assert not row["accepted"] and row["diagnostics"] == ["duplicate method name Pick(integer)"] and row["compile_exception"] is None
    historical.append({"platform": platform, "diagnostics": row["diagnostics"], "sourceSha256": sha(ROOT / platform / "return_only_duplicate/source.lsl"), "metadataSha256": sha(ROOT / platform / "metadata.json")})
report["historicalReturnOnlyDuplicate"] = {"observations": historical, "generatorSourceSha256": sha(ROOT / "Reference.attempt1.cs"), "generatorAssemblySha256": sha(ROOT / "bin/Reference.dll"), "scope": "Preserved initial run; return type alone cannot distinguish a duplicate integer-parameter method. No fresh import claimed for this compilefail control."}
report["measuredBehavior"] = {"numeric": "integer/float overloads select distinct return types and exact suspended method signatures", "sourceClassParameters": "Leaf/Branch overloads remain distinct despite both lowered arguments using sdtclobj", "keyString": "key/string same-arity declarations collide; different arity is accepted while qualified key signature remains key", "ambiguity": "integer+float versus float+integer with two integer arguments is rejected as more than one matching member"}
report["boundaries"] = ["No native implementation or native parity claim", "No inheritance, virtual/static/interface/delegate or broad implicit-conversion precedence matrix", "Only one captured Sleep per accepted case, with completed sibling overload called first"]
output = ROOT / "verification.json"
encoded = json.dumps(report, indent=2, ensure_ascii=True) + "\n"
if output.exists():
    assert output.read_text() == encoded
else:
    temporary = output.with_suffix(".tmp")
    temporary.write_text(encoded, encoding="utf-8")
    json.loads(temporary.read_text())
    temporary.replace(output)
print("PASS12 actual overload captures +12 fresh imports +8 main compilefail observations; SHA256 " + sha(output))
