"""Freeze bounded actual original inheritance observations; no native parity claim."""
from pathlib import Path
import json,hashlib
from decode import Reader
from wire_support import verify_wire
from object_metadata import HeaderReader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def stable(s):return {k:s[k] for k in ["globals","heap_used","heap_left","arrays_heap_used","locals_heap_used","object_reference_pairs","frames"]}
def g(s,n):return s["globals"][n]["value"]
def definitions(x):
 out=[]
 def walk(y):
  if isinstance(y,dict):
   if y.get("type")=="script_class":out.append(y)
   for v in y.values():walk(v)
  elif isinstance(y,list):
   for v in y:walk(v)
 walk(x);return out
cases=json.loads((R/"source-cases.json").read_text());accepted=[c["name"] for c in cases if c["expectedAccepted"]];assert len(accepted)==6
sizes=["iasArrays","iasChars","iasFloats","iasIntegers","iasLists","iasObjects","iasRotations","iasStrings","iasVectors","iasSDTClObjs","iasSDTIntfObjs"]
rows=[];baseline={};failures=[]
for platform in ["windows-final","linux-final","windows-fresh","linux-fresh"]:
 aggregate=json.loads((R/platform/"metadata.json").read_text());assert len(aggregate)==7
 bad=next(x for x in aggregate if x["name"]=="base_virtual_call")
 assert not bad["accepted"] and bad["diagnostics"]==["using 'base' outside method"] and bad["compile_exception"] is None
 failures.append({"platform":platform,"name":"base_virtual_call","diagnostics":bad["diagnostics"],"aggregateMetadataSha256":sha(R/platform/"metadata.json"),"sourceSha256":sha(R/platform/"base_virtual_call/source.lsl")})
 for name in accepted:
  f=R/platform/name;d=json.loads((f/"metadata.json").read_text());assert d["accepted"] and not d["diagnostics"] and d["runtime"]==".NET 8.0.34" and d["architecture"]=="X64"
  assert d["sha256"]["generator_source"]==sha(R/"Reference.cs") and d["sha256"]["generator_assembly"]==sha(R/"bin/Reference.dll")
  assert d["sha256"]["original_yengine_assembly"]==sha(REPO/"bin/OpenSim.Region.ScriptEngine.YEngine.dll")
  if platform.endswith("fresh"):
   assert d["imported_capture"] and not d["suspended"] and not d["migrated"] and d["initial_exception"] is None
   assert stable(d["initial"])==baseline[name][0]["final"] and d["class_metadata"]==baseline[name][2]
   assert d["process_id"]!=baseline[name][1]
   rows.append({"platform":platform,"name":name,"metadataSha256":sha(f/"metadata.json"),"importedSnapshotSha256":sha(R/platform.replace("fresh","final")/name/"snapshot.bin")})
   continue
  assert d["suspended"] and d["migrated"] and not d["imported_capture"]
  for error in ["initial_exception","live_resume_exception","resume_exception","binary_load_exception","queue_restore_exception","production_write_exception"]:assert d[error] is None,(platform,name,error,d[error])
  assert d["initial"]["globals"]==d["after_load"]["globals"]
  for stage in ["initial","after_load","live_resume","final"]:
   x=d[stage];assert x["heap_used"]==x["arrays_heap_used"]+x["locals_heap_used"] and x["locals_heap_used"]==0
  for stage in ["live_resume","final"]:assert g(d[stage],"after")==1
  final=d["final"];initial=d["initial"]
  if name=="inherited_fields":
   assert initial["globals"]["a"]["integers"]==[3,4] and initial["globals"]["a"]["arrays_heap_use"]==26
   assert final["globals"]["a"]["integers"]==[5,7] and final["globals"]["a"]["arrays_heap_use"]==24 and g(final,"result")==12
  elif name=="virtual_override":assert g(initial,"before")==13 and g(final,"result")==26
  elif name=="new_method_hiding":assert g(initial,"before")==12 and g(final,"result")==12
  elif name=="base_instance_layout":
   observed={x["script_type"]:x for x in definitions(initial)}
   assert observed["Base"]["integers"]==[2,0] and observed["Base"]["arrays_heap_use"]==8
   assert observed["Derived"]["integers"]==[4,5] and observed["Derived"]["arrays_heap_use"]==8 and g(final,"result")==11
  elif name=="base_constructor_sleep":
   assert g(initial,"trace")==12 and initial["globals"]["a"]["type"]=="null"
   assert [x["function"] for x in initial["frames"]]==["default state_entry","Derived.$new(integer)","Derived.$ctor(integer)","Base.$ctor(integer)"]
   partial=definitions(initial);assert len(partial)==1 and partial[0]["script_type"]=="Derived" and partial[0]["integers"]==[7,0]
   assert g(final,"trace")==12345 and g(final,"result")==20 and final["globals"]["a"]["integers"]==[10,10]
  elif name=="virtual_method_sleep":
   assert initial["globals"]["a"]["integers"]==[11] and [x["function"] for x in initial["frames"]]==["default state_entry","Derived.Step()"]
   assert final["globals"]["a"]["integers"]==[13] and g(final,"result")==23
  header=HeaderReader((f/"original.yobj").read_bytes()).read();types=[t for t in header["types"] if t["kind"]==0];assert len(types)==2
  by_name={t["name"]:t for t in types};assert by_name["Derived"]["base_type"]=="Base" and not by_name["Base"]["base_type"]
  assert by_name["Base"]["instance_sizes"]==by_name["Derived"]["instance_sizes"]
  for observed in d["class_metadata"]:
   actual=by_name[observed["name"]]
   assert actual["index"]==observed["index"] and actual["virtual_methods"]==observed["virtual_methods"]
   assert actual["instance_sizes"]==[observed["instance_sizes"][x] for x in sizes]
   assert (actual["base_type"] or None)==observed["base_type"] and not actual["interfaces"]
   resolved=observed["bindings"] or []
   assert [(x["index"],x["method"]) for x in actual["bindings"]]==[(x["index"],x["method"]) for x in resolved]
  if name in ["virtual_override","virtual_method_sleep"]:
   method="Read()" if name=="virtual_override" else "Step()"
   assert by_name["Base"]["virtual_methods"]==by_name["Derived"]["virtual_methods"]==1
   assert by_name["Base"]["bindings"]==[{"index":0,"method":"Base."+method,"signature":"integer()"}]
   assert by_name["Derived"]["bindings"]==[{"index":0,"method":"Derived."+method,"signature":"integer()"}]
   for stage in ["initial","after_load","live_resume","final"]:
    a=d[stage]["globals"]["a"];assert a["virtual_slots"]==[{"index":0,"method":"Derived."+method,"target_is_self":True}]
  wire=Reader((f/"snapshot.bin").read_bytes()).read();assert len(wire["globals"])==11
  references=verify_wire((f/"source.lsl").read_text(),initial,wire)
  for filename,h in d["sha256"].items():
   if (f/filename).is_file():assert sha(f/filename)==h
  signature={s:stable(d[s]) for s in ["initial","after_load","live_resume","final"]}
  if platform=="windows-final":baseline[name]=(signature,d["process_id"],d["class_metadata"])
  else:
   assert signature==baseline[name][0] and d["class_metadata"]==baseline[name][2]
   for filename in ["source.lsl","original.yobj","snapshot.bin"]:assert (f/filename).read_bytes()==(R/"windows-final"/name/filename).read_bytes()
  rows.append({"platform":platform,"name":name,"metadataSha256":sha(f/"metadata.json"),"sourceSha256":sha(f/"source.lsl"),"objectSha256":sha(f/"original.yobj"),"snapshotSha256":sha(f/"snapshot.bin"),"wireReferencesVerified":references,"objectTypes":types})
proof={"schemaVersion":1,"passed":True,"fullParityVerified":False,"nativeParityVerified":False,"sourceCases":6,"sourceCaptures":12,"freshProcessImports":12,"compileFailureObservations":4,"platforms":["Windows","Linux"],"scope":"Unchanged original inheritance layout, subtype alias, virtual override/new method hiding, baseconstructor initialization order and realSleep, virtual dispatch Sleep and vtable reconstruction. Full11physical lanes, reference graph andframes independently decoded. YObjectCode prefix/type metadata independently checked against actualruntime descriptors.","generatorSha256":sha(R/"Reference.cs"),"generatorAssemblySha256":sha(R/"bin/Reference.dll"),"decoderSha256":sha(R/"decode.py"),"wireSupportSha256":sha(R/"wire_support.py"),"objectMetadataReaderSha256":sha(R/"object_metadata.py"),"verifierSha256":sha(Path(__file__)),"originalBackendSha256":sha(REPO/"bin/OpenSim.Region.ScriptEngine.YEngine.dll"),"originalSources":{name:sha(REPO/"OpenSim/Region/ScriptEngine/YEngine"/name) for name in ["MMRScriptReduce.cs","MMRScriptCodeGen.cs","XMRSDTypeClObj.cs","XMRObjectTokens.cs"]},"pending":["native implementation andallnativepaths","siblings/deeperinheritance sharedlayout","unoverridden inheritedvirtualslot control","abstract/interface/generic/wideraccess/overload matrices","downcasts/failurebranches/receiverrebind timing","base.Read syntax rejection mayreflect reducer bookkeeping; only currentbackendbehavior characterized"],"cases":rows,"compileFailures":failures}
p=R/"verification.json";encoded=json.dumps(proof,indent=2,ensure_ascii=True)+"\n"
if p.exists():assert p.read_text()==encoded
else:
 t=p.with_suffix(".tmp");t.write_text(encoded,encoding="utf-8");json.loads(t.read_text());t.replace(p)
print("PASS6accepted x2OS captures +12freshimports +4base.Read compilefailcontrols; "+sha(p))
