"""Independent actual-original accessor argument/receiver evaluation proof."""
from pathlib import Path
import hashlib,json,runpy
R=Path(__file__).resolve().parent
S=runpy.run_path(str(R/'wire_support.py'));Reader=S['Reader'];semantic=S['semantic'];defs=S['defs']
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
expected={
'get_argument_rebind_sleep':(100,1,2,100,10),
'get_receiver_argument':(100,2,21,100,10),
'set_arguments_rebind_sleep':(7,2,23,7,10),
'null_get_argument_sleep':(0,1,2,None,10),
'sugar_read_receiver_argument':(10,2,12,100,10),
'sugar_set_receiver_rhs':(100,3,123,100,7),
'length_dimension_rebind_sleep':(5,1,2,None,None),
'index_arguments_rebind_sleep':(7,2,12,None,None)}
def resolve(stage,node):return defs(stage)[node['reference_id']] if node['type'] in ['script_class_reference','array_reference'] else node
def cells(stage,name):
 x=stage['globals'][name]
 if x['type']=='null':return None
 x=resolve(stage,x);back=resolve(stage,x['objects'][0]);return [n['value'] for n in back['items']]
def err(e):return None if e is None else {k:e[k] for k in ['type','message']}
nullfault={'type':'System.NullReferenceException','message':'Object reference not set to an instance of an object.'}
report=dict(schemaVersion=1,passed=True,fullParityVerified=False,nativeParityVerified=False,scope='Eight unchanged-original generated-array explicit accessor versus indexing sugar receiver/argument evaluation sources, one sleep each, both OS, full binary graph and fresh-process imports',generatorSha256=sha(R/'Reference.cs'),generatorAssemblySha256=sha(R/'bin/Release/net8.0/Reference.dll'),decoderSha256=sha(R/'decode.py'),wireSupportSha256=sha(R/'wire_support.py'),verifierSha256=sha(Path(__file__)),platforms={},freshProcessImports={})
baseline={}
for platform in ['windows','linux']:
 rows=json.loads((R/platform/'metadata.json').read_text());assert len(rows)==8 and {d['name'] for d in rows}==set(expected)
 captures=[]
 for d in rows:
  n=d['name'];f=R/platform/n;target=expected[n]
  assert d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  for k in ['compile_exception','initial_exception','production_write_exception','binary_load_exception','queue_restore_exception']:assert d[k] is None,(n,k,d[k])
  for k in ['live_resume_exception','resume_exception']:assert err(d[k])==(nullfault if n=='null_get_argument_sleep' else None)
  for st in ['live_resume','final']:
   x=d[st];g=x['globals'];assert tuple(g[k]['value'] for k in ['result','calls','order'])==target[:3]
   assert g['after']['value']==(0 if n=='null_get_argument_sleep' else 1)
   if n not in ['length_dimension_rebind_sleep','index_arguments_rebind_sleep']:
    assert cells(x,'a')==(None if target[3] is None else [target[3]]) and cells(x,'alias')==[target[4]]
   else:
    assert resolve(x,g['a'])['integers']==[4,5] and resolve(x,g['alias'])['integers']==[2,3]
  parser=Reader((f/'snapshot.bin').read_bytes());snapshot=parser.read();refs=S['verify_wire']((f/'source.lsl').read_text(),d['initial'],snapshot)
  frames=d['initial']['frames'];assert len(frames)==2
  assert frames[0]['function']=='default state_entry'
  parent_classes=sum(t=='OpenSim.Region.ScriptEngine.Yengine.XMRSDTypeClObj' for t in frames[0]['slot_types'])
  assert parent_classes==(1 if n.startswith('sugar_') else 0)
  if n=='get_receiver_argument':assert d['initial']['globals']['calls']['value']==1 and d['initial']['globals']['order']['value']==2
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
report['measuredBehavior']={'explicitAccessors':'Arguments left-to-right before receiver; Get/Set/Index/Length receive newly rebound a after argument sleep. Receiver() delayed until args finish (Get order21). Set index then right order23.','sugarRead':'Receiver()[Ix()] order12, parent captures old wrapper across Ix sleep; result10 despite newa100.','sugarSimpleStore':'Receiver()[Ix()]=Right() order123, parent captures old receiver/index before RHS sleep; oldalias7/newa100.','nullReceiver':'Ix executes and sleeps before null receiver Get throws standard NullReferenceException; after0.'}
report['boundaries']=['Eight integer generated-array scripts only; rank1/rank2, one sleep each. No other element family argument-matrix parity claim.','No compounds, updates, nested parenthesized receiver locations, ref/out/delegates or arbitrary argument re-evaluation matrix covered.','Actual source compiler/backend unchanged, observer all11 lanes only, no native implementation/full parity claim.']
out=R/'verification.json';text=json.dumps(report,indent=2)+'\n'
if out.exists():assert out.read_text()==text
else:out.write_text(text)
print('PASS16 actual captures +16 fresh imports, full binary frames/field graph; SHA256 '+sha(out))
