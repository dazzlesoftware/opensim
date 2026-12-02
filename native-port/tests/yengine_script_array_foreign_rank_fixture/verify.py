import hashlib,json,runpy
from pathlib import Path
root=Path(__file__).resolve().parent;D=runpy.run_path(str(root/'decode.py'))
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def fault(v):return None if v is None else {k:v[k] for k in ('type','message')}
def suffix(n):return '['+','*(n-1)+']'
proof={'passed':False,'nativeParityVerified':False,'generatorSha256':sha(root/'Reference.cs'),'generatorAssemblySha256':sha(root/'bin/Reference.dll'),'decoderSha256':sha(root/'decode.py'),'verifierSha256':sha(Path(__file__)),'platforms':{}}
base={};backend=None
for platform in ['windows','linux']:
 rows=json.loads((root/platform/'metadata.json').read_text());assert len(rows)==12;cases=[]
 for m in rows:
  name=m['name'];family,caller,foreign,operation=name.split('_');caller=int(caller[1:]);foreign=int(foreign[1:]);folder=root/platform/name
  assert m['accepted'] and m['suspended'] and m['migrated'] and m['runtime']=='.NET 8.0.34'
  assert all(m[k] is None for k in ['initial_exception','production_write_exception','binary_load_exception','queue_restore_exception'])
  hashes={k:v for k,v in m['sha256'].items() if k.startswith('original_')}
  if backend is None:backend=hashes
  assert hashes==backend
  for filename,digest in m['sha256'].items():
   if (folder/filename).is_file():assert sha(folder/filename)==digest
  assert m['sha256']['generator_source']==proof['generatorSha256'] and m['sha256']['generator_assembly']==proof['generatorAssemblySha256']
  injection=json.loads((folder/'foreign-injection.json').read_text())
  assert injection['foreignClassIndex']==0 and injection['foreignType']==family+suffix(foreign) and injection['ownerDifferent'] and injection['callerCodeDifferent'] and injection['injectedAlias']
  code=D['ObjectReader']((folder/'original.yobj').read_bytes()).read();owner_code=D['ObjectReader']((folder/'foreign-original.yobj').read_bytes()).read()
  assert code.types[family+suffix(caller)]['index']==owner_code.types[family+suffix(foreign)]['index']==0
  reader=D['Reader']((folder/'snapshot.bin').read_bytes());reader.read();assert len(reader.classes)==1
  assert reader.classes[0]['class_index']==0 and reader.classes[0]['instance_arrays'][3]['items']==list(range(2,foreign+2))
  owner_reader=D['Reader']((folder/'foreign-snapshot.bin').read_bytes());owner_reader.read();assert len(owner_reader.classes)==1
  wanted={'type':'System.IndexOutOfRangeException','message':'Index was outside the bounds of the array.'} if caller>foreign else None
  assert fault(m['live_resume_exception'])==fault(m['resume_exception'])==wanted
  for stage,rank in [('initial',foreign),('after_load',caller),('live_resume',foreign),('final',caller)]:
   g=m[stage]['globals'];value=g['foreign'];assert value['script_type']==family+suffix(rank) and value['class_index']==0
   assert value['integers']==([7]+list(range(3,foreign+2)) if operation=='fields' and stage in ['live_resume','final'] else list(range(2,foreign+2)))
   if stage in ['live_resume','final']:
    assert g['stage']['value']==1 and g['after']['value']==int(wanted is None) and g['kind']['value']==family+suffix(rank)
    assert g['input']['reference_id']==value['reference_id']
    if operation in ['length','fields'] and wanted is None:assert g['result']['value']==2
    if operation=='index':assert g['result']['value']==4
    if operation=='set' and wanted is None:assert value['objects'][0]['items'][1]['value']==77
  stable={stage:{key:m[stage][key] for key in ['globals','arrays_heap_used','locals_heap_used','heap_used']} for stage in ['initial','after_load','live_resume','final']}
  if platform=='windows':base[name]=stable
  else:
   assert stable==base[name]
   for filename in ['source.lsl','original.yobj','snapshot.bin','foreign-source.lsl','foreign-original.yobj','foreign-snapshot.bin']:assert (folder/filename).read_bytes()==(root/'windows'/name/filename).read_bytes()
  # Fresh process invokes MigrateIn+ResumeEx BEFORE the harness reinjects another
  # foreign owner. Only continuation result scalars/faults are compared here;
  # post-resume foreign/input alias metadata is explicitly excluded.
  fresh_folder=root/(platform+'-fresh-import')/name;fresh=json.loads((fresh_folder/'metadata.json').read_text())
  assert fresh['imported_capture'] and (platform=='linux' or fresh['process_id']!=m['process_id']) and not fresh['suspended']
  assert fault(fresh['initial_exception'])==wanted
  for scalar in ['stage','after','result','kind','got']:assert fresh['initial']['globals'][scalar]==m['final']['globals'][scalar]
  cases.append({'name':name,'family':family,'callerRank':caller,'foreignRank':foreign,'classIndex':0,'fault':wanted,'foreignPhysicalDimensions':reader.classes[0]['instance_arrays'][3]['items'],'files':{f.name:sha(f) for f in folder.iterdir() if f.is_file()},'freshProcessFiles':{f.name:sha(f) for f in fresh_folder.iterdir() if f.is_file()}})
 proof['platforms'][platform]={'runtime':m['runtime'],'architecture':m['architecture'],'sourceCaptures':12,'foreignOwnerCaptures':12,'freshProcessImports':12,'cases':cases,'originalBackendSha256':hashes}
proof['findings']=['All sameindex0 casts accept foreign ranks independent of physical dimension lane count.','Static caller rank controls Length/Get/Set/Index/publiclen binding: rank1 onrank2 Length2,Get/Setflat; rank2 onrank1 Length/Get/Set IndexOutOfRange after cast.','Caller rank2 onforeignrank3 Index(1,1)=4; publiclen0 read2/write7 succeeds; C/F/O samefamily rankdifferences obey staticallybound layout.','Original MigrateIn binds logical descriptor to callerindex0 while retaining foreign physical dimensions/backing.','Freshprocess imports reproduce scalar result/faults before subsequent harness injection; full post-resume foreign alias graph intentionally notclaimed; Linux separate docker run processes both report PID1 in different namespaces.']
proof['boundaries']=['Twelve actual source callers and independently compiled/loaded owners perOS; explicit cross-instance backendPopObject injection, production codecache bypassed.','No arbitrary nonarray classes/interfaces/delegates or unsupported typematrix claim; no nativeparity claim.','No forcedGC or dangerous rawcyclic Size test.']
proof['passed']=True
(root/'verification.json').write_text(json.dumps(proof,indent=2)+'\n')
print('PASS24 caller captures+24 foreignowner captures+24 freshprocessimports; proof '+sha(root/'verification.json'))
