"""Actual original associative receiver/key/RHS timing and binary wire proof."""
from pathlib import Path
import hashlib,json,runpy
R=Path(__file__).resolve().parent
S=runpy.run_path(str(R/'wire_support.py'));Reader=S['Reader'];semantic=S['semantic'];defs=S['defs']
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
expected={
'global_store_rhs_rebind':(2,23,7,10,7,None),
'computed_store_rhs_rebind':(3,123,100,7,100,None),
'global_index_argument_rebind':(1,2,100,10,100,'x'),
'computed_index_argument_rebind':(2,21,100,10,100,'x'),
'global_read_key_rebind':(1,2,100,10,100,100),
'computed_read_key_rebind':(2,12,100,10,100,10)}
def resolve(stage,node):return defs(stage)[node['reference_id']] if node['type']=='associative_reference' else node
def scalar(stage,name):return stage['globals'][name].get('value')
report=dict(schemaVersion=1,passed=True,fullParityVerified=False,nativeParityVerified=False,scope='Six actual original associative global versus computed receiver key/RHS timing sources, production sleep captures/freshimports, independent11lane/tag14/framegraph bothOS',generatorSha256=sha(R/'Reference.cs'),generatorAssemblySha256=sha(R/'bin/Reference.dll'),decoderSha256=sha(R/'decode.py'),wireSupportSha256=sha(R/'wire_support.py'),verifierSha256=sha(Path(__file__)),platforms={},freshProcessImports={})
baseline={}
for platform in ['windows','linux']:
 rows=json.loads((R/platform/'metadata.json').read_text());assert len(rows)==6 and {d['name'] for d in rows}==set(expected);captures=[]
 for d in rows:
  n=d['name'];f=R/platform/n
  assert d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics']
  assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  for k in ['compile_exception','initial_exception','production_write_exception','binary_load_exception','queue_restore_exception','live_resume_exception','resume_exception']:assert d[k] is None,(n,k,d[k])
  for st in ['live_resume','final']:
   x=d[st];assert tuple(scalar(x,k) for k in ['calls','order','result','old_result','b_result','index_result'])==expected[n]
   assert scalar(x,'after')==1 and x['frames']==[]
   g=x['globals'];assert g['a']['reference_id']==g['b']['reference_id'] and g['a']['reference_id']!=g['old']['reference_id']
   for name,num in [('a',expected[n][2]),('b',expected[n][4]),('old',expected[n][3])]:
    arr=resolve(x,g[name]);assert arr['own_heap']==70 and len(arr['entries'])==1 and arr['entries'][0]['key']['value']=='x' and arr['entries'][0]['value']['value']==num
  parser=Reader((f/'snapshot.bin').read_bytes());snapshot=parser.read();refs=S['verify_wire']((f/'source.lsl').read_text(),d['initial'],snapshot)
  frames=d['initial']['frames'];assert len(frames)==2 and frames[0]['function']=='default state_entry'
  retained=n in ['computed_store_rhs_rebind','computed_read_key_rebind']
  assert sum(t=='OpenSim.Region.ScriptEngine.Yengine.XMR_Array' for t in frames[0]['slot_types'])==(1 if retained else 0)
  if retained:assert frames[0]['slot_values'][1]['reference_id']==d['initial']['globals']['old']['reference_id']
  if n=='computed_index_argument_rebind':assert scalar(d['initial'],'calls')==1 and scalar(d['initial'],'order')==2
  for st in ['initial','after_binary_load','after_load','live_resume','final']:
   x=d[st];assert x['heap_used']==x['arrays_heap_used']+x['locals_heap_used']
  for k,h in d['sha256'].items():
   if (f/k).is_file():assert sha(f/k)==h
  assert d['sha256']['generator_source']==report['generatorSha256'] and d['sha256']['generator_assembly']==report['generatorAssemblySha256']
  assert d['sha256']['original_yengine_assembly']==sha(R.parents[2]/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
  if platform=='windows':baseline[n]=d
  else:
   for st in ['initial','after_binary_load','after_load','live_resume','final']:assert semantic(d[st])==semantic(baseline[n][st]),(n,st)
   for fn in ['source.lsl','original.yobj','snapshot.bin']:assert (f/fn).read_bytes()==(R/'windows'/n/fn).read_bytes()
  captures.append(dict(name=n,sourceSha256=sha(f/'source.lsl'),objectSha256=sha(f/'original.yobj'),snapshotSha256=sha(f/'snapshot.bin'),metadataSha256=sha(f/'metadata.json'),finalObservation=list(expected[n]),frames=[dict(function=x['function'],callNo=x['call_no'],slots=x['slots'],slotTypes=x['slot_types']) for x in frames],independentReferences=refs))
 report['platforms'][platform]=dict(cases=captures,processId=rows[0]['process_id'],metadataSha256=sha(R/platform/'metadata.json'),originalBackendSha256={k:v for k,v in rows[0]['sha256'].items() if k.startswith('original_')})
for platform,folder in [('Windows','windows-fresh'),('Linux','linux-fresh')]:
 rows=json.loads((R/folder/'metadata.json').read_text());assert len(rows)==6
 for d in rows:
  assert d['accepted'] and d['imported_capture'] and not d['suspended'] and not d['migrated'] and d['initial_exception'] is None
  assert semantic(d['initial'])==semantic(baseline[d['name']]['final']) and d['process_id']!=baseline[d['name']]['process_id']
 report['freshProcessImports'][platform]=dict(cases=6,processId=rows[0]['process_id'],metadataSha256=sha(R/folder/'metadata.json'))
report['measuredBehavior']={'store':'Plain a[Key()]=Right rebind/Sleep reloadsa onpush: order23,newb7,old10. Computed Receiver()[Key()]=Right retainsoldarray:order123,old7,newb100.', 'read':'Plain a[RebindKeySleep] readsnew100; computedReceiver beforekey retainsoldarray andreads10,order12.', 'method':'Explicit Receiver().index(ArgRebindSleep) computesargumentfirst thenreceiver,order21. Noassociativereceivertemp neededwhileargpending.', 'captures':'Computedread/store parentframe hasoldXMR_Array reference; computedstore additionallykeyString; plainstore keyStringonly. Allopaque class references verified by sharedbinarytag14 reference table.'}
report['boundaries']=['Six scalarString-key sources perOS,12captures+12freshimports; no native/fullparity claim.','No nullreceiver/key/RHSfault ordering, mixedkeymutations, nestedtargetlocations, compound/update orallmember overload matrix claimed.']
out=R/'verification.json';text=json.dumps(report,indent=2)+'\n'
if out.exists():assert out.read_text()==text
else:out.write_text(text)
print('PASS12 actual captures +12 fresh imports full11lane/tag14/framewire SHA256 '+sha(out))
