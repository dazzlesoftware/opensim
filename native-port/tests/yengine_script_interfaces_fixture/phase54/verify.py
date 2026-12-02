"""Actual original abstract/interface evidence, no native parity claim."""
from pathlib import Path
import json,hashlib
from decode import Reader
from object_metadata import HeaderReader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def stable(d):return {k:d[k] for k in ['globals','heap_used','heap_left','arrays_heap_used','locals_heap_used','object_reference_pairs','frames']}
accepted=['interface_explicit','abstract_method_override','interface_virtual_direct']
rejects={
'public_interface_keyword':'looking for var name, type, state or default, script-defined type declaration',
'interface_implicit':'does not implement Reader.Read()',
'abstract_class_keyword':'looking for var name, type, state or default, script-defined type declaration',
'abstract_instantiation':'no member $new() in Base',
'missing_interface_method':'does not implement Reader.Read()',
'override_nonvirtual':'Derived.Read() overshadows non-virtual Base but is not marked new',
'abstract_missing_override':'Derived.Read() overshadows abstract Base but is not marked abstract, new or override',
'interface_virtual_override':'illegal to cast from Derived to Reader'}
rows=[];failures=[];metadata=[]
for os in ['windows','linux']:
 for process in [os,os+'-fresh']:
  aggregate=json.loads((R/process/'metadata.json').read_text());assert len(aggregate)==11
  for d in aggregate:
   n=d['name']
   if n in rejects:
    assert not d['accepted'] and d['diagnostics']==[rejects[n]] and d['compile_exception'] is None
    failures.append({'platform':process,'name':n,'diagnostics':d['diagnostics'],'sourceSha256':sha(R/process/n/'source.lsl'),'aggregateMetadataSha256':sha(R/process/'metadata.json')})
 for n in accepted:
  folder=R/os/n;d=json.loads((folder/'metadata.json').read_text());fresh=json.loads((R/(os+'-fresh')/n/'metadata.json').read_text())
  assert d['accepted'] and not d['diagnostics'] and d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  assert d['sha256']['generator_source']==sha(R/'Reference.cs') and d['sha256']['generator_assembly']==sha(R/'bin/Reference.dll')
  assert d['sha256']['original_yengine_assembly']==sha(REPO/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  assert d['suspended'] and d['migrated'] and not d['imported_capture']
  assert fresh['imported_capture'] and not fresh['suspended'] and not fresh['migrated']
  for obj in [d,fresh]:
   for k in ['initial_exception','live_resume_exception','resume_exception','binary_load_exception','queue_restore_exception','production_write_exception']:assert obj[k] is None,(os,n,k,obj[k])
  assert stable(d['initial'])==stable(d['after_load'])
  assert stable(d['final'])==stable(d['live_resume'])==stable(fresh['initial'])==stable(fresh['final'])
  expected_result={'interface_explicit':15,'abstract_method_override':14,'interface_virtual_direct':28}[n]
  assert d['final']['globals']['result']['value']==expected_result and d['final']['globals']['after']['value']==1
  for stage in ['initial','after_load','live_resume','final']:
   state=d[stage];assert state['heap_used']==state['arrays_heap_used']+state['locals_heap_used']
  parser=Reader((folder/'snapshot.bin').read_bytes());wire=parser.read();header=HeaderReader((folder/'original.yobj').read_bytes()).read()
  assert header['source_hash']==d['source_hash']
  expected_method='Derived.Read()' if n=='abstract_method_override' else 'Box.Read()'
  assert [f[0] for f in wire['frames']]==['default state_entry',expected_method]
  assert (folder/'snapshot.bin').read_bytes()==(R/('linux' if os=='windows' else 'windows')/n/'snapshot.bin').read_bytes()
  assert (folder/'original.yobj').read_bytes()==(R/('linux' if os=='windows' else 'windows')/n/'original.yobj').read_bytes()
  if n=='abstract_method_override':
   assert not d['interface_metadata']
   classes={x['name']:x for x in d['class_metadata']};assert classes['Base']['virtual_methods']==classes['Derived']['virtual_methods']==1
   assert classes['Base']['bindings']==[{'index':0,'method':None}] and classes['Derived']['bindings']==[{'index':0,'method':'Derived.Read()'}]
   assert wire['globals'][9]['items'][0] is wire['globals'][9]['items'][1]
  else:
   interface=d['interface_metadata'];assert interface==[{'name':'Reader','index':0,'implements':[],'system_type':'System.Delegate[]'}]
   alias=wire['globals'][10];assert alias['element_type']=='de[]' and len(alias['items'])==1
   table=alias['items'][0];assert table['element_type']=='de' and len(table['items'])==1
   delegate=table['items'][0];assert delegate['kind']=='delegate' and delegate['method']=='Box.Read()' and delegate['signature']=='$anondel$integer()'
   assert delegate['target'] is wire['globals'][9]['items'][0]
   assert 18 in [tag for _,tag in parser.tags]
   typ=next(x for x in header['types'] if x['name']=='Box');assert typ['interfaces']==[{'name':'Reader','bindings':[{'index':-1 if n=='interface_explicit' else 0,'method':'Box.Read()','signature':'integer()'}]}]
  detail={'platform':os,'name':n,'header':header,'snapshotTags':[{'offset':o,'tag':t} for o,t in parser.tags],'qualifiedFrames':[f[0] for f in wire['frames']]}
  metadata.append(detail)
  rows.append({'platform':os,'name':n,'sourceSha256':sha(folder/'source.lsl'),'metadataSha256':sha(folder/'metadata.json'),'snapshotSha256':sha(folder/'snapshot.bin'),'objectSha256':sha(folder/'original.yobj'),'freshMetadataSha256':sha(R/(os+'-fresh')/n/'metadata.json')})
(R/'type-wire-observations.json').write_text(json.dumps(metadata,indent=2)+'\n')
proof={'scope':'Actual unchanged ORIGINAL .NET only, no native parity claim','acceptedSourceCases':3,'captures':6,'freshImports':6,'compileRejections':32,'cases':rows,'compileFailures':failures,'generatorSha256':sha(R/'Reference.cs'),'assemblySha256':sha(R/'bin/Reference.dll'),'decoderSha256':sha(R/'decode.py'),'objectMetadataReaderSha256':sha(R/'object_metadata.py'),'verifierSha256':sha(R/'verify.py'),'typeWireObservationsSha256':sha(R/'type-wire-observations.json')}
(R/'verification.json').write_text(json.dumps(proof,indent=2)+'\n');print('Verified6 original captures+6 fresh imports+32 compile rejections; full raw wire/tag/type tables')
