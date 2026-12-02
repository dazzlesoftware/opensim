"""Actual original receiver re-evaluation vs captured temporary proof."""
from pathlib import Path
import hashlib,json,runpy
R=Path(__file__).resolve().parent
S=runpy.run_path(str(R/'wire_support.py'));Reader=S['Reader'];semantic=S['semantic'];defs=S['defs']
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
expected={
'method_rebind_global':(102,102,11,0,0),
'sideeffect_receiver':(13,100,13,1,1),
'argument_rebind':(103,103,10,1,2),
'receiver_and_argument':(103,103,10,2,21),
'nested_method_receiver':(208,106,11,0,0),
'argument_sleep_rebind':(103,103,10,1,0),
'constructor_rebind':(22,22,10,0,0)}
def obj(stage,name):
 x=stage['globals'][name]
 return defs(stage)[x['reference_id']] if x['type']=='script_class_reference' else x
def result(stage):
 g=stage['globals'];return (g['result']['value'],obj(stage,'a')['integers'][0],obj(stage,'alias')['integers'][0],g['calls']['value'],g['order']['value'])
report=dict(schemaVersion=1,passed=True,fullParityVerified=False,nativeParityVerified=False,
 scope='Seven unchanged-original source receiver/argument/global rebinding cases, actual production sleep frames, independent full binary wire verification, both OS and fresh process migration.',
 generatorSha256=sha(R/'Reference.cs'),generatorAssemblySha256=sha(R/'bin/Release/net8.0/Reference.dll'),decoderSha256=sha(R/'decode.py'),wireSupportSha256=sha(R/'wire_support.py'),verifierSha256=sha(Path(__file__)),platforms={},freshProcessImports={})
baseline={}
for platform in ['windows','linux']:
 rows=json.loads((R/platform/'metadata.json').read_text());assert len(rows)==7 and {x['name'] for x in rows}==set(expected)
 captures=[]
 for d in rows:
  n=d['name'];f=R/platform/n
  assert d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  for k in ['compile_exception','initial_exception','production_write_exception','binary_load_exception','queue_restore_exception','live_resume_exception','resume_exception']:assert d[k] is None,(n,k,d[k])
  for st in ['live_resume','final']:
   assert result(d[st])==expected[n],(n,st,result(d[st]))
   assert d[st]['globals']['after']['value']==1 and d[st]['frames']==[]
  for st in ['initial','after_binary_load','after_load','live_resume','final']:
   assert d[st]['heap_used']==d[st]['arrays_heap_used']+d[st]['locals_heap_used']
  parser=Reader((f/'snapshot.bin').read_bytes());snapshot=parser.read()
  references=S['verify_wire']((f/'source.lsl').read_text(),d['initial'],snapshot)
  frames=d['initial']['frames'];assert frames[0]['function']=='default state_entry'
  # Runtime marker in captured callee slots is not the script class receiver.
  if n not in ['argument_sleep_rebind']:
   assert any(t=='EventHelpersInstance' for t in frames[-1]['slot_types'])
   assert not any(t=='OpenSim.Region.ScriptEngine.Yengine.XMRSDTypeClObj' for t in frames[-1]['slot_types'])
  parent_class_count=sum(t=='OpenSim.Region.ScriptEngine.Yengine.XMRSDTypeClObj' for t in frames[0]['slot_types'])
  assert parent_class_count==(1 if n in ['sideeffect_receiver','receiver_and_argument'] else 0)
  if n=='nested_method_receiver':assert [x['function'] for x in frames]==['default state_entry','Box.Outer()','Box.Inner()']
  for k,h in d['sha256'].items():
   if (f/k).is_file():assert sha(f/k)==h
  assert d['sha256']['generator_source']==report['generatorSha256'] and d['sha256']['generator_assembly']==report['generatorAssemblySha256']
  assert d['sha256']['original_yengine_assembly']==sha(R.parents[2]/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  if platform=='windows':baseline[n]=d
  else:
   for st in ['initial','after_binary_load','after_load','live_resume','final']:assert semantic(d[st])==semantic(baseline[n][st]),(n,st)
   for fn in ['source.lsl','original.yobj','snapshot.bin']:assert (f/fn).read_bytes()==(R/'windows'/n/fn).read_bytes()
  captures.append(dict(name=n,sourceSha256=sha(f/'source.lsl'),objectSha256=sha(f/'original.yobj'),snapshotSha256=sha(f/'snapshot.bin'),metadataSha256=sha(f/'metadata.json'),result=list(expected[n]),frames=[dict(function=x['function'],callNo=x['call_no'],slots=x['slots'],slotTypes=x['slot_types']) for x in frames],independentReferences=references))
 report['platforms'][platform]=dict(cases=captures,processId=rows[0]['process_id'],metadataSha256=sha(R/platform/'metadata.json'),originalBackendSha256={k:v for k,v in rows[0]['sha256'].items() if k.startswith('original_')})
for platform,folder in [('Windows','windows-imported'),('Linux','linux-imported-windows')]:
 rows=json.loads((R/folder/'metadata.json').read_text());assert len(rows)==7
 for d in rows:
  assert d['accepted'] and d['imported_capture'] and not d['suspended'] and not d['migrated'] and d['initial_exception'] is None
  assert semantic(d['initial'])==semantic(baseline[d['name']]['final'])
  assert d['process_id']!=baseline[d['name']]['process_id']
 report['freshProcessImports'][platform]=dict(cases=7,processId=rows[0]['process_id'],metadataSha256=sha(R/folder/'metadata.json'))
report['measuredBehavior']={
 'directGlobalReceiver':'Receiver is reloaded through caller expression after sleep. a.Change rebinding a100 resumes mutation on new a to102; oldalias11. Callee slots contain runtime Instance, not script receiver.',
 'sideEffectfulReceiver':'Receiver() called once, wrapper captured in parent; oldalias13 and newa100.',
 'arguments':'Arguments evaluated before receiver. Receiver().Add(Arg()) order21; argument rebind100 then receiver getsnewwrapper; result103.',
 'nested':'Direct a.Outer -> implicit Inner both resume through rebound a: newa106, oldalias11, returned208.',
 'argumentSleep':'Arg rebinds then sleeps; caller receiver evaluated after argument resumes; result103.',
 'constructorInMethod':'Method createsBox20 then rebindsa; aftersleep mutates newa22, oldalias10.'}
report['boundaries']=['Only seven measured ordinary class sources and one sleep per case; no universal receiver retention claim.','New Box construction inside method measured; constructor itself sleeping/rebinding across multiple classes not measured here.','No inheritance, interfaces, delegates, static members, exceptions, quotas, GC or full receiver expression matrix.','No native runtime changes or native/full parity claim.']
out=R/'verification.json';text=json.dumps(report,indent=2)+'\n'
if out.exists():assert out.read_text()==text
else:out.write_text(text)
print('PASS14 original captures +14 fresh imports, full binary frame/field graph; SHA256 '+sha(out))
