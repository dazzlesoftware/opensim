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
def validate(d):
 n=d['name'];assert d['accepted'] and d['suspended'] and d['migrated'] and not d['diagnostics']
 for k in ('compile_exception','initial_exception','production_write_exception','binary_load_exception','queue_restore_exception'):assert d[k] is None,(n,k,d[k])
 for stage in ('live_resume','final'):
  s=d[stage];err=d['live_resume_exception' if stage=='live_resume' else 'resume_exception']
  if n=='jagged_null_child':
   assert err and err['type']=='System.NullReferenceException' and err['message']=='Object reference not set to an instance of an object.';assert scalar(s,'after')==0;continue
  assert err is None and scalar(s,'after')==1,(n,err)
  if '_rank' in n:
   rank=int(n[-1]);assert scalar(s,'flat')==2**rank-1 and scalar(s,'total')==2**rank and scalar(s,'dim')==2
   assert scalar(s,'result')==({'integer':37,'float':1.2345678901234567,'char':67}[n.split('_')[0]])
   assert obj(s,'a')['rank']==rank and obj(s,'a')['integers']==[2]*rank
  elif n=='rank2_dimension_index_order':assert scalar(s,'flat')==5 and scalar(s,'order')==12 and scalar(s,'result')==91 and obj(s,'a')['integers']==[7,4]
  elif n=='rank2_index_sleep_receiver':assert scalar(s,'order')==1234 and scalar(s,'calls')==1 and cells(s,'a')==[0] and cells(s,'alias')==[0,0,0,0,0,77]
  elif n=='jagged_alias_members':assert scalar(s,'result')==83 and scalar(s,'flat')==1 and scalar(s,'total')==2 and obj(s,'child')['reference_id']==obj(s,'alias')['reference_id']
  elif n=='heterogeneous_outer_rectangular':assert scalar(s,'result')==17 and obj(s,'a')['script_type']=='integer[,][]' and obj(s,'a')['element_type']=='integer[]' and obj(s,'a')['rank']==2 and obj(s,'a')['class_index']==1 and obj(s,'child')['class_index']==0
  elif n=='heterogeneous_outer_vector':assert scalar(s,'result')==19 and obj(s,'a')['script_type']=='integer[][,]' and obj(s,'a')['element_type']=='integer[,]' and obj(s,'a')['rank']==1 and obj(s,'a')['class_index']==1 and obj(s,'child')['class_index']==0
  else:raise AssertionError(n)
def main():
 report=dict(schemaVersion=1,passed=True,fullParityVerified=False,nativeParityVerified=False,scope='Unchanged original C/F/I rank2/rank3 and nested integer array source members, production migration capture, fresh process original imports',generatorSha256=sha(ROOT/'Reference.cs'),generatorAssemblySha256=sha(ROOT/'bin/Release/net8.0/Reference.dll'),decoderSha256=sha(ROOT/'decode.py'),wireSupportSha256=sha(ROOT/'wire_support.py'),platforms={},freshProcessImports={})
 baseline={}
 for platform in ('windows','linux'):
  folder=ROOT/platform;rows=json.loads((folder/'metadata.json').read_text());assert len(rows)==12;cases=[]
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
  rows=json.loads((ROOT/folder/'metadata.json').read_text());assert len(rows)==12
  for row in rows:
   assert row['accepted'] and row['imported_capture'] and not row['suspended'] and not row['migrated'];assert semantic(row['initial'])==semantic(baseline[row['name']]['final'])
   err=row['initial_exception'];orig=baseline[row['name']]['resume_exception'];assert (err is None)==(orig is None)
   if orig:assert err['type']==orig['type'] and err['message']==orig['message']
  report['freshProcessImports'][platform]=dict(cases=12,processId=rows[0]['process_id'],metadataSha256=sha(ROOT/folder/'metadata.json'))
 report['measuredBehavior']={'rank2and3':'C/F/I constructor, Get/Set/index sugar/Index/Length and Length(dim) preserve flat rowmajor cells; last index maps3 or7; lengths4 or8.', 'dimensions':'Public len0/len1 mutation retained. Index(First(),Second()) observes final len1=4 after both index expressions, yielding5; order12.', 'sleep':'Simple target receiver and indices run before RHS: order1234, receiver once; Second rebinds a and sleeps, retained alias receives77 at flat5 while new a stays0.', 'jagged':'Get/Set/index sugar preserve shared child alias; null child dereference exact NullReferenceException after resume.', 'heterogeneous':'integer[,][] has outerrank2, element integer[], classindex1; inner integer[] index0. integer[][,] has outerrank1, element integer[,], index1; inner integer[,] index0.'}
 report['crossPlatformSnapshotsIdentical']=True;report['crossPlatformOriginalObjectsIdentical']=True
 report['boundaries']=['12 bounded source cases per OS and12 fresh-process imports per OS; no native acceptance or full parity claim.','Primitive bases limited C/F/I and nested integer wrappers; no arbitrary bases, full rank/member matrix, compound target ordering or forcedGC.']
 report['verifierSha256']=sha(Path(__file__));p=ROOT/'verification.json';assert not p.exists();p.write_text(json.dumps(report,indent=2,ensure_ascii=True)+'\n');print('PASS24 captures +24 fresh imports SHA256 '+sha(p))
if __name__=='__main__':main()
