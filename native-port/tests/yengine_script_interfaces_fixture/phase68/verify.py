from pathlib import Path
import json,hashlib
from decode import Reader
from method_records import records
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def stable(s):return {k:s[k]for k in ['globals','heap_used','heap_left','arrays_heap_used','locals_heap_used','frames','object_reference_pairs']}
def scalar(s,k):return s['globals'][k]['value']
lanes=['iarArrays','iarChars','iarFloats','iarIntegers','iarLists','iarObjects','iarRotations','iarStrings','iarVectors','iarSDTClObjs','iarSDTIntfObjs']
codes=['xa','ch','do','in','li','ob','ro','st','ve','sc','de[]']
def graph(w,stage,header):
 mapped={};reverse={}
 def value(raw,e):
  k=e['type']
  if k=='integer':assert type(raw)==int and raw==e['value'];return
  if k=='unsupported':assert raw=={'kind':'instance'};return
  if k=='null':assert raw is None;return
  assert k in ['script_class','script_class_reference','clr_array','array_reference','delegate','delegate_reference'],k
  assert isinstance(raw,dict)
  key=e['reference_id'];assert key>0
  if key in mapped:assert mapped[key]is raw
  else:mapped[key]=raw
  if id(raw)in reverse:assert reverse[id(raw)]==key
  else:reverse[id(raw)]=key
  if k.endswith('_reference'):return
  if k=='script_class':
   assert raw['kind']=='script_class' and raw['class_index']==e['class_index']
   for i,n in enumerate(lanes):
    a=raw['instance_arrays'][i];items=e['instance_fields'][n]
    if a is None:assert not items;continue
    assert a['element_type']==codes[i] and len(a['items'])==len(items)
    for x,y in zip(a['items'],items):value(x,y)
  elif k=='clr_array':
   assert raw['kind']=='array' and raw['element_type']=={'System.Delegate':'de','System.Int32':'in','System.Object':'ob'}[e['element_type']]
   assert len(raw['items'])==e['length']==len(e['items'])
   for a,b in zip(raw['items'],e['items']):value(a,b)
  else:
   assert raw['kind']=='delegate' and raw['method']==e['method'] and raw['signature']=='$anondel$'+e['delegate_type'];value(raw['target'],e['target'])
 for g in header['globals']:value(w['globals'][lanes.index(g['type'])]['items'][g['index']],stage['globals'][g['name']])
 assert len(header['globals'])==len(stage['globals'])
 for i,n in enumerate(lanes):assert len(w['globals'][i]['items'])==sum(g['type']==n for g in header['globals'])
 assert len(w['frames'])==len(stage['frames'])
 for (n,c,slots),frame in zip(w['frames'],stage['frames']):
  assert n==frame['function'] and c==frame['call_no'] and len(slots['items'])==frame['slots']==len(frame['slot_values'])
  for a,b in zip(slots['items'],frame['slot_values']):value(a,b)
 return len(mapped)
cases=json.loads((R/'source-cases.json').read_text());assert len(cases)==4
rows=[];base={}
for os in ['windows','linux','windows-fresh','linux-fresh']:
 for case in cases:
  n=case['name'];f=R/os/n;d=json.loads((f/'metadata.json').read_text());assert d['accepted'] and not d['diagnostics'] and d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  assert (f/'source.lsl').read_text()==case['source']
  assert d['sha256']['generator_source']==sha(R/'Reference.cs') and d['sha256']['generator_assembly']==sha(R/'bin/Reference.dll') and d['sha256']['original_yengine_assembly']==sha(REPO/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  for k in ['initial_exception','live_resume_exception','resume_exception','binary_load_exception','queue_restore_exception','production_write_exception']:assert d[k]is None,(os,n,k)
  if os.endswith('-fresh'):
   old=base[os.split('-')[0],n];assert d['imported_capture'] and not d['suspended'] and not d['migrated'];assert stable(d['initial'])==stable(old['final']);assert d['class_metadata']==old['class_metadata']
   if os.startswith('windows'):assert d['process_id']!=old['process_id']
   else:assert (R/'linux-capture-container.id').read_text()!=(R/'linux-fresh-container.id').read_text()
   rows.append({'platform':os,'name':n,'freshProcess':True,'metadataSha256':sha(f/'metadata.json')});continue
  assert d['suspended'] and d['migrated'] and not d['imported_capture'];initial=d['initial'];final=d['final'];arg=n=='variable_argument';computed=n=='computed_receiver'
  assert scalar(initial,'after')==scalar(initial,'result')==0 and scalar(final,'after')==1 and scalar(final,'result')==(9 if arg else 7)
  assert initial['globals']['a']['integers']==([7]if arg else[5]) and final['globals']['a']['integers']==([9]if arg else[7])
  for stage in ['initial','after_load','live_resume','final']:
   x=d[stage];assert scalar(x,'bodyCalls')==1 and scalar(x,'receivers')==int(computed) and scalar(x,'trace')==(8 if computed else 0);assert x['heap_used']==x['arrays_heap_used']+x['locals_heap_used'] and x['locals_heap_used']==0
  assert stable(d['final'])==stable(d['live_resume'])
  expected=['default state_entry']+(['Echo()']if n=='local_receiver' else[])+['Box.Read(integer)'if arg else'Box.Read()'];assert [x['function']for x in initial['frames']]==expected
  reader=Reader((f/'snapshot.bin').read_bytes());w=reader.read();obj=records((f/'original.yobj').read_bytes());refs=graph(w,initial,obj['header']);(f/'decoded-object.json').write_text(json.dumps(obj,indent=2)+'\n')
  invocations=[]
  for method,m in obj['methods'].items():
   recs=m['records']
   for i,r in enumerate(recs):
    if r.get('strings',[None])[0]=='Invoke':
     label=max(j for j in range(i)if recs[j]['kind']==6);invocations.append({'method':method,'resumeLabel':recs[label],'producer':recs[label+1:i+1],'precedingRecords':recs[max(0,label-14):label]})
  assert len(invocations)==1
  if os=='linux':
   old=base['windows',n]
   for stage in ['initial','after_load','live_resume','final']:assert stable(d[stage])==stable(old[stage])
   for file in ['source.lsl','original.yobj','snapshot.bin']:assert (f/file).read_bytes()==(R/'windows'/n/file).read_bytes()
  base[os,n]=d;rows.append({'platform':os,'name':n,'freshProcess':False,'sourceSha256':sha(f/'source.lsl'),'metadataSha256':sha(f/'metadata.json'),'objectSha256':sha(f/'original.yobj'),'snapshotSha256':sha(f/'snapshot.bin'),'qualifiedFrames':expected,'wireGraphReferences':refs,'decodedObjectSha256':sha(f/'decoded-object.json'),'invokeProducers':invocations,'heap':initial['heap_used']})
proof={'passed':True,'nativeParityVerified':False,'fullParityVerified':False,'sourceCases':4,'sourceCaptures':8,'freshProcessImports':8,'cases':rows,'generatorSha256':sha(R/'Reference.cs'),'generatorAssemblySha256':sha(R/'bin/Reference.dll'),'verifierSha256':sha(R/'verify.py'),'decoderSha256':sha(R/'decode.py'),'objectRecordsDecoderSha256':sha(R/'method_records.py'),'originalBackendSha256':sha(REPO/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')}
(R/'verification.json').write_text(json.dumps(proof,indent=2)+'\n');print('PASS8 actual ORIGINAL captures+8 fresh imports; '+sha(R/'verification.json'))
