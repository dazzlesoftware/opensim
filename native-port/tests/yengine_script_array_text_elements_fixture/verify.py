"""Independent full-wire and observed semantics checks for original ranked members."""
from pathlib import Path
import json,hashlib,runpy
ROOT=Path(__file__).resolve().parent
S=runpy.run_path(str(ROOT/'wire_support.py'));Reader=S['Reader'];semantic=S['semantic'];defs=S['defs'];canonical=S['canonical']
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
def scalar(s,n):return s['globals'][n]['value']
def obj(s,n):
 x=s['globals'][n];return defs(s)[x['reference_id']] if x['type']=='script_class_reference' else x
def cells(s,n):
 x=obj(s,n)['objects'][0];x=defs(s)[x['reference_id']] if x['type']=='array_reference' else x
 return [v.get('value') for v in x['items']]
def pair(s,left,right):
 return next(x for x in s['object_reference_pairs'] if (x['left'],x['right'])==(left,right))
def validate(d):
 n=d['name'];assert d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics']
 for k in ('compile_exception','initial_exception','production_write_exception','binary_load_exception','queue_restore_exception'):assert d[k] is None,(n,k,d[k])
 assert obj(d['initial'],'a')['objects'][0]['element_type']==('System.Int32' if n=='string_wrong_backing' else 'System.Object')
 for stage in ('live_resume','final'):
  s=d[stage];err=d['live_resume_exception' if stage=='live_resume' else 'resume_exception']
  errors={'string_wrong_backing':('System.InvalidCastException',"Unable to cast object of type 'System.Int32[]' to type 'System.Object[]'."),'string_null_array2list':('System.NullReferenceException','null element 0'),'mixed_text_numeric_list':('System.ArrayTypeMismatchException','string[] vs key[]')}
  if n in errors:assert err and (err['type'],err['message'])==errors[n] and scalar(s,'after')==0;continue
  assert err is None and scalar(s,'after')==1,(n,err)
  if n=='string_defaults_box_alias':
   assert scalar(s,'result')=='equal0' and scalar(s,'empty')=='' and scalar(s,'missing') is None
   assert pair(s,'first','boxed')['same_reference'] and pair(s,'first','second')['object_equals']
   assert pair(s,'first','second')['same_reference']==(stage=='final')
  elif n in ('key_defaults_box','key_list_string_payload','key_sdk_list_cell'):assert scalar(s,'result')=='01234567-89ab-cdef-0123-456789abcdef'
  elif n=='string_list_copy':assert scalar(s,'result')==' ' and cells(s,'b')==['alpha',' ']
  elif n=='string_wrong_cell':assert scalar(s,'result')=='19' and cells(s,'a')==[19]
  else:raise AssertionError(n)
 if n=='mixed_text_numeric_list':
  for stage in ('initial','after_load','final'):
   state=d[stage];assert scalar(state,'left')=='19' and scalar(state,'right')=='2.5' and [x['value'] for x in state['globals']['output']['value']]==[19,2.5]
   assert [obj(state,k)['class_index'] for k in ('a','b','c')]==[0,1,2]
 if n=='string_defaults_box_alias':
  assert not pair(d['initial'],'first','second')['same_reference'] and pair(d['after_load'],'first','second')['same_reference']
  assert obj(d['initial'],'a')['arrays_heap_use']==4 and obj(d['after_load'],'a')['arrays_heap_use']==16
 if n=='string_list_copy':assert obj(d['initial'],'a')['arrays_heap_use']==4 and obj(d['after_load'],'a')['arrays_heap_use']==16 and obj(d['final'],'b')['arrays_heap_use']==4
 if n in ('key_defaults_box','key_sdk_list_cell'):assert obj(d['initial'],'a')['arrays_heap_use']==4 and obj(d['after_load'],'a')['arrays_heap_use']==76
 if n=='key_sdk_list_cell':assert d['initial']['globals']['input']['value'][0]['clr'].endswith('+LSLString') and d['initial']['globals']['boxed']['clr']=='System.String'
def main():
 report=dict(schemaVersion=1,passed=True,fullParityVerified=False,nativeParityVerified=False,scope='Unchanged original string[]/key[] source members and Object[] backing, production migration capture, fresh process original imports',generatorSha256=sha(ROOT/'Reference.cs'),generatorAssemblySha256=sha(ROOT/'bin/Release/net8.0/Reference.dll'),decoderSha256=sha(ROOT/'decode.py'),wireSupportSha256=sha(ROOT/'wire_support.py'),platforms={},freshProcessImports={})
 baseline={}
 for platform in ('windows','linux'):
  folder=ROOT/platform;rows=json.loads((folder/'metadata.json').read_text());assert len(rows)==9;cases=[]
  for row in rows:
   validate(row);case=folder/row['name']
   for f,h in row['sha256'].items():
    if (case/f).is_file():assert sha(case/f)==h
   parser=Reader((case/'snapshot.bin').read_bytes());snapshot=parser.read();refs=S['verify_wire']((case/'source.lsl').read_text(),row['initial'],snapshot)
   if platform=='windows':baseline[row['name']]=row
   else:
    for f in ('snapshot.bin','original.yobj'):assert (case/f).read_bytes()==(ROOT/'windows'/row['name']/f).read_bytes()
    for stage in ('initial','after_binary_load','after_load','live_resume','final'):assert semantic(row[stage])==semantic(baseline[row['name']][stage]),(row['name'],stage)
   cases.append(dict(name=row['name'],sourceSha256=sha(case/'source.lsl'),metadataSha256=sha(case/'metadata.json'),snapshotSha256=sha(case/'snapshot.bin'),originalObjectSha256=sha(case/'original.yobj'),afterLoadSha256=canonical(row['after_load']),finalSha256=canonical(row['final']),independentClassDefinitions=len(parser.classes),independentObservedReferences=refs))
  report['platforms'][platform]=dict(runtime=rows[0]['runtime'],architecture=rows[0]['architecture'],processId=rows[0]['process_id'],metadataSha256=sha(folder/'metadata.json'),cases=cases,originalBackendSha256={k:v for k,v in rows[0]['sha256'].items() if k.startswith('original_')})
 for platform,folder in [('Windows','windows-imported'),('Linux','linux-imported-windows')]:
  rows=json.loads((ROOT/folder/'metadata.json').read_text());assert len(rows)==9
  for row in rows:
   assert row['accepted'] and row['imported_capture'] and not row['suspended'] and not row['migrated'];assert semantic(row['initial'])==semantic(baseline[row['name']]['final'])
   err=row['initial_exception'];orig=baseline[row['name']]['resume_exception'];assert (err is None)==(orig is None)
   if orig:assert err['type']==orig['type'] and err['message']==orig['message']
  report['freshProcessImports'][platform]=dict(cases=9,processId=rows[0]['process_id'],metadataSha256=sha(ROOT/folder/'metadata.json'))
 report['measuredBehavior']={'backing':'string[] and key[] constructors allocate System.Object[] with null cells. Get default null differs initialized global emptyString.', 'Get':'Raw Int32 cell19 converts to string19; generated Get does NOT simply cast cell to System.String. Wrong public Int32[] backing casts to Object[] and faults.', 'boxing':'Source object assignments of string/key store raw System.String; source key inside List is SDK LSLString, not SDKkey. List2Array strips it to raw String.', 'conversion':'Array2List raw String becomes SDK LSLString; List2Array/copy preserve rawObject backing values. Null Array2List cell faults null element0.', 'heap':'Cell mutation leaves ownledger4; external restore string[null,empty,equal0] rebuilds16, keynull+UUID rebuilds76. Copy destination ownledger remains4 after text writes.', 'identity':'Equal runtime String globals first/second distinct live; first/boxed same. External migration merges equal String references.'}
 report['crossPlatformSnapshotsIdentical']=True;report['crossPlatformOriginalObjectsIdentical']=True
 report['boundaries']=['Nine bounded source cases per OS and nine fresh-process imports per OS; no native or full parity claim.','Case key_sdk_list_cell observes SDK LSLString source-list entry, NOT SDK key; no SDKkey raw-cell acceptance claim.','No raw String[] family introduced: all declared text-array backing is actual Object[]. No arbitrary ranks/bases or forced GC.']
 report['verifierSha256']=sha(Path(__file__));p=ROOT/'verification.json';assert not p.exists();p.write_text(json.dumps(report,indent=2,ensure_ascii=True)+'\n');print('PASS18 captures +18 fresh imports SHA256 '+sha(p))
if __name__=='__main__':main()
