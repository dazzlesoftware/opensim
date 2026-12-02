"""Independent actual-original accessor argument/receiver evaluation proof."""
from pathlib import Path
import hashlib,json,runpy
R=Path(__file__).resolve().parent
S=runpy.run_path(str(R/'wire_support.py'));Reader=S['Reader'];semantic=S['semantic'];defs=S['defs']
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
expected={
'null_sugar_read':(0,1,2), 'null_sugar_assignment':(0,2,23),
'null_field_assignment':(0,1,3), 'null_receiver_sugar_read':(0,2,12),
'rank_assignment_mutates_dimension':(7,1,3), 'rank_assignment_mutates_dimension_sleep':(7,1,3),
'rank_explicit_set_mutates_dimension':(7,1,3), 'rank_compound_mutates_dimension':(7,1,3)}

def resolve(stage,node):return defs(stage)[node['reference_id']] if node['type'] in ['script_class_reference','array_reference'] else node
def cells(stage,name):
 x=stage['globals'][name]
 if x['type']=='null':return None
 x=resolve(stage,x);back=resolve(stage,x['objects'][0]);return [n['value'] for n in back['items']]
def err(e):return None if e is None else {k:e[k] for k in ['type','message']}
nullfault={'type':'System.NullReferenceException','message':'Object reference not set to an instance of an object.'}
report=dict(schemaVersion=1,passed=True,fullParityVerified=False,nativeParityVerified=False,scope='Eight unchanged-original generated-array null target/dimension flattening assignment sources, one sleep each, both OS, full binary graph and fresh-process imports',generatorSha256=sha(R/'Reference.cs'),generatorAssemblySha256=sha(R/'bin/Release/net8.0/Reference.dll'),decoderSha256=sha(R/'decode.py'),wireSupportSha256=sha(R/'wire_support.py'),verifierSha256=sha(Path(__file__)),platforms={},freshProcessImports={})
baseline={}
for platform in ['windows','linux']:
 rows=json.loads((R/platform/'metadata.json').read_text());assert len(rows)==8 and {d['name'] for d in rows}==set(expected)
 captures=[]
 for d in rows:
  n=d['name'];f=R/platform/n;target=expected[n]
  assert d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  for k in ['compile_exception','initial_exception','production_write_exception','binary_load_exception','queue_restore_exception']:assert d[k] is None,(n,k,d[k])
  for k in ['live_resume_exception','resume_exception']:assert err(d[k])==(nullfault if n.startswith('null_') else None)
  for st in ['live_resume','final']:
   x=d[st];g=x['globals'];assert tuple(g[k]['value'] for k in ['result','calls','order'])==target[:3]
   assert g['after']['value']==(0 if n.startswith('null_') else 1)
   if n.startswith('rank_'):
    assert resolve(x,g['a'])['integers']==[2,4]
    assert cells(x,'a')==[0,0,0,0,10,7] and cells(x,'alias')==[0,0,0,0,10,7]
   elif n=='null_receiver_sugar_read':assert cells(x,'a')==[10] and cells(x,'alias')==[10]
   else:assert cells(x,'a') is None and cells(x,'alias')==[10]
  parser=Reader((f/'snapshot.bin').read_bytes());snapshot=parser.read();refs=S['verify_wire']((f/'source.lsl').read_text(),d['initial'],snapshot)
  frames=d['initial']['frames'];assert len(frames)==(1 if n=='rank_assignment_mutates_dimension' else 2)
  assert frames[0]['function']=='default state_entry'
  initial=d['initial']['globals']
  expected_initial=(0,0) if n=='rank_assignment_mutates_dimension' else ((1,2) if n in ['null_sugar_read','null_sugar_assignment'] else (2,12) if n=='null_receiver_sugar_read' else (1,3))
  assert (initial['calls']['value'],initial['order']['value'])==expected_initial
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
report['measuredBehavior']={'nullRead':'Sugar index arguments execute/suspend before receiver dereference; exact standard NullReferenceException follows.', 'nullStore':'Null sugar store executes Ix then RHS before null fault, including RHS counters after Ix sleep. Null publicobj field store likewise evaluates RHS sleep before null fault.', 'flattening':'Rank2 sugar simple store computes rowmajor index after RHS mutation of len1 (both no-yield and yielding RHS); writesindex5 not4. ExplicitSet and compound RHSmutatesdimension controls same measured raw cells.', 'suspension':'All actual capture frames verified against full binary wire; fresh Windows/Linux processes resume Windows snapshots.'}
report['boundaries']=['Eight integer-array controls, rank1/rank2 and one sleep each; no universal target timing across all operators claimed.','Compound control observes mutation-before-target semantics but does not cover nested compounds or different target side effects.','No native/full parity claim; observer only, original compiler/backend unchanged and hashed.']
out=R/'verification.json';text=json.dumps(report,indent=2)+'\n'
if out.exists():assert out.read_text()==text
else:out.write_text(text)
print('PASS16 actual captures +16 fresh imports, full binary frames/field graph; SHA256 '+sha(out))
