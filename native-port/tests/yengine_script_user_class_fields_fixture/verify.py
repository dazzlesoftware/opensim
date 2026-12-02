"""Independent original ordinary fields/defaults/initializer proof."""
from pathlib import Path
import hashlib,json,runpy
R=Path(__file__).resolve().parent
S=runpy.run_path(str(R/'wire_support.py'));Reader=S['Reader'];semantic=S['semantic'];defs=S['defs']
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
expected={'all_primitive_defaults':0,'spatial_component_methods':14,'field_initializer_order':123,'initializer_constructor_sleep':1234,'typed_array_field_alias':17,'null_class_field_read':0,'associative_field_default':0}
def resolve(stage,node):return defs(stage)[node['reference_id']] if node['type'] in ['script_class_reference','array_reference','associative_reference'] else node
def fault(e):return None if e is None else {k:e[k] for k in ['type','message']}
nullfault={'type':'System.NullReferenceException','message':'Object reference not set to an instance of an object.'}
report=dict(schemaVersion=1,passed=True,fullParityVerified=False,nativeParityVerified=False,scope='Seven actual original ordinary-class allprimitive defaults/spatial components/initializers/typedarray/nullclass/associativefield source cases both OS, production migration/freshimports. Associative field is separate native dependency.',generatorSha256=sha(R/'Reference.cs'),generatorAssemblySha256=sha(R/'bin/Release/net8.0/Reference.dll'),decoderSha256=sha(R/'decode.py'),wireSupportSha256=sha(R/'wire_support.py'),verifierSha256=sha(Path(__file__)),platforms={},freshProcessImports={})
baseline={}
for platform in ['windows','linux']:
 rows=json.loads((R/platform/'metadata.json').read_text());assert len(rows)==7
 captures=[]
 for d in rows:
  n=d['name'];f=R/platform/n
  assert n in expected and d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  for k in ['compile_exception','initial_exception','production_write_exception','binary_load_exception','queue_restore_exception']:assert d[k] is None,(n,k,d[k])
  for k in ['live_resume_exception','resume_exception']:assert fault(d[k])==(nullfault if n=='null_class_field_read' else None)
  for st in ['live_resume','final']:
   x=d[st];g=x['globals'];assert g['result']['value']==expected[n] and g['after']['value']==(0 if n=='null_class_field_read' else 1)
   obj=resolve(x,g['a']);fields=obj['instance_fields']
   if n=='all_primitive_defaults':
    assert obj['arrays_heap_use']==70
    assert fields['iarChars'][0]['utf16']==0 and fields['iarFloats'][0]['bits']=='0000000000000000' and fields['iarIntegers'][0]['value']==0
    assert [v['value'] for v in fields['iarRotations'][0]['value']]==[0,0,0,1]
    assert [v['value'] for v in fields['iarVectors'][0]['value']]==[0,0,0]
    assert [v['value'] for v in fields['iarStrings']]==['',''] and fields['iarLists'][0]['value']==[] and fields['iarObjects'][0]['type']=='null'
   elif n=='spatial_component_methods':
    assert obj['arrays_heap_use']==56 and [v['value'] for v in fields['iarRotations'][0]['value']]==[5,0,0,4] and [v['value'] for v in fields['iarVectors'][0]['value']]==[2,3,0]
   elif n in ['field_initializer_order','initializer_constructor_sleep']:assert [v['value'] for v in fields['iarIntegers']]==[1,2] and obj['arrays_heap_use']==8
   elif n=='typed_array_field_alias':
    arr=resolve(x,fields['iarSDTClObjs'][0]);assert arr['reference_id']==g['alias']['reference_id'] and arr['arrays_heap_use']==8 and obj['arrays_heap_use']==0
    assert resolve(x,arr['objects'][0])['items'][0]['value']==17
   elif n=='null_class_field_read':assert fields['iarSDTClObjs'][0]['type']=='null'
   elif n=='associative_field_default':assert fields['iarArrays'][0]['type']=='associative' and fields['iarArrays'][0]['entries']==[] and fields['iarArrays'][0]['own_heap']==64 and obj['arrays_heap_use']==0
  parser=Reader((f/'snapshot.bin').read_bytes());snapshot=parser.read();refs=S['verify_wire']((f/'source.lsl').read_text(),d['initial'],snapshot)
  if n=='initializer_constructor_sleep':assert d['initial']['globals']['a']['type']=='null' and d['initial']['globals']['order']['value']==123 and len(d['initial']['frames'])==3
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
 report['platforms'][platform]=dict(cases=captures,processId=rows[0]['process_id'],metadataSha256=sha(R/platform/'metadata.json'),originalBackendSha256={k:v for k,v in rows[0]['sha256'].items() if k.startswith('original_')})
for platform,folder in [('Windows','windows-imported'),('Linux','linux-imported-windows')]:
 rows=json.loads((R/folder/'metadata.json').read_text());assert len(rows)==7
 for d in rows:
  assert d['accepted'] and d['imported_capture'] and not d['suspended'] and not d['migrated']
  assert fault(d['initial_exception'])==fault(baseline[d['name']]['resume_exception'])
  assert semantic(d['initial'])==semantic(baseline[d['name']]['final']) and d['process_id']!=baseline[d['name']]['process_id']
 report['freshProcessImports'][platform]=dict(cases=7,processId=rows[0]['process_id'],metadataSha256=sha(R/folder/'metadata.json'))
report['measuredBehavior']={'defaults':'char0,integer0,float+0,vectorzero,rotationIDENTITY(0,0,0,1),String/Keyempty,Listempty,Objectnull. Fixedscalar own70.', 'components':'this.vector.x=2/y+=3 and rotation.s=4/x+=5 supported, final14/own56.', 'initializers':'Field initializers call globals in declaration order1,2 before constructor3, constructor resume4 once; globalclass variable remainsnull during constructor sleep.', 'references':'Typed integer[] field aliases global array and survivesmigration; nested null class field throwsstandardNullRef.', 'associativeDependency':'array field automatically receives nonnull empty dictionaryown64, enclosingclass own0. Separate native dependency, not native claim.'}
report['boundaries']=['Seven bounded sources perOS,14captures+14freshimports; no native/fullparity claim.','No initializer inheritance/static/exception/default constructor matrix, arbitrarycomponent compound evaluation order, or associative mutation/quotas/cycles claimed.']
out=R/'verification.json';text=json.dumps(report,indent=2)+'\n'
if out.exists():assert out.read_text()==text
else:out.write_text(text)
print('PASS14 actual captures +14 freshimports all11lanes/tag14/frame wire; SHA256 '+sha(out))
