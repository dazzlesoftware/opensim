import hashlib,json
from pathlib import Path
from decode import Reader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def stable(s):return {k:s[k] for k in ['globals','heap_used','arrays_heap_used','locals_heap_used','object_reference_pairs']}
def fault(x):return None if x is None else {k:x[k] for k in ['type','message']}
expected={
'insert_replace_remove':(2,1,76,70),'mixed_key_order':(6,6,182,182),
'singleton_list_key':(2,2,78,78),'alias_clear':(1,0,90,64),
'missing_undef':(0,0,64,64),'enumeration_resume':(3,3,82,82),
'null_key_fault':(0,0,64,64),'negative_index_fault':(1,0,72,72)}
faults={'null_key_fault':{'type':'System.ArgumentNullException','message':"Value cannot be null. (Parameter 'key')"},'negative_index_fault':{'type':'System.IndexOutOfRangeException','message':'Index was outside the bounds of the array.'}}
rows=[];baseline={}
for platform in ['windows','linux','windows-fresh','linux-fresh']:
 assert sorted(p.name for p in (R/platform).iterdir() if p.is_dir())==sorted(expected)
 for name,(before,after,ownbefore,ownafter) in expected.items():
  f=R/platform/name;d=json.loads((f/'metadata.json').read_text())
  if platform.endswith('-fresh'):
   assert d['accepted'] and d['imported_capture'] and not d['suspended'] and not d['migrated']
   assert stable(d['initial'])==baseline[name][0]['final']
   assert fault(d['initial_exception'])==faults.get(name)
   if platform=='windows-fresh':assert d['process_id']!=baseline[name][1]
   rows.append({'platform':platform,'name':name,'metadataSha256':sha(f/'metadata.json'),'importedSnapshotSha256':sha(R/platform.removesuffix('-fresh')/name/'snapshot.bin')})
   continue
  assert d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  assert d['imported_capture']==platform.endswith('-fresh')
  assert d['binary_load_exception'] is None and d['queue_restore_exception'] is None
  for stage in ['initial','after_load','live_resume','final']:
   x=d[stage];g=x['globals'];assert x['heap_used']==x['arrays_heap_used']+x['locals_heap_used']
   assert g['before']['value']==before and g['after']['value']==(after if stage in ['live_resume','final'] else 0)
   assert g['a']['own_heap']==(ownafter if stage in ['live_resume','final'] else ownbefore)
   if name=='alias_clear':assert g['alias']['type']=='associative_reference' and g['alias']['reference_id']==g['a']['reference_id']
   if name=='singleton_list_key':assert len(g['a']['entries'])==2
   if name=='missing_undef':assert g['a']['entries']==[] and g['missing']['type']=='null'
  for k in ['live_resume_exception','resume_exception']:assert fault(d[k])==faults.get(name)
  if name=='mixed_key_order':assert [e['key']['clr'] for e in d['initial']['globals']['a']['entries']]==['System.Double','System.Int32','OpenSim.Region.ScriptEngine.Shared.LSL_Types+Quaternion','System.String','OpenSim.Region.ScriptEngine.Shared.LSL_Types+Vector3','OpenSim.Region.ScriptEngine.Shared.LSL_Types+list']
  if name=='enumeration_resume':assert d['final']['globals']['missing']['value']==3
  for k,h in d['sha256'].items():
   if (f/k).is_file():assert sha(f/k)==h
  assert d['sha256']['generator_source']==sha(R/'Reference.cs')
  assert d['sha256']['generator_assembly']==sha(R/'bin/Release/net8.0/Reference.dll')
  for k,file in [('original_yengine_assembly','OpenSim.Region.ScriptEngine.YEngine.dll'),('original_scene_assembly','OpenSim.Region.Framework.dll'),('original_plugins_assembly','OpenSim.Region.ScriptEngine.Shared.Api.dll')]:
   # Original harness metadata records backend hashes; authoritative YEngine required here.
   if k=='original_yengine_assembly':assert sha(REPO/'bin'/file)==d['sha256'][k]
  decoded=Reader((f/'snapshot.bin').read_bytes()).read()
  assert len(decoded['globals'])==11 and decoded['frames'] and decoded['globals'][0]['kind']=='array'
  arrays=decoded['globals'][0]['items'];assert len(arrays)==2 and arrays[0]['kind']=='associative'
  assert len(arrays[0]['entries'])==before
  if name=='alias_clear':assert arrays[0] is arrays[1]
  signature={st:stable(d[st]) for st in ['initial','after_load','live_resume','final']}
  if platform=='windows':baseline[name]=(signature,d['process_id'])
  else:
   assert signature==baseline[name][0]
   for file in ['source.lsl','original.yobj','snapshot.bin']:assert (f/file).read_bytes()==(R/'windows'/name/file).read_bytes()
   if platform=='windows-fresh':assert d['process_id']!=baseline[name][1]
  rows.append({'platform':platform,'name':name,'metadataSha256':sha(f/'metadata.json'),'sourceSha256':sha(f/'source.lsl'),'objectSha256':sha(f/'original.yobj'),'snapshotSha256':sha(f/'snapshot.bin')})
proof={'schemaVersion':1,'passed':True,'fullParityVerified':False,'nativeParityVerified':False,'sourceCases':8,'platforms':['Windows','Linux'],'sourceRuns':16,'freshProcessImports':16,'scope':'Unchanged original compiler/runtime source-generated associative array basics. Independent bounded binary snapshot decoder verifies tag14 entries and alias references. Runtime observations copy dictionary state without invoking enumeration. No native implementation parity claim.','pending':['quota boundary/finalizer semantics','cycles','foreach syntax','unsupported-key and comparer-overflow edge cases','typed null array cast','native parity'],'generatorSha256':sha(R/'Reference.cs'),'decoderSha256':sha(R/'decode.py'),'verifierSha256':sha(Path(__file__)),'originalArraySourceSha256':sha(REPO/'OpenSim/Region/ScriptEngine/YEngine/XMRArray.cs'),'cases':rows}
encoded=json.dumps(proof,indent=2)+'\n';out=R/'verification.json'
if out.exists():assert out.read_text()==encoded
else:out.write_text(encoded)
print('PASS: original associative basics 8 scripts x2 OS, 16 fresh-process imports, independent tag14 decode; '+sha(out))
