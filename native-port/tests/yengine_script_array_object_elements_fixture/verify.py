import hashlib,json,runpy
from pathlib import Path
root=Path(__file__).resolve().parent
D=runpy.run_path(str(root/'decode.py'))
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def fault(v):return None if v is None else {k:v[k] for k in ('type','message')}
report={'passed':False,'nativeParityVerified':False,'generatorSha256':sha(root/'Reference.cs'),'generatorAssemblySha256':sha(root/'bin/Reference.dll'),'decoderSha256':sha(root/'decode.py'),'verifierSha256':sha(Path(__file__)),'platforms':{}}
baseline={};backend=None
for platform in ['windows','linux']:
 rows=json.loads((root/platform/'metadata.json').read_text());assert len(rows)==8;cases=[]
 for m in rows:
  name=m['name'];folder=root/platform/name
  assert m['accepted'] and m['suspended'] and m['migrated'] and m['runtime']=='.NET 8.0.34'
  for k in ['compile_exception','initial_exception','production_write_exception','binary_load_exception','queue_restore_exception']:assert m[k] is None,(name,k)
  hashes={k:v for k,v in m['sha256'].items() if k.startswith('original_')}
  if backend is None:backend=hashes
  assert hashes==backend
  for filename,digest in m['sha256'].items():
   if (folder/filename).is_file():assert sha(folder/filename)==digest
  assert m['sha256']['generator_source']==report['generatorSha256'] and m['sha256']['generator_assembly']==report['generatorAssemblySha256']
  code=D['ObjectReader']((folder/'original.yobj').read_bytes()).read()
  reader=D['Reader']((folder/'snapshot.bin').read_bytes());snapshot=reader.read()
  assert code.source_hash==m['source_hash']
  wanted=None
  if name=='object_null_list_fault':wanted={'type':'System.NullReferenceException','message':'null element 0'}
  if name=='object_wrong_backing_fault':wanted={'type':'System.InvalidCastException','message':"Unable to cast object of type 'System.String' to type 'System.Object[]'."}
  assert fault(m['live_resume_exception'])==fault(m['resume_exception'])==wanted
  stage_reports={}
  for stage in ['initial','after_load','live_resume','final']:
   s=m[stage];g=s['globals'];cl=g['input'];arr=cl['objects'][0]
   assert g['after']['value']==int(stage in ['live_resume','final'] and wanted is None)
   expected_own=146 if name=='object_scalars' and stage in ['after_load','final'] else 64 if name=='object_shared' and stage in ['after_load','final'] else 14 if name=='object_wrong_backing_fault' else 4
   assert cl['arrays_heap_use']==expected_own,(name,stage,cl)
   if name=='object_jagged':
    assert cl['script_type']=='object[][]' and cl['class_index']==1 and cl['element_type']=='object[]'
    child=arr['items'][0];assert child['script_type']=='object[]' and child['class_index']==0 and arr['items'][1]['reference_id']==child['reference_id']
    assert g['got']['reference_id']==g['child']['reference_id']==child['reference_id'] and g['same']['value']==1
   if name=='object_shared':
    assert g['same']['value']==1
    for pair in s['object_reference_pairs']:
     if pair['left']=='text' and pair['right'] in ['first','second','backing[0]']:assert pair['same_reference']
    assert arr['items'][4]['reference_id']==arr['items'][5]['reference_id']==g['child']['reference_id']
   if name=='object_scalars':
    assert [x['clr'] for x in arr['items']]==['System.Int32','System.Double','System.String','System.String','OpenSim.Region.ScriptEngine.Shared.LSL_Types+Vector3','OpenSim.Region.ScriptEngine.Shared.LSL_Types+Quaternion']
    assert g['same']['value']==1
   if name=='object_mutate' and stage in ['live_resume','final']:assert arr['items'][0]['value']=='abcdef' and arr['items'][1]['value']==42 and g['got']['value']=='abcdef'
   if name=='object_conversions' and stage in ['live_resume','final']:
    assert [x['clr'] for x in arr['items']]==['System.Int32','System.Double','System.String']
    assert [x['clr'] for x in g['output']['value']]==['OpenSim.Region.ScriptEngine.Shared.LSL_Types+LSLInteger','OpenSim.Region.ScriptEngine.Shared.LSL_Types+LSLFloat','OpenSim.Region.ScriptEngine.Shared.LSL_Types+LSLString']
   observation={k:s[k] for k in ['arrays_heap_used','locals_heap_used','globals','object_reference_pairs']}
   key=(name,stage)
   if platform=='windows':baseline[key]=observation
   else:assert observation==baseline[key],key
   stage_reports[stage]={'globalHeap':s['arrays_heap_used'],'localHeap':s['locals_heap_used'],'inputOwnHeap':cl['arrays_heap_use']}
  if platform=='linux':
   for filename in ['source.lsl','snapshot.bin','original.yobj']:assert (folder/filename).read_bytes()==(root/'windows'/name/filename).read_bytes()
  if name=='object_default':
   structural=json.loads((folder/'cycle-structural-observations.json').read_text());assert structural['wrapper_alias'] and structural['raw_alias']
   assert structural['raw_cycle']['objects'][0]['items'][0]['reference_id']==structural['raw_cycle']['objects'][0]['reference_id']
   assert structural['wrapper_cycle']['objects'][0]['items'][0]['reference_id']==structural['wrapper_cycle']['reference_id']
  cases.append({'name':name,'sourceHash':code.source_hash,'snapshotClassDefinitions':len(reader.classes),'fault':wanted,'stages':stage_reports,'files':{f.name:sha(f) for f in folder.iterdir() if f.is_file()}})
 report['platforms'][platform]={'runtime':m['runtime'],'architecture':m['architecture'],'sourceCaptures':8,'sourceResumeFaults':2,'structuralCycleObservations':2,'cases':cases,'originalBackendSha256':hashes}
report['boundaries']=['Eight actual original source captures per OS, all compiled and production-migrated; two expected source-resume faults per OS.','object[][] is an actual source-generated jagged wrapper: outerindex1/elementobject[],innerindex0/object; backing remains System.Object[].','Source key conversion to Object is raw System.String; direct SDK key boxing from phase40 is a distinct scope.','Element Set leaves own ledger stale4; external migration recomputes Object-backed own charges, e.g.scalars146/shared64.','Self-class/raw-backing cycles are explicit backend injections observed structurally only; raw self-cycle Size, admission and production migration deliberately untested; cycles broken after observation.','No forcedGC, exhaustive CLR type/rank matrix or native parity claim.']
report['passed']=True
(root/'verification.json').write_text(json.dumps(report,indent=2)+'\n')
print('PASS16 source captures,4 expected resume faults,4 bounded structural cycle observations; proof '+sha(root/'verification.json'))
