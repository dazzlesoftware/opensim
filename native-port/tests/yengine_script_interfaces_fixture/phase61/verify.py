"""Bounded ORIGINAL marker-interface and live parameter restore evidence."""
from pathlib import Path
import json,hashlib
from decode import Reader
from object_metadata import HeaderReader
R=Path(__file__).resolve().parent
REPO=R.parents[2]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def fault(f):return None if f is None else {k:f[k] for k in ['type','message']}
def same(d,a,b):return next(x for x in d['object_reference_pairs'] if {x['left'],x['right']}=={a,b})['same_reference']
def cache(d):return next(x for x in d['cached_interfaces'] if x['global']=='a')['tables'][0]
def stable(d):return {k:d[k] for k in ['globals','heap_used','arrays_heap_used','locals_heap_used','frames','object_reference_pairs']}
rows=[];snapshot_rows=[];marker_rows=[]
expected_marker={'type':'System.Exception','message':'cant find script-defined delegate for XMRSDTypeClObj.MarkerInterfaceDummy type OpenSim.Region.ScriptEngine.Yengine.XMRSDTypeClObj+MarkerInterfaceDummy'}
for os in ['windows','linux']:
 for process in [os,os+'-fresh']:
  aggregate=json.loads((R/process/'metadata.json').read_text());assert len(aggregate)==3 and all(x['accepted'] and not x['diagnostics'] for x in aggregate)
  for n in ['empty_class_parameter','empty_null_parameter','old_imported_parameter_live_sleep']:
   folder=R/process/n;d=json.loads((folder/'metadata.json').read_text());assert d['runtime']=='.NET 8.0.34' and d['architecture']=='X64'
   assert d['sha256']['generator_source']==sha(R/'Reference.cs') and d['sha256']['generator_assembly']==sha(R/'bin/Reference.dll') and d['sha256']['original_yengine_assembly']==sha(REPO/'bin/OpenSim.Region.ScriptEngine.YEngine.dll')
   assert d['initial_exception'] is None and d['live_resume_exception'] is None and d['resume_exception'] is None
   if n=='empty_class_parameter':
    assert d['suspended'] and not d['migrated'] and not d['imported_capture'] and not (folder/'snapshot.bin').exists()
    assert fault(d['production_write_exception'])==fault(d['permissive_write_exception'])==expected_marker
    table=cache(d['initial']);assert table['length']==1 and table['methods']==['XMRSDTypeClObj.MarkerInterfaceDummy'] and table['target_is_self']==[True] and table['aliases']==['alias'] and table['size']['heapSize']==8
    assert d['live_resume']['globals']['after']['value']==1 and same(d['live_resume'],'alias','returned')
    assert d['initial']['heap_used']==d['live_resume']['heap_used']==20
    partial=folder/'production-partial.bin';assert partial.exists() and partial.stat().st_size>0
    try:Reader(partial.read_bytes()).read()
    except (AssertionError,UnicodeDecodeError):pass
    else:raise AssertionError('Partial marker write unexpectedly complete')
    marker_rows.append({'platform':process,'name':n,'metadataSha256':sha(folder/'metadata.json'),'partialSnapshotSha256':sha(partial),'productionWriteException':expected_marker})
   elif n=='empty_null_parameter':
    assert all(d['initial']['globals'][k]['type']=='null' for k in ['alias','returned'])
    if process==os:
     assert d['suspended'] and d['migrated'] and not d['imported_capture']
     assert d['live_resume']['globals']['after']['value']==d['final']['globals']['after']['value']==1
    else:assert d['imported_capture'] and not d['suspended'] and d['initial']['globals']['after']['value']==1
   else:
    assert d['suspended'] and d['migrated']
    if process==os:
     assert not d['imported_capture'] and [x['function'] for x in d['initial']['frames']]==['default state_entry']
     assert [x['function'] for x in d['final']['frames']]==['default state_entry','Echo(Reader)']
    else:
     assert d['imported_capture'] and [x['function'] for x in d['initial']['frames']]==['default state_entry','Echo(Reader)']
     assert not cache(d['initial'])['aliases']
     assert d['live_resume']['globals']['after']['value']==1 and not same(d['live_resume'],'alias','returned')
     assert cache(d['live_resume'])['aliases']==['returned']
     assert stable(d['live_resume'])==stable(d['final'])
   if (folder/'snapshot.bin').exists():
    parser=Reader((folder/'snapshot.bin').read_bytes());wire=parser.read();header=HeaderReader((folder/'original.yobj').read_bytes()).read()
    counterpart=R/('linux'+process[len('windows'):] if process.startswith('windows') else 'windows'+process[len('linux'):])/n
    assert (folder/'snapshot.bin').read_bytes()==(counterpart/'snapshot.bin').read_bytes()
    if n=='old_imported_parameter_live_sleep' and process.endswith('fresh'):
     assert wire['frames'][1][2]['items'][0] is wire['globals'][10]['items'][0]
    snapshot_rows.append({'platform':process,'name':n,'snapshotSha256':sha(folder/'snapshot.bin'),'qualifiedFrames':[x[0] for x in wire['frames']],'snapshotTags':[{'offset':a,'tag':b}for a,b in parser.tags],'header':header})
   rows.append({'platform':process,'name':n,'sourceSha256':sha(folder/'source.lsl'),'metadataSha256':sha(folder/'metadata.json'),'captured':d['suspended'],'imported':d['imported_capture'],'migrated':d['migrated']})
assert len(snapshot_rows)==6 and len(marker_rows)==4
proof={'scope':'Actual unchanged ORIGINAL .NET only; no native parity claim','sourceInitialCaptures':6,'validSnapshotCount':6,'markerCapturesWithoutSerializableSnapshot':4,'freshImports':4,'observations':rows,'snapshots':snapshot_rows,'markerWriteFailures':marker_rows,'generatorSha256':sha(R/'Reference.cs'),'assemblySha256':sha(R/'bin/Reference.dll'),'decoderSha256':sha(R/'decode.py'),'verifierSha256':sha(R/'verify.py')}
(R/'verification.json').write_text(json.dumps(proof,indent=2)+'\n');print('Verified6 valid snapshots+4 fresh imports;4 marker capture/write failures and live wake success; next live Sleep recaches imported parameter')
