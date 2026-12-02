"""Actual ORIGINAL resume-time interface parameter conversion oracle."""
from pathlib import Path
import json,hashlib
from decode import Reader
from object_metadata import HeaderReader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def stable(d):return {k:d[k] for k in ['globals','heap_used','heap_left','arrays_heap_used','locals_heap_used','object_reference_pairs','frames']}
def same(d,a,b):return next(x for x in d['object_reference_pairs'] if {x['left'],x['right']}=={a,b})['same_reference']
def cache(d):return next(x for x in d['cached_interfaces'] if x['global']=='a')['tables'][0]['aliases']
rows=[]
for os in ['windows','linux']:
 for name in ['parameter_return','parameter_and_local']:
  folder=R/os/name;d=json.loads((folder/'metadata.json').read_text());f=json.loads((R/(os+'-fresh')/name/'metadata.json').read_text())
  assert d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics'] and f['imported_capture'] and not f['suspended']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  assert d['sha256']['generator_source']==sha(R/'Reference.cs') and d['sha256']['generator_assembly']==sha(R/'bin/Reference.dll') and d['sha256']['original_yengine_assembly']==sha(REPO/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  for x in [d,f]:
   for key in ['initial_exception','live_resume_exception','resume_exception','binary_load_exception','queue_restore_exception','production_write_exception']:assert x[key] is None
  assert stable(d['initial'])==stable(d['after_load']) and stable(d['final'])==stable(f['initial'])
  for stage in ['initial','after_load','live_resume','final']:
   state=d[stage];assert state['heap_used']==state['arrays_heap_used']==(20 if name=='parameter_return' else 36) and state['locals_heap_used']==0
  assert same(d['live_resume'],'alias','returned') and not same(d['final'],'alias','returned')
  assert cache(d['initial'])==['alias'] and cache(d['after_load'])==[]
  if name=='parameter_and_local':
   assert same(d['final'],'paramOut','returned') and same(d['final'],'localOut','alias') and not same(d['final'],'paramOut','localOut')
   assert cache(d['final'])==['paramOut','returned']
  else:assert cache(d['final'])==['returned']
  reader=Reader((folder/'snapshot.bin').read_bytes());wire=reader.read();header=HeaderReader((folder/'original.yobj').read_bytes()).read()
  assert [x[0] for x in wire['frames']]==['default state_entry','Echo(Reader)']
  param=wire['frames'][1][2]['items'][0];alias=wire['globals'][10]['items'][2 if name=='parameter_and_local' else 0];assert param is alias
  if name=='parameter_and_local':assert wire['frames'][1][2]['items'][1] is param
  il=(folder/'original.il.txt').read_text();assert 'CastObj2IFace(Object,String) -> Delegate[]' in il
  counterpart=R/('linux' if os=='windows' else 'windows')/name
  for file in ['snapshot.bin','original.yobj']:assert (folder/file).read_bytes()==(counterpart/file).read_bytes()
  rows.append({'platform':os,'name':name,'sourceSha256':sha(folder/'source.lsl'),'metadataSha256':sha(folder/'metadata.json'),'snapshotSha256':sha(folder/'snapshot.bin'),'objectSha256':sha(folder/'original.yobj'),'freshMetadataSha256':sha(R/(os+'-fresh')/name/'metadata.json'),'qualifiedFrames':[x[0] for x in wire['frames']],'snapshotTags':[{'offset':o,'tag':t} for o,t in reader.tags],'header':header})
proof={'scope':'Actual unchanged ORIGINAL .NET only; no native parity claim','captures':4,'freshImports':4,'cases':rows,'generatorSha256':sha(R/'Reference.cs'),'assemblySha256':sha(R/'bin/Reference.dll'),'decoderSha256':sha(R/'decode.py'),'verifierSha256':sha(R/'verify.py')}
(R/'verification.json').write_text(json.dumps(proof,indent=2)+'\n');print('Verified4 original captures+4 fresh imports, resume-only parameter recache and preserved local alias')
