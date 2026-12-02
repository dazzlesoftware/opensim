"""Validate original source-generated aggregate arrays and physical alias observations."""
from pathlib import Path
import hashlib,json,struct
root=Path(__file__).resolve().parent;repo=root.parents[2]
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
scalar=lambda s,n:s['globals'][n]['value']
def pair(s,a,b):
    matches=[x for x in s['object_reference_pairs'] if {x['left'],x['right']}=={a,b}]
    assert len(matches)==1,(a,b)
    return matches[0]['same_reference']
def vector(s,n,values):
    assert [v['bits'] for v in s['globals'][n]['value']]==[struct.pack('>d',float(v)).hex() for v in values]
faults={
'vector_null_get':('System.NullReferenceException','Object reference not set to an instance of an object.'),
'vector_raw_double_cell':('System.InvalidCastException',"Unable to cast object of type 'System.Double' to type 'Vector3'."),
'rotation_null_get':('System.NullReferenceException','Object reference not set to an instance of an object.'),
'rotation_wrong_backing':('System.InvalidCastException',"Unable to cast object of type 'System.Int32[]' to type 'System.Object[]'."),
'list_alias_mutation_conversion_fault':('System.InvalidCastException','invalid element 0 type list'),
'list_raw_string_cell':('System.InvalidCastException',"Unable to cast object of type 'System.String' to type 'list'.")}
names=['vector_rank_members_copy','vector_null_get','vector_rhs_yield_rebind','vector_raw_double_cell','rotation_members_copy','rotation_null_get','rotation_wrong_backing','list_null_get','list_alias_mutation_conversion_fault','list_raw_string_cell']
platforms={};baseline={};backend={}
for platform in ['windows','linux']:
    cases=[]
    for name in names:
        folder=root/(platform+'-complete')/name;r=json.loads((folder/'metadata.json').read_text())
        assert r['accepted'] and r['suspended'] and r['migrated'] and r['runtime']=='.NET 8.0.34' and r['architecture']=='X64'
        assert all(r[k] is None for k in ['initial_exception','production_write_exception','binary_load_exception','queue_restore_exception'])
        for key in ['live_resume_exception','resume_exception']:
            e=r[key]
            if name in faults:assert (e['type'],e['message'])==faults[name]
            else:assert e is None
        for stage in ['initial','after_load','live_resume','final']:
            s=r[stage];assert s['heap_used']==s['arrays_heap_used']+s['locals_heap_used']
            assert s['heap_left']==100000000-s['heap_used']
            external=stage in ['after_load','final']
            if name=='vector_rank_members_copy':
                assert [scalar(s,n) for n in ['length','dimension','flat','box_same']]==[4,2,2,1]
                assert s['globals']['input']['arrays_heap_use']==(104 if external else 8)
                assert s['globals']['copy']['arrays_heap_use']==(100 if external else 4)
                assert pair(s,'first','copied')==pair(s,'input.obj[2]','copy.obj[2]')==pair(s,'input.obj[2]','converted.data[2]')==(not external)
                if stage in ['live_resume','final']:
                    assert scalar(s,'after')==1 and scalar(s,'post_box_same')==scalar(s,'post_cell_same')==(0 if external else 1)
                    vector(s,'result',[3,0,0])
            elif name=='rotation_members_copy':
                assert s['globals']['input']['arrays_heap_use']==s['globals']['copy']['arrays_heap_use']==(68 if external else 4)
                assert pair(s,'first','copied')==pair(s,'input.obj[1]','copy.obj[1]')==pair(s,'input.obj[1]','converted.data[1]')==(not external)
                if stage in ['live_resume','final']:assert scalar(s,'after')==1 and scalar(s,'post_box_same')==scalar(s,'post_cell_same')==(0 if external else 1)
            elif name=='vector_rhs_yield_rebind':
                assert s['globals']['input']['arrays_heap_use']==s['globals']['alias']['arrays_heap_use']==(28 if external else 4)
                assert scalar(s,'right_count')==1
                assert scalar(s,'index_count')==(1 if stage in ['live_resume','final'] else 0)
                assert scalar(s,'order')==(21 if stage in ['live_resume','final'] else 2)
                if stage in ['live_resume','final']:vector(s,'result_input',[101,202,303]);vector(s,'result_alias',[4,5,6])
            elif name=='list_alias_mutation_conversion_fault':
                assert s['globals']['input']['arrays_heap_use']==s['globals']['copy']['arrays_heap_use']==(16 if external else 4)
                assert scalar(s,'before_length')==scalar(s,'before_same')==1
                assert pair(s,'input.obj[0]','copy.obj[0]') and pair(s,'input.obj[0]','previous') and not pair(s,'input.obj[0]','shared')
                assert pair(s,'shared.data[0]','previous.data[0]')==(not external)
                if stage in ['live_resume','final']:
                    assert [scalar(s,n) for n in ['after_length','shared_length','after_same','heap_before','heap_after','after']]==[1,3,1,72,82,1]
            elif name=='list_null_get' and stage in ['live_resume','final']:
                assert scalar(s,'was_null')==scalar(s,'after')==1 and s['globals']['result']['type']=='null'
        hashes=r['sha256'];assert hashes['generator_source']==sha(root/'Reference.cs') and hashes['generator_assembly']==sha(root/'bin/Release/net8.0/Reference.dll')
        for key,file in [('original_yengine_assembly','OpenSim.Region.ScriptEngine.YEngine.dll'),('original_scene_assembly','OpenSim.Region.Framework.dll'),('original_plugins_assembly','OpenSim.Region.ScriptEngine.Shared.Api.dll')]:
            assert hashes[key]==sha(repo/'bin'/file)
            if key in backend:assert backend[key]==hashes[key]
            backend[key]=hashes[key]
        for file,digest in hashes.items():
            path=folder/file
            if path.is_file():assert sha(path)==digest
        stable={stage:{key:r[stage][key] for key in ['globals','heap_used','arrays_heap_used','locals_heap_used','object_reference_pairs']} for stage in ['initial','after_load','live_resume','final']}
        if platform=='windows':baseline[name]=stable
        else:
            assert stable==baseline[name]
            for file in ['source.lsl','original.yobj','snapshot.bin']:assert (folder/file).read_bytes()==(root/'windows-complete'/name/file).read_bytes()
        cases.append({'name':name,'sourceSha256':sha(folder/'source.lsl'),'objectSha256':sha(folder/'original.yobj'),'snapshotSha256':sha(folder/'snapshot.bin'),'metadataSha256':sha(folder/'metadata.json'),'fault':None if name not in faults else {'type':faults[name][0],'message':faults[name][1]}})
    platforms[platform]={'runtime':'.NET 8.0.34','architecture':'X64','cases':cases}
proof={'schemaVersion':1,'passed':True,'fullParityVerified':False,'nativeParityVerified':False,'scope':'10actualoriginal source-generated vector/rotation/list array cases perOS; member/rank2/copy/Listconversion, strictnull/unbox/backingfaults,RHSyieldonce,staleownheap/externalrecompute and read-only physicalreference-pair observations. No backend field injection.','generatorSha256':sha(root/'Reference.cs'),'generatorAssemblySha256':sha(root/'bin/Release/net8.0/Reference.dll'),'verifierSha256':sha(Path(__file__)),'originalBackendAssemblySha256':backend,'originalSourceSha256':{str(f):sha(repo/f) for f in ['OpenSim/Region/ScriptEngine/YEngine/MMRScriptReduce.cs','OpenSim/Region/ScriptEngine/YEngine/MMRScriptCompValu.cs','OpenSim/Region/ScriptEngine/YEngine/XMRInstAbstract.cs','OpenSim/Region/ScriptEngine/YEngine/XMRHeapTracker.cs','OpenSim/Region/ScriptEngine/Shared/LSL_Types.cs']},'platforms':platforms,'findings':['Allaggregatewrappers useSystem.Object[] backing initializednull. Vector/rotationGetnull unboxfaults NullReference; listGetnull succeeds.','TypedSet and shallowArrayCopy leaveOWNledgerconstructor-only:vectorrank2input8/copyrank1=4 vs104/100external;rotation2 live4vsexternal68;List1 live4vsexternal16.','Vectorrank2 rowmajorLength4/dim1=2/Index(1,0)=2; ArrayCopytoflat andArray2List preserveVectorboxaliases live.','VectorcompoundRHSyieldrebind evaluatesRightonce beforeIndexonce(order21), updatesnewinput101/202/303 andkeepsoldalias4/5/6.','Vector/Rotationboxes input.obj/copy.obj/Array2List output/globalObject aliasesretainlive, splitonexternalmigration; class/backingaliasesremain.','Listappend += clones/rebindssharedvariable; array-heldList remainslength1 andprevious/copyreferencesame, sharedlength3aftertwoappends. InnerSDKIntboxalias shared.data0/previous.data0 splits externally whileListreferencealiasesremain.','RawDoublecell VectorGet failsDouble->Vector3; Stringcell ListGet failsString->list; wrongInt[]backingaggregateGet failsInt32[]->Object[]; Array2List Listcellsreject.'],'observerHistory':'Initialsourcecaptures preserved; finalcomplete observers add read-only class/backing/ListData referencepairs and source postresume identity flags. Authoritativefolders windows-complete/linux-complete.','pending':['No native aggregate-array execution/parity claim.','No defaultidentitynormalization beyondmeasuredunitrotations or arbitraryaggregatearrayranks/heaplimits.','No macOS/ARM64 checks.']}
p=root/'verification.json'
if p.exists():assert json.loads(p.read_text())==proof
else:p.write_text(json.dumps(proof,indent=2,ensure_ascii=True)+'\n')
print('PASS original aggregate20captures;proofSHA256 '+sha(p))
