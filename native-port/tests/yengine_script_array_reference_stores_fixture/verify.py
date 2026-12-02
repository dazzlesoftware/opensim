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
def items(stage):
 value=obj(stage,'a')['instance_fields']['iarObjects'][0]
 if value['type']=='array_reference':value=defs(stage)[value['reference_id']]
 return value['items']
def validate(d):
 n=d['name'];assert d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics']
 for k in ('compile_exception','initial_exception','production_write_exception','binary_load_exception','queue_restore_exception'):assert d[k] is None,(n,k,d[k])
 for stage in ('live_resume','final'):
  state=d[stage];err=d['live_resume_exception' if stage=='live_resume' else 'resume_exception']
  if '_variable_' in n:
   assert err and err['type']=='System.NullReferenceException' and err['message']=='null element 0' and scalar(state,'after')==0
   assert state['globals']['missing']['type']==state['globals']['result']['type']=='null' and all(x['type']=='null' for x in items(state))
  elif n=='list_null_compound':assert err and err['type']=='System.NullReferenceException' and err['message']=='Object reference not set to an instance of an object.' and scalar(state,'after')==0 and items(state)[0]['type']=='null'
  else:
   assert err is None and scalar(state,'after')==1
   if n=='string_compound_alias':assert scalar(state,'prior')=='A' and scalar(state,'result')=='AB' and items(state)[0]['value']=='AB'
   elif n=='string_null_compound':assert scalar(state,'result')=='x' and items(state)[0]['value']=='x'
   elif n=='list_compound_alias':assert [x['value'] for x in scalar(state,'prior')]==[1] and [x['value'] for x in scalar(state,'result')]==[1,2] and [x['value'] for x in items(state)[0]['value']]==[1,2]
   else:raise AssertionError(n)
  expected_own=6 if stage=='final' and n=='string_compound_alias' else 16 if stage=='final' and n=='list_compound_alias' else 4
  assert obj(state,'a')['arrays_heap_use']==expected_own
def main():
 report=dict(schemaVersion=1,passed=True,fullParityVerified=False,nativeParityVerified=False,scope='Unchanged original generated string/key/List arrays: typednull variable stores and String/List compound element assignment, production migration capture, fresh process original imports',generatorSha256=sha(ROOT/'Reference.cs'),generatorAssemblySha256=sha(ROOT/'bin/Release/net8.0/Reference.dll'),decoderSha256=sha(ROOT/'decode.py'),wireSupportSha256=sha(ROOT/'wire_support.py'),platforms={},freshProcessImports={})
 baseline={}
 for platform in ('windows','linux'):
  folder=ROOT/platform;rows=json.loads((folder/'metadata.json').read_text());assert len(rows)==8;cases=[]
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
  rows=json.loads((ROOT/folder/'metadata.json').read_text());assert len(rows)==8
  for row in rows:
   assert row['accepted'] and row['imported_capture'] and not row['suspended'] and not row['migrated'];assert semantic(row['initial'])==semantic(baseline[row['name']]['final'])
   err=row['initial_exception'];orig=baseline[row['name']]['resume_exception'];assert (err is None)==(orig is None)
   if orig:assert err['type']==orig['type'] and err['message']==orig['message']
  report['freshProcessImports'][platform]=dict(cases=8,processId=rows[0]['process_id'],metadataSha256=sha(ROOT/folder/'metadata.json'))
 report['measuredBehavior']={'typednull':'Defaultcell null read into typedString/Key/List variable and stored bySet/indexsugar remains rawCLRnull; subsequentGet null, Array2List faults null element0.', 'stringcompound':'A +=B yieldsAB whilepriorA unchanged; nullString +=x yieldsx.', 'listcompound':'Prior[1] preserved, target+result[1,2]; nullList +=[2] faults standardNullReferenceException.', 'heap':'Elementmutation neverchanges classownledger: live4 throughout; external restore of initialA rebuilds6 and List[1] rebuilds16, retainedaftercompoundwrites.'}
 report['crossPlatformSnapshotsIdentical']=True;report['crossPlatformOriginalObjectsIdentical']=True
 report['boundaries']=['Eight bounded sources perOS,16actualproductioncaptures+16freshprocessoriginalimports; no native or full parity claim.','Listalias semantics established by preservedprior contents versus newresult; metadata does not expose Listwrapper pointer IDs.','No reference-store casts from arbitrarySDKnullboxes, allaggregate operators or constructor matrix covered.']
 report['verifierSha256']=sha(Path(__file__));p=ROOT/'verification.json';assert not p.exists();p.write_text(json.dumps(report,indent=2,ensure_ascii=True)+'\n');print('PASS16 captures +16 fresh imports SHA256 '+sha(p))
if __name__=='__main__':main()
