"""Independent actual-original accessor argument/receiver evaluation proof."""
from pathlib import Path
import hashlib,json,runpy
R=Path(__file__).resolve().parent
S=runpy.run_path(str(R/'wire_support.py'));Reader=S['Reader'];semantic=S['semantic'];defs=S['defs']
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
expected={
'rank1_index_argument_sleep':(0,1,2), 'rank1_index_computed_receiver':(0,2,21),
'rank2_index_null':(0,1,2), 'rank1_length_negative':(0,0,0),
'rank1_length_rank':(0,0,0), 'rank1_length_zero':(0,0,0),
'rank1_length_property':(0,0,0), 'rank2_length_outside':(0,0,0)}

def resolve(stage,node):return defs(stage)[node['reference_id']] if node['type'] in ['script_class_reference','array_reference'] else node
def cells(stage,name):
 x=stage['globals'][name]
 if x['type']=='null':return None
 x=resolve(stage,x);back=resolve(stage,x['objects'][0]);return [n['value'] for n in back['items']]
def err(e):return None if e is None else {k:e[k] for k in ['type','message']}
nullfault={'type':'System.NullReferenceException','message':'Object reference not set to an instance of an object.'}
report=dict(schemaVersion=1,passed=True,fullParityVerified=False,nativeParityVerified=False,scope='Eight unchanged-original generated-array null explicit method and Length property branches, one sleep each, both OS, full binary graph and fresh-process imports',generatorSha256=sha(R/'Reference.cs'),generatorAssemblySha256=sha(R/'bin/Release/net8.0/Reference.dll'),decoderSha256=sha(R/'decode.py'),wireSupportSha256=sha(R/'wire_support.py'),verifierSha256=sha(Path(__file__)),platforms={},freshProcessImports={})
baseline={}
for platform in ['windows','linux']:
 rows=json.loads((R/platform/'metadata.json').read_text());assert len(rows)==8 and {d['name'] for d in rows}==set(expected)
 captures=[]
 for d in rows:
  n=d['name'];f=R/platform/n;target=expected[n]
  assert d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  for k in ['compile_exception','initial_exception','production_write_exception','binary_load_exception','queue_restore_exception']:assert d[k] is None,(n,k,d[k])
  for k in ['live_resume_exception','resume_exception']:assert err(d[k])==nullfault
  for st in ['live_resume','final']:
   x=d[st];g=x['globals'];assert tuple(g[k]['value'] for k in ['result','calls','order'])==target[:3]
   assert g['after']['value']==0
   assert g['a']['type']=='null'
  parser=Reader((f/'snapshot.bin').read_bytes());snapshot=parser.read();refs=S['verify_wire']((f/'source.lsl').read_text(),d['initial'],snapshot)
  frames=d['initial']['frames'];assert len(frames)==(2 if 'index' in n else 1)
  assert frames[0]['function']=='default state_entry'
  initial=d['initial']['globals']
  initial_expected=(1,2) if 'index' in n else (0,0)
  assert (initial['calls']['value'],initial['order']['value'])==initial_expected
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
  captures.append(dict(name=n,sourceSha256=sha(f/'source.lsl'),objectSha256=sha(f/'original.yobj'),snapshotSha256=sha(f/'snapshot.bin'),metadataSha256=sha(f/'metadata.json'),finalObservation=list(target),frames=[dict(function=x['function'],callNo=x['call_no'],slots=x['slots'],slotTypes=x['slot_types']) for x in frames],independentReferences=refs))
 report['platforms'][platform]=dict(cases=captures,processId=rows[0]['process_id'],metadataSha256=sha(R/platform/'metadata.json'),originalBackendSha256={k:v for k,v in rows[0]['sha256'].items() if k.startswith('original_')})
for platform,folder in [('Windows','windows-imported'),('Linux','linux-imported-windows')]:
 rows=json.loads((R/folder/'metadata.json').read_text());assert len(rows)==8
 for d in rows:
  assert d['accepted'] and d['imported_capture'] and not d['suspended'] and not d['migrated']
  assert err(d['initial_exception'])==err(baseline[d['name']]['resume_exception'])
  assert semantic(d['initial'])==semantic(baseline[d['name']]['final'])
  assert d['process_id']!=baseline[d['name']]['process_id']
 report['freshProcessImports'][platform]=dict(cases=8,processId=rows[0]['process_id'],metadataSha256=sha(R/folder/'metadata.json'))
report['measuredBehavior']={'nullMethodInvocation':'All eight actual branches throw standard System.NullReferenceException, even rank1 Index with no dimension field access and out-of-range Length dimensions. The original invocation performs receiver null checking beyond the apparent generated body.', 'argumentOrder':'Index argument sleep executes before null fault; computed Receiver() executes after argument, order21. No argument replay after migration.', 'negativeInference':'Source-only inference that null Index or invalid Length could succeed was disproved by actual unchanged original compiler/runtime.'}
report['boundaries']=['Eight integer-array rank1/rank2 null branches, one actual sleep each; no universal class/null-dispatch claim.','Length no-argument property form measured as supported source syntax; no unrelated overload syntax claim.','No native/full parity claim; original compiler/backend unchanged and hashed.']
out=R/'verification.json';text=json.dumps(report,indent=2)+'\n'
if out.exists():assert out.read_text()==text
else:out.write_text(text)
print('PASS16 actual captures +16 fresh imports, full binary frames/field graph; SHA256 '+sha(out))
