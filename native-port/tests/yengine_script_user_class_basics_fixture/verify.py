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
def fields(stage,name,lane):return obj(stage,name)['instance_fields'][lane]
def validate(d):
 n=d['name'];assert d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics']
 for k in ('compile_exception','initial_exception','production_write_exception','binary_load_exception','queue_restore_exception'):assert d[k] is None,(n,k,d[k])
 for stage in ('live_resume','final'):
  state=d[stage];err=d['live_resume_exception' if stage=='live_resume' else 'resume_exception']
  if n=='class_null_receiver':assert err and err['type']=='System.NullReferenceException' and err['message']=='Object reference not set to an instance of an object.' and scalar(state,'after')==0;continue
  assert err is None and scalar(state,'after')==1,(n,err)
  expected={'class_fields_constructor_method':12,'class_alias_self':17,'class_constructor_sleep':14,'class_method_sleep_receiver':13,'class_default_fields':0,'class_two_types':23}
  if n in expected:assert scalar(state,'result')==expected[n]
  if n=='class_alias_self':
   value=obj(state,'a');assert obj(state,'alias')['reference_id']==value['reference_id'] and value['instance_fields']['iarSDTClObjs'][0]['reference_id']==value['reference_id']
  elif n=='class_constructor_sleep':assert scalar(state,'prefix')==1 and fields(state,'a','iarIntegers')[0]['value']==14
  elif n=='class_fields_constructor_method':assert fields(state,'a','iarIntegers')[0]['value']==12 and fields(state,'a','iarFloats')[0]['value']==1.25 and fields(state,'a','iarStrings')[0]['value']=='done'
  elif n=='class_method_sleep_receiver':assert obj(state,'a')['reference_id']==obj(state,'alias')['reference_id'] and fields(state,'a','iarIntegers')[0]['value']==13
  elif n=='class_heap_fields':assert obj(state,'a')['arrays_heap_use']==42 and fields(state,'a','iarStrings')[0]['value']=='longer' and fields(state,'a','iarObjects')[0]['value']=='zz'
  elif n=='class_default_fields':
   value=obj(state,'a');assert value['arrays_heap_use']==12 and [x['value'] for x in fields(state,'a','iarStrings')]==['',''] and fields(state,'a','iarLists')[0]['value']==[] and fields(state,'a','iarObjects')[0]['type']=='null'
  elif n=='class_two_types':assert obj(state,'child')['reference_id']==obj(state,'alias')['reference_id'] and fields(state,'a','iarSDTClObjs')[0]['reference_id']==obj(state,'child')['reference_id']
 if n=='class_constructor_sleep':
  assert d['initial']['globals']['a']['type']=='null' and scalar(d['initial'],'prefix')==1
  assert [(x['function'],x['slots']) for x in d['initial']['frames']]==[('default state_entry',2),('Box.$new(integer)',4),('Box.$ctor(integer)',3)]
 if n=='class_heap_fields':assert obj(d['initial'],'a')['arrays_heap_use']==36 and obj(d['after_load'],'a')['arrays_heap_use']==36
def main():
 report=dict(schemaVersion=1,passed=True,fullParityVerified=False,nativeParityVerified=False,scope='Unchanged original user-defined class fields/constructors/instance methods/aliases/null and suspended class frames, production migration capture, fresh process original imports',generatorSha256=sha(ROOT/'Reference.cs'),generatorAssemblySha256=sha(ROOT/'bin/Release/net8.0/Reference.dll'),decoderSha256=sha(ROOT/'decode.py'),wireSupportSha256=sha(ROOT/'wire_support.py'),platforms={},freshProcessImports={})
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
 report['measuredBehavior']={'syntax':'class Box {public integer field;public constructor(integer n){}public integer Method(integer n){}}; new Box(args), dotfields/methods and class-typed globals.', 'fields':'All11 physical fieldlanes captured; ordinary classes rank0 and noarrayelement. Defaultinteger0,float0,string/keyempty,Objectnull,Listempty; fixedscalar ownledger12 forint+float.', 'constructorsleep':'Global a remainsnull until ctorreturns; prefix1 once. State_entry2slots, Box.$new(integer)4slots, Box.$ctor(integer)3slots retain partiallyinitialized wrapper. Resume result14.', 'methodsleep':'Mutatednumber11 retained inreceiver duringSleep; resume adds2 to13; global+alias shared.', 'cycles':'Class-typed Node.next selfcycle and alias survive production capture/externalrestore.', 'heap':'Class string/object/list fields ownheap36 initial/external,42 afternewvalues; global ownclasspointer not aggregateclassownheap.', 'null':'Nullreceiver method invocation exact standard NullReferenceException, after0.', 'nested':'Branch childLeaf and returnedLeaf alias retainidentity acrossmigration.'}
 report['crossPlatformSnapshotsIdentical']=True;report['crossPlatformOriginalObjectsIdentical']=True
 report['boundaries']=['Eight bounded userclass sources perOS with16actualcaptures and16freshprocessoriginalimports; no native/fullparity claim.','Observer extended only toreport all11 original classfield lanes; original compiler/backend DLLs unchanged and hashed.','No inheritance/interfaces/delegates/exceptions/static fields/access controls/operator overload matrix or arbitrary userclass graph coverage claimed.','One constructorSleep and one instanceMethodSleep case; no full constructorsource evaluation order matrix or forcedGC.']
 report['verifierSha256']=sha(Path(__file__));p=ROOT/'verification.json';assert not p.exists();p.write_text(json.dumps(report,indent=2,ensure_ascii=True)+'\n');print('PASS16 captures +16 fresh imports SHA256 '+sha(p))
if __name__=='__main__':main()
