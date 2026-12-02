"""Verify bounded ORIGINAL observations, not native parity."""
from pathlib import Path
import json,hashlib
R=Path(__file__).resolve().parent
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def stable(d):return {k:d[k] for k in ['globals','heap_used','heap_left','arrays_heap_used','locals_heap_used','object_reference_pairs','frames']}
def g(d,n):return d['globals'][n]['value']
rows=[]
for os in ['windows','linux']:
 aggregate=json.loads((R/os/'metadata.json').read_text());assert len(aggregate)==6
 for bad in aggregate[-2:]:assert not bad['accepted'] and bad['diagnostics']==['illegal to cast from integer to Leaf'] and bad['compile_exception'] is None
 for n in [x['name'] for x in aggregate[:4]]:
  d=json.loads((R/os/n/'metadata.json').read_text());f=json.loads((R/(os+'-fresh')/n/'metadata.json').read_text())
  assert d['accepted'] and not d['diagnostics'] and d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
  assert d['sha256']['generator_source']==sha(R/'Reference.cs') and d['sha256']['generator_assembly']==sha(R/'bin/Reference.dll')
  for k in ['initial_exception','live_resume_exception','resume_exception','binary_load_exception','queue_restore_exception','production_write_exception']:assert d[k] is None,(n,k)
  if n=='derived_string_conversion_hides_base':
   assert not d['suspended'] and g(d['final'],'before')==20 and g(d['final'],'result')==20 and g(d['final'],'after')==1
   assert not f['imported_capture'] # No snapshot exists: separate fresh compilation/run only.
  else:
   assert d['suspended'] and d['migrated'] and f['imported_capture']
   if os=='windows':assert f['process_id']!=d['process_id'] # Docker runs each use PID1 in independent namespaces.
   assert stable(f['initial'])==stable(d['final'])
   assert (R/os/n/'snapshot.bin').read_bytes()==(R/('linux' if os=='windows' else 'windows')/n/'snapshot.bin').read_bytes()
  if n=='sibling_layout':
   assert [c['instance_sizes']['iasIntegers'] for c in d['class_metadata']]==[4,4,4]
   assert [d['initial']['globals'][k]['integers'] for k in ['root','a','b']]==[[1,0,0,0],[1,2,0,0],[1,0,3,4]]
   assert g(d['final'],'result')==12 and g(d['final'],'after')==1
  elif n=='forward_derived_layout':
   assert [c['name'] for c in d['class_metadata']]==['Derived','Base']
   assert [c['instance_sizes']['iasIntegers'] for c in d['class_metadata']]==[2,2]
   assert d['initial']['globals']['root']['integers']==[3,0] and d['initial']['globals']['a']['integers']==[3,4]
   assert g(d['final'],'result')==10
  elif n=='derived_string_sleep_hides_base':
   assert [x['function'] for x in d['initial']['frames']]==['default state_entry','Derived.Pick(string)']
   assert g(d['final'],'before')==20 and g(d['final'],'after')==0
   assert g(f['final'],'result')==20 and g(f['final'],'after')==1
  rows.append({'platform':os,'name':n,'metadataSha256':sha(R/os/n/'metadata.json'),'freshMetadataSha256':sha(R/(os+'-fresh')/n/'metadata.json')})
proof={'scope':'Actual unchanged original .NET only; no native parity claim','captures':6,'freshImports':6,'normalRunsWithoutCapture':4,'compileRejections':8,'observations':rows,'generatorSha256':sha(R/'Reference.cs'),'assemblySha256':sha(R/'bin/Reference.dll')}
(R/'verification.json').write_text(json.dumps(proof,indent=2)+'\n')
print('Verified 6 real captures +6 fresh imports, 4 uncaptured normal runs,8 compile rejections')
