"""Compiled Object-to-associative nullable casts: actual original, not unused helper inference."""
from pathlib import Path
import hashlib,json,runpy
R=Path(__file__).resolve().parent
S=runpy.run_path(str(R/'wire_support.py'));Reader=S['Reader'];semantic=S['semantic'];defs=S['defs']
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
expected={'null_cast_alias_parameter_return':1,'null_count_fault':0,'null_clear_fault':0,'scalar_cast_fault':0,'nonnull_cast_identity':1,'null_object_parameter_sleep_return':1}
nullfault={'type':'System.NullReferenceException','message':'Object reference not set to an instance of an object.'}
scalarfault={'type':'System.InvalidCastException','message':"Unable to cast object of type 'System.Int32' to type 'OpenSim.Region.ScriptEngine.Yengine.XMR_Array'."}
faults={'null_count_fault':nullfault,'null_clear_fault':nullfault,'scalar_cast_fault':scalarfault}
def fault(e):return None if e is None else {k:e[k] for k in ['type','message']}
report=dict(schemaVersion=1,passed=True,fullParityVerified=False,nativeParityVerified=False,scope='Six accepted original associative nullable Objectcasts/aliases/typedparameter-return/nullmembers/scalarfault sources plus one explicitliteralundef compilefail perOS, full11lane/tag14/framewire andfreshimports',generatorSha256=sha(R/'Reference.cs'),generatorAssemblySha256=sha(R/'bin/Reference.dll'),decoderSha256=sha(R/'decode.py'),wireSupportSha256=sha(R/'wire_support.py'),verifierSha256=sha(Path(__file__)),platforms={},freshProcessImports={})
baseline={}
for platform,folder in [('windows','windows-final'),('linux','linux-final')]:
 rows=json.loads((R/folder/'metadata.json').read_text());assert len(rows)==7;captures=[];rejected=[]
 for d in rows:
  n=d['name'];f=R/folder/n
  if n=='null_parameter_sleep_return':
   assert not d['accepted'] and d['diagnostics']==['illegal to cast from undef to array'] and d['compile_exception'] is None
   assert not (f/'original.yobj').exists() and not(f/'snapshot.bin').exists()
   rejected.append(dict(name=n,diagnostics=d['diagnostics'],sourceSha256=sha(f/'source.lsl')));continue
  assert n in expected and d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  for k in ['compile_exception','initial_exception','production_write_exception','binary_load_exception','queue_restore_exception']:assert d[k] is None,(n,k,d[k])
  for k in ['live_resume_exception','resume_exception']:assert fault(d[k])==faults.get(n)
  for st in ['live_resume','final']:
   x=d[st];g=x['globals'];assert g['result']['value']==expected[n] and g['after']['value']==(0 if n in faults else 1)
   if n=='null_cast_alias_parameter_return':assert all(g[k]['type']=='null' for k in ['a','alias','returned'])
   elif n in ['null_count_fault','null_clear_fault','null_object_parameter_sleep_return']:assert g['a']['type']=='null'
   elif n=='nonnull_cast_identity':assert g['a']['reference_id']==g['alias']['reference_id']==g['input']['reference_id'] and g['a']['own_heap']==70
  parser=Reader((f/'snapshot.bin').read_bytes());snapshot=parser.read();refs=S['verify_wire']((f/'source.lsl').read_text(),d['initial'],snapshot)
  assert snapshot['globals'][0]['element_type']=='xa'
  if n in ['null_cast_alias_parameter_return','null_count_fault','null_clear_fault']:assert all(v is None for v in snapshot['globals'][0]['items'])
  if n=='null_object_parameter_sleep_return':
   frames=d['initial']['frames'];assert len(frames)==2 and frames[-1]['function']=='Pass(array)' and frames[-1]['slot_values'][0]['type']=='null'
  for st in ['initial','after_binary_load','after_load','live_resume','final']:
   x=d[st];assert x['heap_used']==x['arrays_heap_used']+x['locals_heap_used']
  for k,h in d['sha256'].items():
   if (f/k).is_file():assert sha(f/k)==h
  assert d['sha256']['generator_source']==report['generatorSha256'] and d['sha256']['generator_assembly']==report['generatorAssemblySha256']
  assert d['sha256']['original_yengine_assembly']==sha(R.parents[2]/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  if platform=='windows':baseline[n]=d
  else:
   for st in ['initial','after_binary_load','after_load','live_resume','final']:assert semantic(d[st])==semantic(baseline[n][st]),(n,st)
   for fn in ['source.lsl','original.yobj','snapshot.bin']:assert (f/fn).read_bytes()==(R/'windows-final'/n/fn).read_bytes()
  captures.append(dict(name=n,captureDirectory=folder,sourceSha256=sha(f/'source.lsl'),objectSha256=sha(f/'original.yobj'),snapshotSha256=sha(f/'snapshot.bin'),metadataSha256=sha(f/'metadata.json'),result=expected[n],fault=faults.get(n),independentReferences=refs))
 assert len(captures)==6 and len(rejected)==1
 report['platforms'][platform]=dict(cases=captures,rejected=rejected,processId=rows[0]['process_id'],metadataSha256=sha(R/folder/'metadata.json'),originalBackendSha256={k:v for k,v in rows[0]['sha256'].items() if k.startswith('original_')})
for platform,folder in [('Windows','windows-fresh'),('Linux','linux-fresh')]:
 rows=json.loads((R/folder/'metadata.json').read_text());assert len(rows)==7
 for d in rows:
  if d['name']=='null_parameter_sleep_return':assert not d['accepted'] and d['diagnostics']==['illegal to cast from undef to array'];continue
  assert d['accepted'] and d['imported_capture'] and not d['suspended'] and not d['migrated']
  assert fault(d['initial_exception'])==faults.get(d['name'])
  assert semantic(d['initial'])==semantic(baseline[d['name']]['final']) and d['process_id']!=baseline[d['name']]['process_id']
 report['freshProcessImports'][platform]=dict(cases=6,compilefailControls=1,processId=rows[0]['process_id'],metadataSha256=sha(R/folder/'metadata.json'))
report['measuredBehavior']={'nullObjectCast':'(array)ObjectVariableNULL compiles andproducesNULL. Typedarrayaliases/parameter/return preserveNULL; ObjectupcastofNULLarray equalsundef.', 'literalUndef':'(array)undef is originalcompilerREJECT illegal to cast from undef to array. ActualObjectvariableNULLcast differs.', 'members':'NULLarray.count and.clear throwexactstandardNullReferenceException aftersleep.', 'scalar':'Int32Object cast toarray exactInvalidCastException CLRfullname.', 'identity':'NonnullObject-to-array preservesoriginalarrayinstance.', 'wire':'ActualXa[] globalfieldarrays containNULL elements; typednullarrayparameter capturedin Pass(array) originalframe. Fullbinaryreferencegraphverified.'}
report['boundaries']=['Six accepted plusonecompilefail perOS,12captures+12freshimports; no native/fullparity claim.','Historical initial6case Windows attempt/DLL/source preserved in history-attempt01 andwindows; authoritative captures windows-final/linux-final.','No nullreceiver key/RHS evaluationorder, otherinvalidscalarfamilies oralltypecast/implicitconversionmatrix claimed.']
out=R/'verification.json';text=json.dumps(report,indent=2)+'\n'
if out.exists():assert out.read_text()==text
else:out.write_text(text)
print('PASS12 actual captures +12freshimports +4literalcompilefails full11lane/tag14/framewire SHA256 '+sha(out))
