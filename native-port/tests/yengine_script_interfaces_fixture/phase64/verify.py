"""Actual ORIGINAL virtual interface alias ABI and welltyped returns."""
from pathlib import Path
import json,hashlib
from decode import Reader
from object_metadata import HeaderReader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def stable(x):return {k:x[k]for k in ['globals','heap_used','arrays_heap_used','locals_heap_used','frames','object_reference_pairs']}
rows=[];rejections=[]
for os in ['windows','linux']:
 for process in [os,os+'-fresh']:
  aggregate=json.loads((R/process/'metadata.json').read_text());assert len(aggregate)==6
  for d in aggregate:
   if d['accepted']:continue
   expected='return type mismatch, have string, expect key'if d['name']=='interface_string_class_key_return'else'return type mismatch, have key, expect string'
   assert d['diagnostics']==[expected] and d['compile_exception'] is None
   rejections.append({'platform':process,'name':d['name'],'diagnostics':d['diagnostics'],'sourceSha256':sha(R/process/d['name']/'source.lsl'),'aggregateMetadataSha256':sha(R/process/'metadata.json')})
 for n in ['virtual_string_to_key','virtual_key_to_string','healthy_key_return','healthy_string_return']:
  folder=R/os/n;d=json.loads((folder/'metadata.json').read_text());f=json.loads((R/(os+'-fresh')/n/'metadata.json').read_text())
  assert d['accepted'] and not d['diagnostics'] and d['suspended'] and d['migrated'] and f['imported_capture'] and not f['suspended']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  assert d['sha256']['generator_source']==sha(R/'Reference.cs') and d['sha256']['generator_assembly']==sha(R/'bin/Reference.dll') and d['sha256']['original_yengine_assembly']==sha(REPO/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  for obj in [d,f]:
   for key in ['initial_exception','live_resume_exception','resume_exception','binary_load_exception','queue_restore_exception','production_write_exception']:assert obj[key] is None
  assert stable(d['initial'])==stable(d['after_load']) and stable(d['live_resume'])==stable(d['final'])==stable(f['initial'])
  assert d['final']['globals']['after']['value']==1
  parser=Reader((folder/'snapshot.bin').read_bytes());wire=parser.read();header=HeaderReader((folder/'original.yobj').read_bytes()).read();delegate=wire['globals'][10]['items'][0]['items'][0];types={t['name']:t for t in header['types']}
  if n.startswith('virtual_'):
   iface='string'if n=='virtual_string_to_key'else'key';actual='key'if iface=='string'else'string';method='Derived.Read('+actual+')';dsig='integer('+iface+')'
   assert delegate['method']==method and delegate['signature']=='$anondel$'+dsig
   assert types['Derived']['bindings']==[{'index':0,'method':method,'signature':'integer('+actual+')'}]
   assert types['Derived']['interfaces']==[{'name':'Reader','bindings':[{'index':0,'method':'Base.Read('+iface+')','signature':dsig}]}]
   assert d['final']['globals']['result']['value']==23
  else:
   actual='key'if n=='healthy_key_return'else'string';method='Box.Read('+actual+')';dsig=actual+'('+actual+')'
   assert delegate['method']==method and delegate['signature']=='$anondel$'+dsig
   result=d['final']['globals']['result'];assert result['type']=='string' and result['clr']=='System.String' and result['value']=='11111111-2222-3333-4444-555555555555'
  assert [x[0]for x in wire['frames']]==['default state_entry',method]
  counterpart=R/('linux'if os=='windows'else'windows')/n
  for file in ['snapshot.bin','original.yobj']:assert(folder/file).read_bytes()==(counterpart/file).read_bytes()
  rows.append({'platform':os,'name':n,'sourceSha256':sha(folder/'source.lsl'),'metadataSha256':sha(folder/'metadata.json'),'snapshotSha256':sha(folder/'snapshot.bin'),'objectSha256':sha(folder/'original.yobj'),'freshMetadataSha256':sha(R/(os+'-fresh')/n/'metadata.json'),'actualQualifiedMethod':method,'rawDelegateType':delegate['signature'],'delegateSignature':dsig,'header':header,'qualifiedFrames':[x[0]for x in wire['frames']],'snapshotTags':[{'offset':a,'tag':b}for a,b in parser.tags]})
assert len(rejections)==8
proof={'scope':'Actual unchanged ORIGINAL .NET only; no native parity claim','captures':8,'freshImports':8,'compileRejections':8,'cases':rows,'compileFailures':rejections,'generatorSha256':sha(R/'Reference.cs'),'assemblySha256':sha(R/'bin/Reference.dll'),'decoderSha256':sha(R/'decode.py'),'verifierSha256':sha(R/'verify.py')}
(R/'verification.json').write_text(json.dumps(proof,indent=2)+'\n');print('Verified8 captures+8 fresh imports+8 welltyped-return rejection controls; virtual actual method and delegate ABI independently retained')
