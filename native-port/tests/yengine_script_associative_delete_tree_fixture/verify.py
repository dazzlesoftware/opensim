import hashlib,json
from pathlib import Path
from decode import Reader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def stable(s):return {k:s[k] for k in ['globals','heap_used','arrays_heap_used','locals_heap_used']}
scope=json.loads((R/'scope.json').read_text());perms={row[0]:[-2147483648,0,2147483647,-1,1] for row in scope['operations']};lookup=scope['lookupKeys']
A=[-1,0,1,2147483647,-2147483648];B=[-2147483648,-1,0,1,2147483647];C=[0,1,2147483647,-2147483648,-1]
rows=[];baseline={}
for platform in ['windows','linux','windows-fresh','linux-fresh']:
 for name,keys in perms.items():
  f=R/platform/name;d=json.loads((f/'metadata.json').read_text())
  assert d['accepted'] and not d['diagnostics'] and d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  assert d['initial_exception'] is None
  for file,h in d['sha256'].items():
   if (f/file).is_file():assert sha(f/file)==h
  assert d['sha256']['generator_source']==sha(R/'Reference.cs')
  assert d['sha256']['generator_assembly']==sha(R/'bin/Reference.dll')
  assert d['sha256']['original_yengine_assembly']==sha(REPO/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  if platform.endswith('-fresh'):
   assert d['imported_capture'] and not d['suspended'] and not d['migrated']
   original=json.loads((R/platform.removesuffix('-fresh')/name/'metadata.json').read_text())
   # Linux uses independent --rm containers, each process is namespace PID1.
   if platform=='windows-fresh':assert d['process_id']!=original['process_id']
   assert stable(d['initial'])==stable(original['final'])
   rows.append({'platform':platform,'name':name,'metadataSha256':sha(f/'metadata.json'),'importedSnapshotSha256':sha(R/platform.removesuffix('-fresh')/name/'snapshot.bin')});continue
  assert d['suspended'] and d['migrated'] and not d['imported_capture']
  for error in ['live_resume_exception','resume_exception','binary_load_exception','queue_restore_exception','production_write_exception']:assert d[error] is None
  expected={k:10+i for i,k in enumerate(keys)}
  changed={'remove_min_reinsert':(-2147483648,90),'remove_zero_reinsert':(0,91),'missing_remove_max_reinsert':(2147483647,92)}[name]
  expected[changed[0]]=changed[1]
  before=B if name=='remove_min_reinsert' else A
  after=C if name=='remove_min_reinsert' else B
  for stage in ['initial','after_load','live_resume','final']:
   state=d[stage];g=state['globals'];order=before if stage in ['initial','live_resume'] else after
   assert [(e['key']['value'],e['value']['value']) for e in g['a']['entries']]==[(k,expected[k]) for k in order]
   assert g['a']['own_heap']==104
   assert g['removedCount']['value']==4 and g['removedValue']['type']=='null'
   assert [x['value'] for x in g['removedKeys']['value']]==[k for k in A if k!=changed[0]]
   assert state['heap_used']==state['arrays_heap_used']+state['locals_heap_used']
   for prefix,order2 in [('before',before),('after',before if stage=='live_resume' else after)]:
    if prefix=='after' and stage in ['initial','after_load']:
     assert g['afterCount']['value']==0;continue
    assert g[prefix+'Count']['value']==5
    assert [x['value'] for x in g[prefix+'Keys']['value']]==order2
    assert [x['value'] for x in g[prefix+'Values']['value']]==[expected[k] for k in order2]
    for i,k in enumerate(lookup):
     value=g[prefix+'Get'+str(i)]
     missing_existing=(name=='missing_remove_max_reinsert' and k==-2147483648 and not(prefix=='after' and stage=='final'))
     if k in expected and not missing_existing:assert value['value']==expected[k] and value['clr']=='System.Int32'
     else:assert value['type']=='null'
  wire=Reader((f/'snapshot.bin').read_bytes()).read();assert wire['frames'] and len(wire['globals'])==11
  entries=wire['globals'][0]['items'][0]['entries'];assert len(entries)==5
  sig={s:stable(d[s]) for s in ['initial','after_load','live_resume','final']}
  if platform=='windows':baseline[name]=sig
  else:
   assert baseline[name]==sig
   for file in ['source.lsl','original.yobj','snapshot.bin']:assert (f/file).read_bytes()==(R/'windows'/name/file).read_bytes()
  rows.append({'platform':platform,'name':name,'metadataSha256':sha(f/'metadata.json'),'sourceSha256':sha(f/'source.lsl'),'objectSha256':sha(f/'original.yobj'),'snapshotSha256':sha(f/'snapshot.bin'),'liveOrder':before,'migratedOrder':after,'existingLookupsAllFound':True,'missingLookupsNull':True})
proof={'schemaVersion':1,'passed':True,'nativeParityVerified':False,'sourceCases':3,'sourceRuns':6,'freshProcessImports':6,'runtime':'.NET 8.0.34','platforms':['Windows','Linux'],'scope':'Unchanged original source associative deletion and reinsertion with nontransitive Int32 comparer; exact live/production migration ordering and existing/missing lookups.','findings':['Delete missing key still performs original red-black rebalancing. After missing2/deleteMAX/reinsertMAX, MIN remains enumerated but Get(MIN) returns null live.','Production migration rebuild makes MIN reachable again.','Delete/reinsert MIN or zero preserves count5/own104 and exact original enumeration transitions.'],'pending':['Native parity','Broader deletion/permutation/comparator families'],'generatorSha256':sha(R/'Reference.cs'),'assemblySha256':sha(R/'bin/Reference.dll'),'decoderSha256':sha(R/'decode.py'),'verifierSha256':sha(Path(__file__)),'originalArraySourceSha256':sha(REPO/'OpenSim/Region/ScriptEngine/YEngine/XMRArray.cs'),'cases':rows}
encoded=json.dumps(proof,indent=2)+'\n';out=R/'verification.json'
if out.exists():assert out.read_text()==encoded
else:out.write_text(encoded)
print('PASS6 captures +6 fresh imports; '+sha(out))
