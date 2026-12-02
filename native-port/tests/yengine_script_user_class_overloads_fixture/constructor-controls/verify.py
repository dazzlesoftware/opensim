from pathlib import Path
import hashlib,json
ROOT=Path(__file__).resolve().parent
REPO=next(p for p in ROOT.parents if (p/"bin/OpenSim.Region.ScriptEngine.YEngine.dll").is_file())
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
proof=json.loads((ROOT/"verification.json").read_text())
assert proof["passed"] and not proof["nativeParityVerified"]
assert sha(ROOT/"Reference.cs")==proof["generatorSha256"]
assert sha(ROOT/"bin/Reference.dll")==proof["generatorAssemblySha256"]
assert sha(ROOT/"source-cases.json")==proof["sourceCasesSha256"]
assert sha(REPO/"bin/OpenSim.Region.ScriptEngine.YEngine.dll")==proof["originalBackendSha256"]
for platform in ["windows","linux"]:
 scope=proof["platforms"][platform]
 assert sha(ROOT/platform/"metadata.json")==scope["metadataSha256"]
 rows=json.loads((ROOT/platform/"metadata.json").read_text());assert len(rows)==2
 assert {r["name"] for r in rows}=={"constructor_key_string_duplicate","constructor_integer_duplicate"}
 for row,expected in zip(rows,scope["cases"]):
  assert row["name"]==expected["name"] and not row["accepted"] and row["compile_exception"] is None
  assert row["diagnostics"]==expected["diagnostics"]==["duplicate constructor definition"]
  assert sha(ROOT/platform/row["name"]/"source.lsl")==expected["sourceSha256"]
print("PASS4 original constructor declaration rejection observations; "+sha(ROOT/"verification.json"))
