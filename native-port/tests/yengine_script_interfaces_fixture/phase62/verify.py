"""Actual ORIGINAL interface pending-target changes; no native parity claim."""
from pathlib import Path
import json,hashlib
from decode import Reader
from object_metadata import HeaderReader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def fault(x):return None if x is None else {k:x[k] for k in ['type','message']}
def stable(s):return {k:s[k]for k in ['globals','heap_used','arrays_heap_used','locals_heap_used','frames','object_reference_pairs']}
rows=[];snapshots=[]
for os in ['windows','linux']:
 for name,old,new,heap in [('parameter_recache_changes_target','Base.Read()','Derived.Read()',24),('global_receiver_rebind_changes_target','First.Read()','Second.Read()',32)]:
  folder=R/os/name;d=json.loads((folder/'metadata.json').read_text());f=json.loads((R/(os+'-fresh')/name/'metadata.json').read_text());expected={'type':'System.Exception','message':'frame mismatch '+old+' vs '+new};retry={'type':'System.Exception','message':'frame mismatch '+old+' vs default state_entry'}
  assert d['accepted'] and not d['diagnostics'] and d['suspended'] and d['migrated'] and d['initial_exception'] is None
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  assert d['sha256']['generator_source']==sha(R/'Reference.cs') and d['sha256']['generator_assembly']==sha(R/'bin/Reference.dll') and d['sha256']['original_yengine_assembly']==sha(REPO/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  assert fault(d['live_resume_exception'])==fault(d['resume_exception'])==fault(f['initial_exception'])==expected
  assert f['imported_capture'] and f['suspended'] and f['migrated']
  assert fault(f['live_resume_exception'])==fault(f['resume_exception'])==retry
  assert stable(d['initial'])==stable(d['after_load'])
  assert stable(d['live_resume'])==stable(d['final'])==stable(f['initial'])
  for process,obj in [(os,d),(os+'-fresh',f)]:
   for error in ['production_write_exception','binary_load_exception','queue_restore_exception']:assert obj[error] is None
   for stage in ['initial','after_load','live_resume','final']:
    state=obj[stage];assert state['heap_used']==state['arrays_heap_used']==heap and state['locals_heap_used']==0
    g=state['globals'];assert g['after']['value']==g['result']['value']==0
    if name.startswith('parameter'):assert g['baseCalls']['value']==1 and g['derivedCalls']['value']==0
    else:assert g['firstCalls']['value']==1 and g['secondCalls']['value']==0
   if process==os:
    expected_frames=['default state_entry','Echo(Reader)',old] if name.startswith('parameter') else ['default state_entry',old]
    assert [x['function']for x in obj['initial']['frames']]==expected_frames
   assert [x['function']for x in obj['live_resume']['frames']]==[old]
   actual=R/process/name;parser=Reader((actual/'snapshot.bin').read_bytes());wire=parser.read();header=HeaderReader((actual/'original.yobj').read_bytes()).read()
   assert header['source_hash']==d['source_hash']
   counterpart=R/('linux'+process[len('windows'):]if process.startswith('windows')else'windows'+process[len('linux'):])/name
   assert (actual/'snapshot.bin').read_bytes()==(counterpart/'snapshot.bin').read_bytes()
   snapshots.append({'platform':process,'name':name,'phase':'healthy pre-resume capture'if process==os else'retained inner frame after first mismatch','snapshotSha256':sha(actual/'snapshot.bin'),'metadataSha256':sha(actual/'metadata.json'),'qualifiedFrames':[x[0]for x in wire['frames']],'snapshotTags':[{'offset':a,'tag':b}for a,b in parser.tags],'header':header})
  rows.append({'platform':os,'name':name,'sourceSha256':sha(folder/'source.lsl'),'metadataSha256':sha(folder/'metadata.json'),'snapshotSha256':sha(folder/'snapshot.bin'),'objectSha256':sha(folder/'original.yobj'),'freshMetadataSha256':sha(R/(os+'-fresh')/name/'metadata.json'),'expectedFault':expected,'healthyInitialFrames':[x['function']for x in d['initial']['frames']],'retainedFaultFrames':[old],'globalHeap':heap})
assert len(snapshots)==8
proof={'scope':'Actual unchanged ORIGINAL .NET only; no native parity claim','healthyCaptures':4,'freshImports':4,'retainedFaultSnapshotCount':4,'allSnapshotCount':8,'cases':rows,'snapshots':snapshots,'generatorSha256':sha(R/'Reference.cs'),'assemblySha256':sha(R/'bin/Reference.dll'),'decoderSha256':sha(R/'decode.py'),'verifierSha256':sha(R/'verify.py')}
(R/'verification.json').write_text(json.dumps(proof,indent=2)+'\n');print('Verified4 healthy captures+4 freshimports, exact live/migrated frame mismatch timing/counters and4 retained-fault snapshots')
