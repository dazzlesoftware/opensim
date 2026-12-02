"""Bounded actual ORIGINAL interface value semantics; no native parity claim."""
from pathlib import Path
import json,hashlib
from decode import Reader
from object_metadata import HeaderReader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def stable(d):return {k:d[k] for k in ['globals','heap_used','heap_left','arrays_heap_used','locals_heap_used','object_reference_pairs','frames']}
def pair(d,a,b):
 p=next(x for x in d['object_reference_pairs'] if {x['left'],x['right']}=={a,b});return p['same_reference']
def fault(f):return None if f is None else {k:f[k] for k in ['type','message']}
def collect_nodes(v,seen=None):
 seen=set() if seen is None else seen
 if not isinstance(v,(dict,list)) or id(v) in seen:return []
 seen.add(id(v));out=[v] if isinstance(v,dict) else []
 for child in (v.values() if isinstance(v,dict) else v):out+=collect_nodes(child,seen)
 return out
accepted=[x['name'] for x in json.loads((R/'source-cases.json').read_text()) if x['name']!='interface_wrong_class']
rows=[];controls=[];wire_rows=[]
expected_faults={
'interface_null_to_class':('System.NullReferenceException','Object reference not set to an instance of an object.'),
'interface_object_to_class':('System.InvalidCastException',"Unable to cast object of type 'System.Delegate[]' to type 'OpenSim.Region.ScriptEngine.Yengine.XMRSDTypeClObj'."),
'interface_wrong_object':('System.InvalidCastException',"Unable to cast object of type 'System.Int32' to type 'OpenSim.Region.ScriptEngine.Yengine.XMRSDTypeClObj'."),
'interface_missing_object_mapping':('System.Collections.Generic.KeyNotFoundException',"The given key 'Reader' was not present in the dictionary.")}
heaps={'interface_repeated_object_roundtrip':40,'interface_distinct_tables':40,'interface_local_parameter_return':24,'interface_null_object_roundtrip':20,'interface_null_to_class':12,'interface_object_to_class':20,'interface_wrong_object':16,'interface_missing_object_mapping':12,'interface_post_restore_conversion':36}
for os in ['windows','linux']:
 for process in [os,os+'-fresh']:
  aggregate=json.loads((R/process/'metadata.json').read_text());assert len(aggregate)==11
  rejected=[x for x in aggregate if not x['accepted']];assert len(rejected)==1
  bad=rejected[0];assert bad['name']=='interface_wrong_class' and bad['diagnostics']==['illegal to cast from Reader to Other'] and bad['compile_exception'] is None
  controls.append({'platform':process,'name':bad['name'],'diagnostics':bad['diagnostics'],'sourceSha256':sha(R/process/bad['name']/'source.lsl'),'aggregateMetadataSha256':sha(R/process/'metadata.json')})
 for n in accepted:
  folder=R/os/n;d=json.loads((folder/'metadata.json').read_text());fresh=json.loads((R/(os+'-fresh')/n/'metadata.json').read_text())
  assert d['accepted'] and not d['diagnostics'] and d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  assert d['sha256']['generator_source']==sha(R/'Reference.cs') and d['sha256']['generator_assembly']==sha(R/'bin/Reference.dll') and d['sha256']['original_yengine_assembly']==sha(REPO/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  if n=='interface_null_class_conversion':
   for x in [d,fresh]:
    assert not x['suspended'] and not x['migrated'] and not x['imported_capture']
    assert fault(x['initial_exception'])=={'type':'System.NullReferenceException','message':'Object reference not set to an instance of an object.'}
    assert x['initial']['globals']['after']['value']==0
   rows.append({'platform':os,'name':n,'captured':False,'metadataSha256':sha(folder/'metadata.json'),'freshMetadataSha256':sha(R/(os+'-fresh')/n/'metadata.json')});continue
  assert d['suspended'] and d['migrated'] and not d['imported_capture'] and fresh['imported_capture'] and not fresh['suspended']
  for k in ['initial_exception','binary_load_exception','queue_restore_exception','production_write_exception']:assert d[k] is None,(n,k)
  assert stable(d['initial'])==stable(d['after_load'])
  assert stable(d['final'])==stable(fresh['initial'])
  if n in expected_faults:
   typ,msg=expected_faults[n];expected={'type':typ,'message':msg}
   assert fault(d['live_resume_exception'])==fault(d['resume_exception'])==fault(fresh['initial_exception'])==expected
   assert d['final']['globals']['after']['value']==0
  else:
   assert d['live_resume_exception'] is None and d['resume_exception'] is None and fresh['initial_exception'] is None
   assert d['final']['globals']['after']['value']==1
  if n!='interface_post_restore_conversion':assert stable(d['live_resume'])==stable(d['final'])
  for stage in ['initial','after_load','live_resume','final']:
   state=d[stage];assert state['heap_used']==state['arrays_heap_used']+state['locals_heap_used'] and state['locals_heap_used']==0
   assert state['heap_used']==heaps[n],(n,stage,state['heap_used'])
  parser=Reader((folder/'snapshot.bin').read_bytes());wire=parser.read();header=HeaderReader((folder/'original.yobj').read_bytes()).read()
  assert header['source_hash']==d['source_hash']
  assert (folder/'snapshot.bin').read_bytes()==(R/('linux' if os=='windows' else 'windows')/n/'snapshot.bin').read_bytes()
  nodes=collect_nodes(wire);delegates=[x for x in nodes if x.get('kind')=='delegate']
  for node in delegates:assert node['target']['kind']=='script_class'
  if n=='interface_repeated_object_roundtrip':
   for stage in ['initial','after_load','live_resume','final']:
    state=d[stage]
    for a,b in [('a','back'),('first','second'),('first','restored'),('first','boxed')]:assert pair(state,a,b)
   assert d['final']['globals']['result']['value']==28
   assert len(delegates)==1
  elif n=='interface_distinct_tables':
   assert len(delegates)==2 and delegates[0] is not delegates[1] and delegates[0]['target'] is delegates[1]['target']
   assert not pair(d['initial'],'reader','writer') and pair(d['initial'],'reader','again') and pair(d['initial'],'writer','boxed')
   assert d['final']['globals']['result']['value']==16
  elif n=='interface_local_parameter_return':
   assert [f[0] for f in wire['frames']]==['default state_entry','Echo(Reader)']
   slots=wire['frames'][1][2]['items'];assert slots[0] is slots[1] is wire['globals'][10]['items'][0]
   assert pair(d['final'],'alias','returned') and d['final']['globals']['result']['value']==7
  elif n=='interface_null_object_roundtrip':
   assert all(d['initial']['globals'][k]['type']=='null' for k in ['empty','casted','boxed'])
  elif n=='interface_post_restore_conversion':
   assert pair(d['live_resume'],'first','again') and pair(d['live_resume'],'first','throughObject')
   for state in [d['final'],fresh['initial']]:
    assert pair(state,'first','boxed') and not pair(state,'first','again') and not pair(state,'first','throughObject') and pair(state,'again','throughObject')
  wire_rows.append({'platform':os,'name':n,'snapshotTags':[{'offset':o,'tag':t} for o,t in parser.tags],'header':header,'qualifiedFrames':[f[0] for f in wire['frames']],'heapUsed':heaps[n],'rawDelegateCount':len(delegates)})
  rows.append({'platform':os,'name':n,'captured':True,'metadataSha256':sha(folder/'metadata.json'),'sourceSha256':sha(folder/'source.lsl'),'snapshotSha256':sha(folder/'snapshot.bin'),'objectSha256':sha(folder/'original.yobj'),'freshMetadataSha256':sha(R/(os+'-fresh')/n/'metadata.json')})
(R/'type-wire-observations.json').write_text(json.dumps(wire_rows,indent=2)+'\n')
proof={'scope':'Actual unchanged ORIGINAL .NET only; no native parity claim','captures':18,'freshImports':18,'normalFaultRuns':4,'compileRejections':4,'cases':rows,'compileFailures':controls,'generatorSha256':sha(R/'Reference.cs'),'assemblySha256':sha(R/'bin/Reference.dll'),'decoderSha256':sha(R/'decode.py'),'objectMetadataReaderSha256':sha(R/'object_metadata.py'),'verifierSha256':sha(R/'verify.py'),'typeWireObservationsSha256':sha(R/'type-wire-observations.json')}
(R/'verification.json').write_text(json.dumps(proof,indent=2)+'\n');print('Verified18 captures+18 fresh imports+4 normal faults+4 compile rejections')
