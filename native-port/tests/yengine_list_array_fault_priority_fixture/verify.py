import hashlib,json
from pathlib import Path
root=Path(__file__).resolve().parent
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def norm(row):
 r=dict(row)
 if r['error']:r['error']={k:r['error'][k] for k in ['type','message']}
 return r
report={'passed':False,'nativeParityVerified':False,'generatorSha256':sha(root/'Reference.cs'),'verifierSha256':sha(Path(__file__)),'platforms':{},'boundaries':['Direct unchanged-backend calls using four actual source-generated wrappers; injected CLR/SDK List elements are not source syntax claims.','All destination indices are invalid (-1,3,4) for length3 arrays; source indices 0 and -1; counts1,0,-1; backing valid/null/String.','No native parity claim, forced GC, postfault snapshot or broader CLR type/rank claim.']}
original=None
observations={}
for platform in ['windows','linux']:
 cases=[]; observations[platform]={}
 for family in 'CFIO':
  folder=root/platform/('matrix_'+family); m=json.loads((folder/'metadata.json').read_text()); rows=json.loads((folder/'direct-helper-observations.json').read_text())
  assert m['accepted'] and m['suspended'] and m['migrated'] and m['runtime']=='.NET 8.0.34'
  hashes={k:v for k,v in m['sha256'].items() if k.startswith('original_')}
  if original is None:original=hashes
  assert hashes==original
  for name,digest in m['sha256'].items():
   if (folder/name).is_file():assert sha(folder/name)==digest,(platform,family,name)
  assert len(rows)==216
  for row in rows:
   expected='System.InvalidCastException' if row['backing']=='wrong' else None if row['count']<=0 else 'System.IndexOutOfRangeException' if row['source_start']<0 or row['backing']=='valid' else 'System.NullReferenceException'
   assert (row['error'] or {}).get('type')==expected,row
   assert row['before']==row['after'] and row['own_before']==row['own_after'] and row['global_before']==row['global_after']
  observations[platform][family]=[norm(r) for r in rows]
  cases.append({'name':'matrix_'+family,'observations':len(rows),'files':{f.name:sha(f) for f in folder.iterdir() if f.is_file()}})
 report['platforms'][platform]={'runtime':m['runtime'],'architecture':m['architecture'],'directObservations':864,'sourceCaptures':4,'cases':cases,'originalBackendSha256':hashes}
assert observations['windows']==observations['linux']
for family in 'CFIO':
 for name in ['source.lsl','snapshot.bin','original.yobj']:
  assert (root/'windows'/('matrix_'+family)/name).read_bytes()==(root/'linux'/('matrix_'+family)/name).read_bytes()
report['findings']=['Destination bounds precede primitive conversion for invalid Double narrowing,SDK key,raw String and null values.','Wrong backing cast precedes source index and is checked even with count0/-1.','Source index precedes null backing dereference; null backing is not dereferenced with count0/-1.','All attempted operations retain backing contents and cached own/global heap ledgers.']
report['passed']=True
(root/'verification.json').write_text(json.dumps(report,indent=2)+'\n')
print('PASS 1728 direct observations,8 actual source captures; proof '+sha(root/'verification.json'))
