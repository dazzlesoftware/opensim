"""Actual ORIGINAL direct class virtual key/string alias dispatch."""
from pathlib import Path
import json,hashlib
from decode import Reader
from object_metadata import HeaderReader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def fault(x):return None if x is None else {k:x[k]for k in ['type','message']}
def stable(s):return{k:s[k]for k in ['globals','heap_used','arrays_heap_used','locals_heap_used','frames','object_reference_pairs']}
rows=[]
for os in ['windows','linux']:
 for base,derived in [('string','key'),('key','string'),('string','string'),('key','key')]:
  n='base_'+base+'_derived_'+derived;folder=R/os/n;d=json.loads((folder/'metadata.json').read_text());f=json.loads((R/(os+'-fresh')/n/'metadata.json').read_text())
  assert d['accepted'] and not d['diagnostics'] and d['suspended'] and d['migrated'] and f['imported_capture'] and not f['suspended']
  assert d['runtime']=='.NET 8.0.34'and d['architecture']=='X64'
  assert d['sha256']['generator_source']==sha(R/'Reference.cs') and d['sha256']['generator_assembly']==sha(R/'bin/Reference.dll') and d['sha256']['original_yengine_assembly']==sha(REPO/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  for key in ['initial_exception','production_write_exception','binary_load_exception','queue_restore_exception']:assert d[key]is None
  assert stable(d['initial'])==stable(d['after_load']) and stable(d['live_resume'])==stable(d['final'])==stable(f['initial'])
  before=d['initial']['globals'];after=d['final']['globals'];assert before['baseCalls']['value']==before['derivedCalls']['value']==0
  assert after['baseCalls']['value']==0
  if base!=derived:
   expected={'type':'System.InvalidCastException','message':"Unable to cast object of type 'integer("+derived+")' to type 'integer("+base+")'."}
   assert fault(d['live_resume_exception'])==fault(d['resume_exception'])==fault(f['initial_exception'])==expected
   assert after['derivedCalls']['value']==after['result']['value']==after['after']['value']==0
  else:
   assert d['live_resume_exception']is None and d['resume_exception']is None and f['initial_exception']is None
   assert after['derivedCalls']['value']==after['after']['value']==1 and after['result']['value']==23
  parser=Reader((folder/'snapshot.bin').read_bytes());wire=parser.read();header=HeaderReader((folder/'original.yobj').read_bytes()).read();assert [x[0]for x in wire['frames']]==['default state_entry'];types={t['name']:t for t in header['types']};assert types['Base']['bindings']==[{'index':0,'method':'Base.Read('+base+')','signature':'integer('+base+')'}] and types['Derived']['bindings']==[{'index':0,'method':'Derived.Read('+derived+')','signature':'integer('+derived+')'}]
  counterpart=R/('linux'if os=='windows'else'windows')/n
  for filename in ['snapshot.bin','original.yobj']:assert(folder/filename).read_bytes()==(counterpart/filename).read_bytes()
  rows.append({'platform':os,'name':n,'sourceSha256':sha(folder/'source.lsl'),'metadataSha256':sha(folder/'metadata.json'),'snapshotSha256':sha(folder/'snapshot.bin'),'objectSha256':sha(folder/'original.yobj'),'freshMetadataSha256':sha(R/(os+'-fresh')/n/'metadata.json'),'declaredSignature':'integer('+base+')','effectiveSignature':'integer('+derived+')','expectedFault':fault(d['resume_exception']),'header':header,'snapshotTags':[{'offset':a,'tag':b}for a,b in parser.tags]})
proof={'scope':'Actual unchanged ORIGINAL .NET only; no native parity claim','captures':8,'freshImports':8,'cases':rows,'generatorSha256':sha(R/'Reference.cs'),'assemblySha256':sha(R/'bin/Reference.dll'),'decoderSha256':sha(R/'decode.py'),'verifierSha256':sha(R/'verify.py')}
(R/'verification.json').write_text(json.dumps(proof,indent=2)+'\n');print('Verified8 real preInvoke captures+8 freshimports; direct virtual key/string cast faults before body, matched controls succeed')
