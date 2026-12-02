import hashlib,json
from pathlib import Path
from decode import Reader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def stable(s):return {k:s[k] for k in ["globals","heap_used","arrays_heap_used","locals_heap_used","object_reference_pairs"]}
def pairs(s):return {(p["left"],p["right"]):p["same_reference"] for p in s["object_reference_pairs"]}
rows=[];baseline={}
for platform in ["windows","linux","windows-fresh","linux-fresh"]:
 for name in ["raw_key_value_identity","existing_key_retained"]:
  f=R/platform/name;d=json.loads((f/"metadata.json").read_text())
  assert d["accepted"] and not d["diagnostics"] and d["runtime"]==".NET 8.0.34" and d["architecture"]=="X64"
  if platform.endswith("-fresh"):
   assert d["imported_capture"] and not d["suspended"] and not d["migrated"]
   assert stable(d["initial"])==baseline[name][0]["final"]
   assert d["initial_exception"] is None
   assert d["process_id"]!=baseline[name][1]
   rows.append({"platform":platform,"name":name,"metadataSha256":sha(f/"metadata.json"),"importedSnapshotSha256":sha(R/platform.removesuffix("-fresh")/name/"snapshot.bin")})
   continue
  assert d["suspended"] and d["migrated"] and not d["imported_capture"]
  for error in ["initial_exception","live_resume_exception","resume_exception","binary_load_exception","queue_restore_exception"]:assert d[error] is None
  for stage in ["initial","live_resume"]:
   p=pairs(d[stage]);assert p[("k","first")]
   assert p[("k","value")]==(name=="raw_key_value_identity")
   if name=="existing_key_retained":assert p[("other","value")] and not p[("k","other")]
   if stage=="live_resume":assert p[("k","missing")] and p[("first","missing")]
  for stage in ["after_load","final"]:
   p=pairs(d[stage]);assert not p[("k","first")] and not p[("k","value")] and not p[("first","value")]
   if stage=="final":assert not p[("k","missing")] and not p[("first","missing")] and not p[("value","missing")]
  for stage in ["initial","after_load","live_resume","final"]:
   x=d[stage];g=x["globals"];assert g["before"]["value"]==1 and g["after"]["value"]==(1 if stage in ["live_resume","final"] else 0)
   assert g["a"]["own_heap"]==72 and x["heap_used"]==x["arrays_heap_used"]+x["locals_heap_used"]
  decoded=Reader((f/"snapshot.bin").read_bytes()).read();assert len(decoded["globals"])==11 and decoded["frames"]
  a=decoded["globals"][0]["items"][0];assert a["kind"]=="associative" and len(a["entries"])==1
  assert d["sha256"]["generator_source"]==sha(R/"Reference.cs") and d["sha256"]["generator_assembly"]==sha(R/"bin/Reference.dll")
  assert d["sha256"]["original_yengine_assembly"]==sha(REPO/"bin/OpenSim.Region.ScriptEngine.YEngine.dll")
  for file,h in d["sha256"].items():
   if (f/file).is_file():assert sha(f/file)==h
  signature={s:stable(d[s]) for s in ["initial","after_load","live_resume","final"]}
  if platform=="windows":baseline[name]=(signature,d["process_id"])
  else:
   assert signature==baseline[name][0]
   for file in ["source.lsl","original.yobj","snapshot.bin"]:assert (f/file).read_bytes()==(R/"windows"/name/file).read_bytes()
  rows.append({"platform":platform,"name":name,"metadataSha256":sha(f/"metadata.json"),"sourceSha256":sha(f/"source.lsl"),"objectSha256":sha(f/"original.yobj"),"snapshotSha256":sha(f/"snapshot.bin")})
proof={"schemaVersion":1,"passed":True,"fullParityVerified":False,"nativeParityVerified":False,"sourceCases":2,"platforms":["Windows","Linux"],"sourceRuns":4,"freshProcessImports":4,"scope":"Unchanged original associative raw Int32 Object key/value identity. Live existing-key replacement retains old key and exact new value. Binary migration splits primitive boxes, including captures retained before resume; fresh enumeration uses received dictionary key.","pending":["other key families","native parity","comparer overflow and quota boundaries"],"generatorSha256":sha(R/"Reference.cs"),"decoderSha256":sha(R/"decode.py"),"verifierSha256":sha(Path(__file__)),"originalArraySourceSha256":sha(REPO/"OpenSim/Region/ScriptEngine/YEngine/XMRArray.cs"),"cases":rows}
out=R/"verification.json";encoded=json.dumps(proof,indent=2,ensure_ascii=True)+"\n"
if out.exists():assert out.read_text()==encoded
else:
 temp=out.with_suffix(".tmp");temp.write_text(encoded,encoding="utf-8");json.loads(temp.read_text());temp.replace(out)
print("PASS2 original sourcecases x2OS +4freshimports; "+sha(out))
