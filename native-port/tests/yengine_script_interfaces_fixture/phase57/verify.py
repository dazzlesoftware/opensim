"""Bounded unchanged original cache/heap evidence; no native parity claim."""
from pathlib import Path
import json,hashlib
from decode import Reader
from object_metadata import HeaderReader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def clean(x):
 if isinstance(x,dict):return {k:clean(v) for k,v in x.items() if k!='stack'}
 if isinstance(x,list):return [clean(v) for v in x]
 return x
def stable(d):return {k:d[k] for k in ['globals','heap_used','heap_left','arrays_heap_used','locals_heap_used','object_reference_pairs','frames']}
def cache(d,name='a'):return next(x for x in d['cached_interfaces'] if x['global']==name)
def g(d,n):return d['globals'][n]['value']
accepted=['cache_eager_conversion_stages','interface_in_list','ancestor_object_cast','ancestor_base_alias','ancestor_redeclared_interface'];rows=[];failures=[];snapshots=[]
for os in ['windows','linux']:
 for process in [os,os+'-fresh']:
  aggregate=json.loads((R/process/'metadata.json').read_text());assert len(aggregate)==7
  bad=[x for x in aggregate if not x['accepted']];assert len(bad)==2
  for x in bad:
   assert x['name'] in ['ancestor_implicit','ancestor_explicit'] and x['diagnostics']==['illegal to cast from Derived to Reader'] and x['compile_exception'] is None
   failures.append({'platform':process,'name':x['name'],'diagnostics':x['diagnostics'],'sourceSha256':sha(R/process/x['name']/'source.lsl'),'aggregateMetadataSha256':sha(R/process/'metadata.json')})
 for n in accepted:
  folder=R/os/n;d=json.loads((folder/'metadata.json').read_text());fresh=json.loads((R/(os+'-fresh')/n/'metadata.json').read_text())
  assert d['accepted'] and not d['diagnostics'] and d['suspended'] and d['migrated'] and fresh['imported_capture']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  assert d['sha256']['generator_source']==sha(R/'Reference.cs') and d['sha256']['generator_assembly']==sha(R/'bin/Reference.dll') and d['sha256']['original_yengine_assembly']==sha(REPO/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  for x in [d,fresh]:
   for k in ['binary_load_exception','queue_restore_exception','production_write_exception']:assert x[k] is None
  assert stable(d['initial'])==stable(d['after_load']) and stable(d['final'])==stable(fresh['initial'])
  for obj in [d,fresh]:
   for stage in ['initial','after_load','live_resume','final']:
    x=obj.get(stage)
    if x is None:continue
    assert x['heap_used']==x['arrays_heap_used']+x['locals_heap_used'] and x['locals_heap_used']==0
    for instance in x['cached_interfaces']:
     assert not instance['table_cache_is_null']
     for table in instance['tables']:
      assert not table['is_null'] and table['length']==1 and table['target_is_self']==[True]
      size=clean(table['size']);assert size=={'heapSize':8,'listSize':None,'heapError':None,'listError':{'type':'System.Exception','message':'Unknown type in List.Size: System.Delegate[]'}}
  if n=='cache_eager_conversion_stages':
   initial=cache(d['initial']);assert initial['own_heap']==4 and len(initial['tables'])==2 and all(not t['aliases'] for t in initial['tables'])
   assert [t['methods'] for t in initial['tables']]==[['Box.Read()'],['Box.Write()']]
   assert d['initial']['heap_used']==40 and g(d['initial'],'h0')==40
   assert d['final']['heap_used']==48 and g(d['final'],'h1')==48 and g(d['final'],'h2')==0
   assert cache(d['final'])['tables'][0]['aliases']==['reader','boxed']
   assert fresh['suspended'] and fresh['migrated']
   assert g(fresh['final'],'h2')==48 and g(fresh['final'],'after')==1 and fresh['final']['heap_used']==48
   assert cache(fresh['final'])['tables'][0]['aliases']==['again'] and cache(fresh['final'])['tables'][1]['aliases']==['writer']
  elif n=='interface_in_list':
   expected={'type':'System.Exception','message':'Unknown type in List.Size: System.Delegate[]'}
   assert clean(d['live_resume_exception'])==clean(d['resume_exception'])==clean(fresh['initial_exception'])==expected
   assert d['initial']['heap_used']==d['final']['heap_used']==12 and g(d['final'],'after')==0
   assert cache(d['initial'])['tables'][0]['aliases']==['alias'] and cache(d['after_load'])['tables'][0]['aliases']==[]
  else:
   assert d['live_resume_exception'] is None and d['resume_exception'] is None and fresh['initial_exception'] is None
   assert g(d['final'],'after')==1
   tables=cache(d['initial'])['tables'];assert all(t['methods']==['Derived.Read()'] for t in tables)
   if n=='ancestor_redeclared_interface':assert len(tables)==2 and tables[1]['aliases']==['alias']
   else:assert len(tables)==1 and not tables[0]['aliases'] and cache(d['final'])['tables'][0]['aliases']==['alias']
   if n!='ancestor_object_cast':assert g(d['final'],'result')==2
  for process in [os,os+'-fresh']:
   f=R/process/n
   if not (f/'snapshot.bin').exists():continue
   parser=Reader((f/'snapshot.bin').read_bytes());wire=parser.read();header=HeaderReader((f/'original.yobj').read_bytes()).read();assert header['source_hash']==d['source_hash']
   counterpart=R/('linux'+process[len('windows'):] if process.startswith('windows') else 'windows'+process[len('linux'):])/n
   assert (f/'snapshot.bin').read_bytes()==(counterpart/'snapshot.bin').read_bytes()
   assert (f/'original.yobj').read_bytes()==(counterpart/'original.yobj').read_bytes()
   snapshots.append({'platform':process,'name':n,'sourceSha256':sha(f/'source.lsl'),'metadataSha256':sha(f/'metadata.json'),'snapshotSha256':sha(f/'snapshot.bin'),'objectSha256':sha(f/'original.yobj'),'qualifiedFrames':[x[0] for x in wire['frames']],'header':header,'snapshotTags':[{'offset':a,'tag':b} for a,b in parser.tags]})
  rows.append({'platform':os,'name':n,'metadataSha256':sha(folder/'metadata.json'),'sourceSha256':sha(folder/'source.lsl'),'snapshotSha256':sha(folder/'snapshot.bin'),'objectSha256':sha(folder/'original.yobj'),'freshMetadataSha256':sha(R/(os+'-fresh')/n/'metadata.json'),'initialCache':clean(d['initial']['cached_interfaces']),'loadedCache':clean(d['after_load']['cached_interfaces']),'liveResumedCache':clean(d['live_resume']['cached_interfaces']),'resumedCache':clean(d['final']['cached_interfaces']),'freshResumedCache':clean(fresh['final']['cached_interfaces'])})
assert len(snapshots)==12
(R/'type-wire-observations.json').write_text(json.dumps(snapshots,indent=2)+'\n')
proof={'scope':'Actual unchanged ORIGINAL .NET only; no native parity claim','sourceCaptureCount':10,'additionalFreshCaptureCount':2,'allSnapshotCount':12,'freshImports':10,'compileRejections':8,'cases':rows,'compileFailures':failures,'generatorSha256':sha(R/'Reference.cs'),'assemblySha256':sha(R/'bin/Reference.dll'),'decoderSha256':sha(R/'decode.py'),'objectMetadataReaderSha256':sha(R/'object_metadata.py'),'verifierSha256':sha(R/'verify.py'),'typeWireObservationsSha256':sha(R/'type-wire-observations.json')}
(R/'verification.json').write_text(json.dumps(proof,indent=2)+'\n');print('Verified10 original captures+10 fresh imports+2 additional fresh captures+8 compile rejects')
