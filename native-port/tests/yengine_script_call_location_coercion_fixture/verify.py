"""Actual original receiver re-evaluation vs captured temporary proof."""
from pathlib import Path
import hashlib,json,runpy
R=Path(__file__).resolve().parent
S=runpy.run_path(str(R/'wire_support.py'));Reader=S['Reader'];semantic=S['semantic'];defs=S['defs']
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
expected={'implicit_float_element':2002,'explicit_float_element':1002,'implicit_object_element':2002,'explicit_object_element':1002,'global_dimension_location':502,'computed_dimension_location':102,'typed_array_parameter':2002,'copy_object_upcast_globals':20}

def obj(stage,name):
 x=stage['globals'][name]
 return defs(stage)[x['reference_id']] if x['type']=='script_class_reference' else x
def result(stage):return stage['globals']['result']['value']

report=dict(schemaVersion=1,passed=True,fullParityVerified=False,nativeParityVerified=False,
 scope='Eight actual original delayed argument locations through implicitcoercion vs explicitcasts, generatedfields andarrayglobals, fullbinaryframes bothOS/freshimports.',
 generatorSha256=sha(R/'Reference.cs'),generatorAssemblySha256=sha(R/'bin/Release/net8.0/Reference.dll'),decoderSha256=sha(R/'decode.py'),wireSupportSha256=sha(R/'wire_support.py'),verifierSha256=sha(Path(__file__)),platforms={},freshProcessImports={})
baseline={}
for platform in ['windows','linux']:
 rows=json.loads((R/platform/'metadata.json').read_text());assert len(rows)==8 and {x['name'] for x in rows}==set(expected)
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
  frames=d['initial']['frames'];assert len(frames)==2 and frames[0]['function']=='default state_entry' and frames[1]['function']==('Count()' if n=='copy_object_upcast_globals' else 'Later()')
  g=d['initial']['globals'];computed=n=='computed_dimension_location'
  assert g['calls']['value']==(2 if computed else 1) and g['order']['value']==(12 if computed else 2)
  explicit=n.startswith('explicit_');assert frames[0]['slots']==(3 if explicit or computed else 2)
  if explicit:assert frames[0]['slot_values'][1]['value']==10
  if computed:assert frames[0]['slot_values'][1]['reference_id']==g['alias']['reference_id']
  if n=='copy_object_upcast_globals':
   for stage in ['live_resume','final']:
    x=d[stage];g=x['globals']
    for name,cell in [('a',20),('b',20),('olda',10),('oldb',0)]:
     node=resolve_array=defs(x)[g[name]['reference_id']]
     backing=node['objects'][0];backing=defs(x)[backing['reference_id']]
     assert backing['items'][0]['value']==cell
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
 rows=json.loads((R/folder/'metadata.json').read_text());assert len(rows)==8
 for d in rows:
  assert d['accepted'] and d['imported_capture'] and not d['suspended'] and not d['migrated'] and d['initial_exception'] is None
  assert semantic(d['initial'])==semantic(baseline[d['name']]['final'])
  assert d['process_id']!=baseline[d['name']]['process_id']
 report['freshProcessImports'][platform]=dict(cases=7,processId=rows[0]['process_id'],metadataSha256=sha(R/folder/'metadata.json'))
report['measuredBehavior']={'implicitVsExplicit':'Implicit int->float and Object boxing preserve delayed a[0] location; Later mutates20 thenSleep =>2002. Explicit(float)/(object) reads retainedold10 =>1002, realDouble/Int32 frame temps.', 'fields':'Global a.len0 readsafterLaterdimension5=>502; computedReceiver().len0 retainsonlyoldwrapper acrossglobalrebind=>102, once/order12.', 'arrayGlobals':'Typedarrayparameter a loadedafterLaterglobalrebind=>2002. xmrArrayCopy directarrayglobals throughimplicitObjectupcasts loadedafterCount rebindsboth; newb20,oldb0.'}
report['boundaries']=['Eight bounded generatedintegerarray/ordinaryfunction/SDKhelper cases bothOS,16captures+16freshimports, no native/fullparity claim.','No arbitrarycastchain/allSDKapi/allreferencefield/evaluationmatrix oraliasingmutationcoverage claimed.']
out=R/'verification.json';text=json.dumps(report,indent=2)+'\n'
if out.exists():assert out.read_text()==text
else:out.write_text(text)
print('PASS16 original captures +16 fresh imports, full binary frame/field graph; SHA256 '+sha(out))
