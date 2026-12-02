"""Actual original class name hygiene proof, including compile rejection controls."""
from pathlib import Path
import hashlib,json,runpy
R=Path(__file__).resolve().parent
S=runpy.run_path(str(R/'wire_support.py'));Reader=S['Reader'];semantic=S['semantic'];defs=S['defs']
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
expected={'public_fields_ctor_methods':28,'doubleunderscore_parameters':13,'doubleunderscore_locals':22,'explicit_this_field_shadow':13,'return_this_alias':17,'native_named_user_function':23}
reject={'undeclared_native_allocate':'undefined constant/function/variable __native_class_Box_allocate()','undeclared_native_fields':'undefined constant/function/variable __native_class_Box_fields(Box)'}
report=dict(schemaVersion=1,passed=True,fullParityVerified=False,nativeParityVerified=False,scope='Six accepted and two explicitly rejected ordinary class name/synthetic-helper hygiene sources, unchanged original compiler/backend, both OS, production migration and freshprocessimports',generatorSha256=sha(R/'Reference.cs'),generatorAssemblySha256=sha(R/'bin/Release/net8.0/Reference.dll'),decoderSha256=sha(R/'decode.py'),wireSupportSha256=sha(R/'wire_support.py'),verifierSha256=sha(Path(__file__)),platforms={},freshProcessImports={})
baseline={}
for platform in ['windows','linux']:
 rows=json.loads((R/platform/'metadata.json').read_text());assert len(rows)==8
 captures=[];negative=[]
 for d in rows:
  n=d['name'];f=R/platform/n
  if n in reject:
   assert not d['accepted'] and d['diagnostics']==[reject[n]] and d['compile_exception'] is None
   assert not (f/'original.yobj').exists() and not (f/'snapshot.bin').exists()
   negative.append(dict(name=n,diagnostics=d['diagnostics'],sourceSha256=sha(f/'source.lsl'),aggregateMetadataSha256=sha(R/platform/'metadata.json')))
   continue
  assert n in expected and d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  for k in ['compile_exception','initial_exception','production_write_exception','binary_load_exception','queue_restore_exception','live_resume_exception','resume_exception']:assert d[k] is None
  for st in ['live_resume','final']:
   g=d[st]['globals'];assert g['result']['value']==expected[n] and g['after']['value']==1
   if n=='return_this_alias':assert g['a']['reference_id']==g['alias']['reference_id']
  parser=Reader((f/'snapshot.bin').read_bytes());snapshot=parser.read();refs=S['verify_wire']((f/'source.lsl').read_text(),d['initial'],snapshot)
  for st in ['initial','after_binary_load','after_load','live_resume','final']:
   x=d[st];assert x['heap_used']==x['arrays_heap_used']+x['locals_heap_used']
  for k,h in d['sha256'].items():
   if (f/k).is_file():assert sha(f/k)==h
  assert d['sha256']['generator_source']==report['generatorSha256'] and d['sha256']['generator_assembly']==report['generatorAssemblySha256']
  assert d['sha256']['original_yengine_assembly']==sha(R.parents[2]/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  if platform=='windows':baseline[n]=d
  else:
   for st in ['initial','after_binary_load','after_load','live_resume','final']:assert semantic(d[st])==semantic(baseline[n][st]),(n,st)
   for fn in ['source.lsl','original.yobj','snapshot.bin']:assert (f/fn).read_bytes()==(R/'windows'/n/fn).read_bytes()
  captures.append(dict(name=n,sourceSha256=sha(f/'source.lsl'),objectSha256=sha(f/'original.yobj'),snapshotSha256=sha(f/'snapshot.bin'),metadataSha256=sha(f/'metadata.json'),result=expected[n],independentReferences=refs))
 assert len(captures)==6 and len(negative)==2
 report['platforms'][platform]=dict(cases=captures,rejected=negative,processId=rows[0]['process_id'],metadataSha256=sha(R/platform/'metadata.json'),originalBackendSha256={k:v for k,v in rows[0]['sha256'].items() if k.startswith('original_')})
for platform,folder in [('Windows','windows-imported'),('Linux','linux-imported-windows')]:
 rows=json.loads((R/folder/'metadata.json').read_text());assert len(rows)==8
 for d in rows:
  if d['name'] in reject:assert not d['accepted'] and d['diagnostics']==[reject[d['name']]];continue
  assert d['accepted'] and d['imported_capture'] and not d['suspended'] and not d['migrated'] and d['initial_exception'] is None
  assert semantic(d['initial'])==semantic(baseline[d['name']]['final'])
  assert d['process_id']!=baseline[d['name']]['process_id']
 report['freshProcessImports'][platform]=dict(cases=6,rejectedCompileControls=2,processId=rows[0]['process_id'],metadataSha256=sha(R/folder/'metadata.json'))
report['measuredBehavior']={'ordinaryNames':'Public methods fields()/ctor(), parameter and local identifiers __this/__object, explicit this.field with parameter shadowing, and return this all accepted.', 'helperPrefix':'User-declared __native_class_Box_allocate() is accepted and returns23. Undeclared native-looking allocation/fields helpers rejected with exact undefinedconstant/function/variable diagnostics. Prefix must not become globally reserved or expose synthetic runtime entrypoints.'}
report['boundaries']=['Six accepted sources plus two compilefail controls perOS,12captures+12freshimports, no native implementation or fullparity claim.','No allidentifier/accessmodifier/overload/inheritance/static/delegate collision matrix; only measured names.']
out=R/'verification.json';text=json.dumps(report,indent=2)+'\n'
if out.exists():assert out.read_text()==text
else:out.write_text(text)
print('PASS12 actual captures +12 freshimports and8 compilefail observations; SHA256 '+sha(out))
