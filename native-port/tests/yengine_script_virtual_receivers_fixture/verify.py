"""Independent bounded original virtual argument/receiver evidence. No native claim."""
from pathlib import Path
import hashlib,json
from decode import Reader
from wire_support import verify_wire
from object_metadata import HeaderReader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def stable(s):return {k:s[k] for k in ["globals","heap_used","heap_left","arrays_heap_used","locals_heap_used","object_reference_pairs","frames"]}
def scalar(s,n):return s["globals"][n]["value"]
cases=json.loads((R/"source-cases.json").read_text());assert len(cases)==4
rows=[];baseline={}
for platform in ["windows-final2","linux-final3","windows-fresh2","linux-fresh3"]:
 aggregate=json.loads((R/platform/"metadata.json").read_text());assert len(aggregate)==4
 for case in cases:
  name=case["name"];f=R/platform/name;d=json.loads((f/"metadata.json").read_text())
  assert d["accepted"] and not d["diagnostics"] and d["runtime"]==".NET 8.0.34" and d["architecture"]=="X64"
  assert (f/"source.lsl").read_text()==case["source"]
  assert d["sha256"]["generator_source"]==sha(R/"Reference.cs") and d["sha256"]["generator_assembly"]==sha(R/"bin/Reference.dll")
  assert d["sha256"]["original_yengine_assembly"]==sha(REPO/"bin/OpenSim.Region.ScriptEngine.YEngine.dll")
  if "fresh" in platform:
   reference=baseline[(platform.split('-')[0],name)]
   assert d["imported_capture"] and not d["suspended"] and not d["migrated"] and d["initial_exception"] is None
   assert stable(d["initial"])==stable(reference["final"]) and d["class_metadata"]==reference["class_metadata"]
   if platform.startswith("windows"):assert d["process_id"]!=reference["process_id"]
   else:assert (R/"linux-capture-container.id").read_text()!=(R/"linux-fresh-container.id").read_text()
   rows.append({"platform":platform,"name":name,"metadataSha256":sha(f/"metadata.json"),"freshProcess":True})
   continue
  assert d["suspended"] and d["migrated"] and not d["imported_capture"]
  for key in ["initial_exception","live_resume_exception","resume_exception","binary_load_exception","queue_restore_exception","production_write_exception"]:assert d[key] is None,(platform,name,key)
  initial=d["initial"];final=d["final"];zero=name=="computed_zero_arg"
  assert scalar(initial,"after")==0 and scalar(initial,"result")==0
  assert initial["globals"]["a"]["integers"]==([11] if zero else [13])
  assert final["globals"]["a"]["integers"]==([13] if zero else [15])
  assert scalar(final,"result")==(23 if zero else 25) and scalar(final,"after")==1
  for stage in ["initial","after_load","live_resume","final"]:
   state=d[stage];assert state["heap_used"]==state["arrays_heap_used"]+state["locals_heap_used"] and state["locals_heap_used"]==0
   assert scalar(state,"receivers")==(1 if name.startswith("computed") else 0)
   if not zero:assert scalar(state,"trace")== (38 if name=="computed_explicit_arg" else 3)
  assert stable(d["final"])==stable(d["live_resume"])
  method="Step()" if zero else "Step(integer)"
  assert [x["function"] for x in initial["frames"]]==["default state_entry","Derived."+method]
  wire=Reader((f/"snapshot.bin").read_bytes()).read();refs=verify_wire(case["source"],initial,wire)
  assert len(wire["globals"])==11 and [x[0] for x in wire["frames"]]==["default state_entry","Derived."+method]
  header=HeaderReader((f/"original.yobj").read_bytes()).read();types={x["name"]:x for x in header["types"] if x["kind"]==0}
  assert set(types)=={"Base","Derived"} and types["Derived"]["base_type"]=="Base"
  for cls in ["Base","Derived"]:
   assert types[cls]["virtual_methods"]==1 and types[cls]["bindings"]==[{"index":0,"method":cls+"."+method,"signature":"integer()" if zero else "integer(integer)"}]
  for stage in ["initial","after_load","live_resume","final"]:assert d[stage]["globals"]["a"]["virtual_slots"]==[{"index":0,"method":"Derived."+method,"target_is_self":True}]
  if platform=="linux-final3":
   other=baseline[("windows",name)]
   for stage in ["initial","after_load","live_resume","final"]:assert stable(d[stage])==stable(other[stage])
   for filename in ["source.lsl","original.yobj","snapshot.bin"]:assert (f/filename).read_bytes()==(R/"windows-final2"/name/filename).read_bytes()
  baseline[(platform.split('-')[0],name)]=d
  rows.append({"platform":platform,"name":name,"sourceSha256":sha(f/"source.lsl"),"metadataSha256":sha(f/"metadata.json"),"objectSha256":sha(f/"original.yobj"),"snapshotSha256":sha(f/"snapshot.bin"),"wireReferencesVerified":refs,"freshProcess":False})
proof={"schemaVersion":1,"passed":True,"nativeParityVerified":False,"fullParityVerified":False,"sourceCases":4,"sourceCaptures":8,"freshProcessImports":8,"scope":"Suspended original virtual dispatch with explicit integer argument, local Base receiver and computed Base receiver. Real Sleep, private production migration, same-live resume and separate fresh import. Full eleven physical lanes and reference graphs independently decoded. Computed explicit argument trace38 proves argument evaluated before receiver, neither repeated by resume.","generatorSha256":sha(R/"Reference.cs"),"generatorAssemblySha256":sha(R/"bin/Reference.dll"),"verifierSha256":sha(Path(__file__)),"decoderSha256":sha(R/"decode.py"),"wireSupportSha256":sha(R/"wire_support.py"),"objectMetadataReaderSha256":sha(R/"object_metadata.py"),"originalBackendSha256":sha(REPO/"bin/OpenSim.Region.ScriptEngine.YEngine.dll"),"originalSources":{n:sha(REPO/"OpenSim/Region/ScriptEngine/YEngine"/n) for n in ["MMRScriptReduce.cs","MMRScriptCodeGen.cs","XMRSDTypeClObj.cs","XMRObjectTokens.cs"]},"cases":rows,"pending":["native adapter extension/source and checkpoints not yet verified","multiple or class/reference arguments","receiver mutation during callee","nested virtual receiver/argument Sleep","delegate18 first-class values separate"],"attemptsPreserved":["attempt1 generator/binary/source-cases plus windows-final/linux-final/windows-fresh/linux-fresh before shared evaluation trace added"]}
p=R/"verification.json";assert not p.exists();p.write_text(json.dumps(proof,indent=2)+"\n");print("PASS4cases x2OS capture +8freshimports; "+sha(p))
