"""Actual original receiver re-evaluation vs captured temporary proof."""
from pathlib import Path
import hashlib,json,runpy
R=Path(__file__).resolve().parent
S=runpy.run_path(str(R/'wire_support.py'));Reader=S['Reader'];semantic=S['semantic'];defs=S['defs']
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
expected={'computed_receiver_plain_argument':5,'computed_receiver_explicit_argument':1,'computed_receiver_field_argument':10,'null_receiver_argument_effect':0,'constructor_plain_arg_after_sleep':502,'direct_method_plain_arg_after_sleep':502}

def obj(stage,name):
 x=stage['globals'][name]
 return defs(stage)[x['reference_id']] if x['type']=='script_class_reference' else x
def result(stage):return stage['globals']['result']['value']

report=dict(schemaVersion=1,passed=True,fullParityVerified=False,nativeParityVerified=False,
 scope='Six actual original ordinarymethod/constructor preparation-receiver-argumentpush cases, fullbinaryframes bothOS/freshimports.',
 generatorSha256=sha(R/'Reference.cs'),generatorAssemblySha256=sha(R/'bin/Release/net8.0/Reference.dll'),decoderSha256=sha(R/'decode.py'),wireSupportSha256=sha(R/'wire_support.py'),verifierSha256=sha(Path(__file__)),platforms={},freshProcessImports={})
baseline={}
for platform in ['windows','linux']:
 rows=json.loads((R/platform/'metadata.json').read_text());assert len(rows)==6 and {x['name'] for x in rows}==set(expected)
 captures=[]
 for d in rows:
  n=d['name'];f=R/platform/n
  assert d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  for k in ['compile_exception','initial_exception','production_write_exception','binary_load_exception','queue_restore_exception']:assert d[k] is None,(n,k,d[k])
  for k in ['live_resume_exception','resume_exception']:
   e=d[k]
   if n=='null_receiver_argument_effect':assert e['type']=='System.NullReferenceException' and e['message']=='Object reference not set to an instance of an object.'
   else:assert e is None
  for st in ['live_resume','final']:
   assert result(d[st])==expected[n],(n,st,result(d[st]))
   assert d[st]['globals']['after']['value']==(0 if n=='null_receiver_argument_effect' else 1) and (n=='null_receiver_argument_effect' or d[st]['frames']==[])
   assert d[st]['globals']['calls']['value']==1 and d[st]['globals']['x']['value']==(0 if n=='computed_receiver_field_argument' else 5)
  for st in ['initial','after_binary_load','after_load','live_resume','final']:
   assert d[st]['heap_used']==d[st]['arrays_heap_used']+d[st]['locals_heap_used']
  parser=Reader((f/'snapshot.bin').read_bytes());snapshot=parser.read()
  references=S['verify_wire']((f/'source.lsl').read_text(),d['initial'],snapshot)
  frames=d['initial']['frames'];sleep_args=n in ['constructor_plain_arg_after_sleep','direct_method_plain_arg_after_sleep']
  assert len(frames)==(2 if sleep_args else 1) and frames[0]['function']=='default state_entry'
  if sleep_args:assert frames[-1]['function']=='Arg2()' and d['initial']['globals']['x']['value']==5
  else:assert d['initial']['globals']['calls']['value']==0
  for k,h in d['sha256'].items():
   if (f/k).is_file():assert sha(f/k)==h
  assert d['sha256']['generator_source']==report['generatorSha256'] and d['sha256']['generator_assembly']==report['generatorAssemblySha256']
  assert d['sha256']['original_yengine_assembly']==sha(R.parents[2]/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  if platform=='windows':baseline[n]=d
  else:
   for st in ['initial','after_binary_load','after_load','live_resume','final']:assert semantic(d[st])==semantic(baseline[n][st]),(n,st)
   for fn in ['source.lsl','original.yobj','snapshot.bin']:assert (f/fn).read_bytes()==(R/'windows'/n/fn).read_bytes()
  captures.append(dict(name=n,sourceSha256=sha(f/'source.lsl'),objectSha256=sha(f/'original.yobj'),snapshotSha256=sha(f/'snapshot.bin'),metadataSha256=sha(f/'metadata.json'),result=expected[n],frames=[dict(function=x['function'],callNo=x['call_no'],slots=x['slots'],slotTypes=x['slot_types']) for x in frames],independentReferences=references))
 report['platforms'][platform]=dict(cases=captures,processId=rows[0]['process_id'],metadataSha256=sha(R/platform/'metadata.json'),originalBackendSha256={k:v for k,v in rows[0]['sha256'].items() if k.startswith('original_')})
for platform,folder in [('Windows','windows-imported'),('Linux','linux-imported-windows')]:
 rows=json.loads((R/folder/'metadata.json').read_text());assert len(rows)==6
 for d in rows:
  assert d['accepted'] and d['imported_capture'] and not d['suspended'] and not d['migrated'] and ((d['initial_exception'] is None) if d['name']!='null_receiver_argument_effect' else d['initial_exception']['type']=='System.NullReferenceException')
  assert semantic(d['initial'])==semantic(baseline[d['name']]['final'])
  assert d['process_id']!=baseline[d['name']]['process_id']
 report['freshProcessImports'][platform]=dict(cases=7,processId=rows[0]['process_id'],metadataSha256=sha(R/folder/'metadata.json'))
report['measuredBehavior']={'pushStages':'Argument computation precedes computedreceiver, then plain variable/field loads occurAFTERreceiver. Receiver setsx5: Add(x)=>5 whileAdd((integer)x)=>1. Receiver setsa.number5: Add(a.number)=>10.', 'nullReceiver':'Receiver sideeffectsx5/calls1 happen beforestandardNullReferenceException; after0.', 'constructorAndDirect':'newBox(x,Arg2 rebindsx5/Sleep) anddirecta.Add(x,Arg2) loadxafterlaterarg =>502.'}
report['boundaries']=['Six bounded ordinaryclass cases bothOS,12captures+12freshimports; no native/fullparity claim.','No inheritance/delegate/static dispatch/allcoercion/allreceiver expressionmatrix claimed.']
out=R/'verification.json';text=json.dumps(report,indent=2)+'\n'
if out.exists():assert out.read_text()==text
else:out.write_text(text)
print('PASS12 original captures +12 fresh imports, full binary frame/field graph; SHA256 '+sha(out))
