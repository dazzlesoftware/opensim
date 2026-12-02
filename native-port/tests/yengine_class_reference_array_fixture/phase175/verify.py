"""Verify actual original captures and first fresh resumes without inventing GC outcomes."""
from pathlib import Path
import hashlib
import json

ROOT=Path(__file__).resolve().parent

def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

rows=[]
for platform in ('windows','linux'):
    for name in ('ephemeral_retained','ephemeral_cleared','all_roots_cleared','all_roots_rebound'):
        folder=ROOT/platform/name
        data=json.loads((folder/'metadata.json').read_text())
        fresh_folder=ROOT/(platform+'-fresh')/name
        fresh=json.loads((fresh_folder/'metadata.json').read_text())
        assert data['accepted'] and data['suspended'] and data['migrated']
        assert fresh['imported_capture']
        assert data['resume_exception'] is None and fresh['initial_exception'] is None
        assert data['source_hash']==fresh['source_hash']
        assert (folder/'source.lsl').read_bytes()==(fresh_folder/'source.lsl').read_bytes()
        assert data['final']['globals']==fresh['initial']['globals']
        for key in ('heap_used','arrays_heap_used','locals_heap_used'):
            assert type(data['final'][key]) is int
            assert data['final'][key]==fresh['initial'][key]
        stage_rows=[]
        for stage in ('initial','after_load'):
            state=data[stage]
            frames=state['frames']
            assert len(frames)==2
            assert frames[0]['function']=='default state_entry'
            assert frames[1]['function']=='Echo(Item[])'
            caller=frames[0]['slot_values'][1]
            assert caller['type']=='script_class' and caller['script_type']=='Item[]'
            assert caller['integers']==[1]
            item=caller['instance_fields']['iarObjects'][0]['items'][0]
            assert item['script_type']=='Item' and item['integers']==[5]
            parameter=frames[1]['slot_values'][0]
            if name=='ephemeral_retained':
                assert parameter['type']=='script_class_reference' and parameter['reference_id']==caller['reference_id']
            elif name in ('ephemeral_cleared','all_roots_cleared'):
                assert parameter['type']=='null'
            else:
                assert parameter['type']=='script_class_reference'
                replacement=state['globals']['values']
                assert replacement['integers']==[2]
                assert replacement['reference_id']!=caller['reference_id']
                assert parameter['reference_id']==replacement['reference_id']
            if name=='all_roots_cleared':
                assert state['globals']['values']['type']=='null'
                assert state['globals']['arrayAlias']['type']=='null'
            if name.startswith('ephemeral_'):
                assert set(state['globals'])=={'made','seen','result','after'}
            assert (state['heap_used'],state['arrays_heap_used'],state['locals_heap_used'])==(16,16,0)
            stage_rows.append({'stage':stage,'callerArrayReferenceId':caller['reference_id'],'callerElementReferenceId':item['reference_id'],'calleeParameterType':parameter['type'],'ledgers':[state['heap_used'],state['arrays_heap_used'],state['locals_heap_used']]})
        for stage in ('live_resume','final'):
            assert data[stage]['globals']['made']['value']==1
            assert data[stage]['globals']['result']['value']==5
            assert data[stage]['globals']['after']['value']==1
        for filename in ('snapshot.bin','original.yobj','original.il.txt'):
            assert (folder/filename).is_file()
        rows.append({'platform':platform,'name':name,'sourceSha256':sha(folder/'source.lsl'),'snapshotSha256':sha(folder/'snapshot.bin'),'objectSha256':sha(folder/'original.yobj'),'stages':stage_rows,'firstFreshVerified':True})
report={'passed':True,'actualOriginalCaptures':8,'FIRSTFreshImports':8,'observations':rows,'sourceHash':sha(ROOT/'Reference.cs'),'portableHarnessDllSha256':sha(ROOT/'bin/Release/net8.0/Reference.dll'),'scope':'Original caller-argument graph retention at real Sleep after callee/global root clearing or rebinding; no forced-GC or native parity claim.','nativeParityVerified':False,'forcedGCVerified':False}
(ROOT/'verification.json').write_text(json.dumps(report,indent=2)+'\n')
