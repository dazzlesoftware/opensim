"""Actual ORIGINAL duplicate interface slots/casts/arrays; no native parity claim."""
from pathlib import Path
import json,hashlib
from decode import Reader
from object_metadata import HeaderReader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def clean(x,omit_heap=False):
 if isinstance(x,dict):return {k:clean(v,omit_heap) for k,v in x.items() if k!='stack' and not (omit_heap and k=='arrays_heap_use')}
 if isinstance(x,list):return [clean(v,omit_heap) for v in x]
 return x
def stable(d):return {k:d[k] for k in ['globals','heap_used','heap_left','arrays_heap_used','locals_heap_used','object_reference_pairs','frames']}
def cache(d,name='a'):return next(x for x in d['cached_interfaces'] if x['global']==name)
def same(d,a,b):return next(p for p in d['object_reference_pairs'] if {p['left'],p['right']}=={a,b})['same_reference']
def g(d,n):return d['globals'][n]['value']
accepted=['duplicate_virtual','duplicate_nonvirtual','boxed_cross_interface','boxed_interface_to_class','object_array_interface_values'];rows=[];controls=[];wire_rows=[]
for os in ['windows','linux']:
 for process in [os,os+'-fresh']:
  aggregate=json.loads((R/process/'metadata.json').read_text());assert len(aggregate)==6
  bad=[x for x in aggregate if not x['accepted']];assert len(bad)==1 and bad[0]['name']=='direct_cross_interface' and bad[0]['diagnostics']==['illegal to cast from Reader to Writer'] and bad[0]['compile_exception'] is None
  controls.append({'platform':process,'name':bad[0]['name'],'diagnostics':bad[0]['diagnostics'],'sourceSha256':sha(R/process/bad[0]['name']/'source.lsl'),'aggregateMetadataSha256':sha(R/process/'metadata.json')})
 for n in accepted:
  folder=R/os/n;d=json.loads((folder/'metadata.json').read_text());fresh=json.loads((R/(os+'-fresh')/n/'metadata.json').read_text())
  assert d['accepted'] and not d['diagnostics'] and d['suspended'] and d['migrated'] and fresh['imported_capture'] and not fresh['suspended']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  assert d['sha256']['generator_source']==sha(R/'Reference.cs') and d['sha256']['generator_assembly']==sha(R/'bin/Reference.dll') and d['sha256']['original_yengine_assembly']==sha(REPO/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  for k in ['initial_exception','binary_load_exception','queue_restore_exception','production_write_exception']:assert d[k] is None
  if n!='duplicate_virtual':assert clean(stable(d['initial']),True)==clean(stable(d['after_load']),True)
  assert stable(d['final'])==stable(fresh['initial'])
  for stage in ['initial','after_load','live_resume','final']:
   s=d[stage];assert s['heap_used']==s['arrays_heap_used']+s['locals_heap_used'] and s['locals_heap_used']==0
   if n.startswith('duplicate_'):assert s['heap_used']==56
   elif n=='boxed_cross_interface':assert s['heap_used']==40
   elif n=='boxed_interface_to_class':assert s['heap_used']==20
   else:assert s['heap_used']==(32 if stage in ['initial','after_load'] else 40)
  if n.startswith('duplicate_'):
   method0='Derived.Read()' if n=='duplicate_virtual' else 'Base.Read()'
   assert [(t['methods'],t['aliases']) for t in cache(d['initial'])['tables']]==[([method0],['fromBase']),(['Derived.Read()'],['fromDerived','fromObject'])]
   assert [t['aliases'] for t in cache(d['after_load'])['tables']]==[[],[]]
   assert [t['aliases'] for t in cache(d['live_resume'])['tables']]==[['fromBase','againBase'],['fromDerived','fromObject','againDerived','againObject']]
   assert [t['aliases'] for t in cache(d['final'])['tables']]==[['againBase'],['againDerived','againObject']]
   assert g(d['final'],'result')==(222 if n=='duplicate_virtual' else 122)
   assert not same(d['initial'],'fromBase','fromDerived') and same(d['initial'],'fromDerived','fromObject')
   assert not same(d['final'],'fromBase','againBase') and not same(d['final'],'fromDerived','againDerived')
   assert same(d['final'],'againDerived','againObject')
   assert not same(d['initial'],'fromBase[0]','fromDerived[0]')
   assert same(d['after_load'],'fromBase[0]','fromDerived[0]')==(n=='duplicate_virtual')
   assert same(d['final'],'fromBase[0]','fromDerived[0]')==(n=='duplicate_virtual')
   assert not same(d['live_resume'],'fromBase[0]','fromDerived[0]')
  elif n=='boxed_cross_interface':
   assert g(d['final'],'result')==4 and same(d['live_resume'],'writer','again') and not same(d['final'],'writer','again')
   assert cache(d['final'])['tables'][1]['aliases']==['again']
  elif n=='boxed_interface_to_class':
   expected={'type':'System.InvalidCastException','message':"Unable to cast object of type 'System.Delegate[]' to type 'OpenSim.Region.ScriptEngine.Yengine.XMRSDTypeClObj'."}
   assert clean(d['live_resume_exception'])==clean(d['resume_exception'])==clean(fresh['initial_exception'])==expected
   assert g(d['final'],'after')==0
  else:
   assert g(d['final'],'result')==3 and same(d['final'],'reader','extracted') and not same(d['final'],'reader','converted') and same(d['live_resume'],'reader','converted')
   assert cache(d['initial'],'cells')['own_heap']==cache(d['live_resume'],'cells')['own_heap']==4
   assert cache(d['after_load'],'cells')['own_heap']==cache(d['final'],'cells')['own_heap']==20
  if n!='boxed_interface_to_class':assert d['live_resume_exception'] is None and d['resume_exception'] is None and fresh['initial_exception'] is None and g(d['final'],'after')==1
  parser=Reader((folder/'snapshot.bin').read_bytes());wire=parser.read();header=HeaderReader((folder/'original.yobj').read_bytes()).read();assert header['source_hash']==d['source_hash']
  counterpart=R/('linux' if os=='windows' else 'windows')/n
  for filename in ['snapshot.bin','original.yobj']:assert (folder/filename).read_bytes()==(counterpart/filename).read_bytes()
  if n.startswith('duplicate_'):
   types={t['name']:t for t in header['types']};interfaces=types['Derived']['interfaces'];assert len(interfaces)==2 and [i['name'] for i in interfaces]==['Reader','Reader']
   assert [i['bindings'][0]['index'] for i in interfaces]==([0,0] if n=='duplicate_virtual' else [-1,-1])
   assert [i['bindings'][0]['method'] for i in interfaces]==['Base.Read()','Derived.Read()']
   raw_tables=wire['globals'][10]['items'];assert raw_tables[0] is not raw_tables[1] and raw_tables[1] is raw_tables[2]
   assert (raw_tables[0]['items'][0] is raw_tables[1]['items'][0])==(n=='duplicate_virtual')
  if n=='object_array_interface_values':
   classes=wire['globals'][9]['items'];cells=next(x for x in classes if x['instance_arrays'][3]['items']==[2]);items=cells['instance_arrays'][5]['items'][0]['items'];assert len(items)==2 and items[0] is items[1] and items[0]['element_type']=='de'
  wire_rows.append({'platform':os,'name':n,'header':header,'snapshotTags':[{'offset':a,'tag':b} for a,b in parser.tags],'qualifiedFrames':[f[0] for f in wire['frames']]})
  rows.append({'platform':os,'name':n,'sourceSha256':sha(folder/'source.lsl'),'metadataSha256':sha(folder/'metadata.json'),'snapshotSha256':sha(folder/'snapshot.bin'),'objectSha256':sha(folder/'original.yobj'),'freshMetadataSha256':sha(R/(os+'-fresh')/n/'metadata.json'),'cacheStages':{s:clean(d[s]['cached_interfaces']) for s in ['initial','after_load','live_resume','final']}})
(R/'type-wire-observations.json').write_text(json.dumps(wire_rows,indent=2)+'\n')
proof={'scope':'Actual unchanged ORIGINAL .NET only; no native parity claim','captures':10,'freshImports':10,'compileRejections':4,'cases':rows,'compileFailures':controls,'generatorSha256':sha(R/'Reference.cs'),'assemblySha256':sha(R/'bin/Reference.dll'),'decoderSha256':sha(R/'decode.py'),'objectMetadataReaderSha256':sha(R/'object_metadata.py'),'verifierSha256':sha(R/'verify.py'),'typeWireObservationsSha256':sha(R/'type-wire-observations.json')}
(R/'verification.json').write_text(json.dumps(proof,indent=2)+'\n');print('Verified10 original captures+10 fresh imports+4 exact compile rejections')
