"""Actual ORIGINAL interface key/string semantic delegate ABI evidence."""
from pathlib import Path
import json,hashlib
from decode import Reader
from object_metadata import HeaderReader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def fault(x):return None if x is None else {k:x[k] for k in ['type','message']}
def stable(x):return{k:x[k]for k in ['globals','heap_used','arrays_heap_used','locals_heap_used','frames','object_reference_pairs']}
accepted=['string_param_key_method_before_invoke','key_param_string_method_before_invoke','string_param_key_method_direct_capture','key_param_string_method_direct_capture','matched_key_parameter','matched_string_parameter'];rows=[];rejects=[]
for os in ['windows','linux']:
 for process in [os,os+'-fresh']:
  aggregate=json.loads((R/process/'metadata.json').read_text());assert len(aggregate)==8
  bad=[x for x in aggregate if not x['accepted']];assert len(bad)==2
  for d in bad:
   expected='return type mismatch, have string, expect key'if d['name']=='string_return_key_method'else'return type mismatch, have key, expect string'
   assert d['diagnostics']==[expected] and d['compile_exception'] is None
   rejects.append({'platform':process,'name':d['name'],'diagnostics':d['diagnostics'],'sourceSha256':sha(R/process/d['name']/'source.lsl'),'aggregateMetadataSha256':sha(R/process/'metadata.json')})
 for n in accepted:
  folder=R/os/n;d=json.loads((folder/'metadata.json').read_text());f=json.loads((R/(os+'-fresh')/n/'metadata.json').read_text());impl='key'if n.startswith('string_param_key')or n=='matched_key_parameter'else'string';interface='string'if n.startswith('string_param_key')or n=='matched_string_parameter'else'key';method='Box.Read('+impl+')';sig='integer('+impl+')'
  assert d['accepted'] and not d['diagnostics'] and d['suspended'] and d['migrated'] and f['imported_capture'] and not f['suspended']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  assert d['sha256']['generator_source']==sha(R/'Reference.cs') and d['sha256']['generator_assembly']==sha(R/'bin/Reference.dll') and d['sha256']['original_yengine_assembly']==sha(REPO/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  for k in ['initial_exception','binary_load_exception','queue_restore_exception','production_write_exception']:assert d[k] is None
  assert stable(d['initial'])==stable(d['after_load']) and stable(d['live_resume'])==stable(d['final'])==stable(f['initial'])
  for stage in ['initial','after_load','live_resume','final']:assert d[stage]['heap_used']==d[stage]['arrays_heap_used']==16 and d[stage]['locals_heap_used']==0
  parser=Reader((folder/'snapshot.bin').read_bytes());wire=parser.read();header=HeaderReader((folder/'original.yobj').read_bytes()).read();table=wire['globals'][10]['items'][0];delegate=table['items'][0]
  assert delegate['method']==method and delegate['signature']=='$anondel$'+sig
  types={x['name']:x for x in header['types']};assert types['Box']['interfaces']==[{'name':'Reader','bindings':[{'index':-1,'method':method,'signature':sig}]}]
  assert types['$anondel$'+sig]['argument_types']==[impl]
  assert types['$anondel$integer('+interface+')']['argument_types']==[interface]
  assert d['class_metadata'][0]['interface_methods']==[{'index':0,'methods':[method],'delegate_types':[sig]}]
  if n.endswith('before_invoke'):
   assert [x[0]for x in wire['frames']]==['default state_entry']
   expected={'type':'System.InvalidCastException','message':"Unable to cast object of type '"+sig+"' to type 'integer("+interface+")'."}
   assert fault(d['live_resume_exception'])==fault(d['resume_exception'])==fault(f['initial_exception'])==expected
   assert d['final']['globals']['after']['value']==d['final']['globals']['result']['value']==0
  else:
   assert [x[0]for x in wire['frames']]==['default state_entry',method]
   assert d['live_resume_exception'] is None and d['resume_exception'] is None and f['initial_exception'] is None
   assert d['final']['globals']['after']['value']==1 and d['final']['globals']['result']['value']==23
  counterpart=R/('linux'if os=='windows'else'windows')/n
  for file in ['snapshot.bin','original.yobj']:assert(folder/file).read_bytes()==(counterpart/file).read_bytes()
  rows.append({'platform':os,'name':n,'sourceSha256':sha(folder/'source.lsl'),'metadataSha256':sha(folder/'metadata.json'),'snapshotSha256':sha(folder/'snapshot.bin'),'objectSha256':sha(folder/'original.yobj'),'freshMetadataSha256':sha(R/(os+'-fresh')/n/'metadata.json'),'interfaceParameterType':interface,'implementingParameterType':impl,'qualifiedMethod':method,'bindingSignature':sig,'rawDelegateType':delegate['signature'],'qualifiedFrames':[x[0]for x in wire['frames']],'header':header,'snapshotTags':[{'offset':a,'tag':b}for a,b in parser.tags]})
proof={'scope':'Actual unchanged ORIGINAL .NET only; no native parity claim','captures':12,'freshImports':12,'compileRejections':8,'cases':rows,'compileFailures':rejects,'generatorSha256':sha(R/'Reference.cs'),'assemblySha256':sha(R/'bin/Reference.dll'),'decoderSha256':sha(R/'decode.py'),'verifierSha256':sha(R/'verify.py')}
(R/'verification.json').write_text(json.dumps(proof,indent=2)+'\n');print('Verified12 captures+12 fresh imports+8 exact return-type rejects; implementing key/string delegate identities retained')
