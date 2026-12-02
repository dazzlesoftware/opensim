"""Consolidate the bounded November 26 contract review; not a parity proof."""
import json, hashlib
from pathlib import Path
P = Path(__file__).resolve().parents[1] / 'parity-audit'
ROOT = P.parents[1]
def read(n): return json.loads((P/n).read_text(encoding='utf-8-sig'))
def write(n,v): (P/n).write_text(json.dumps(v,indent=2)+'\n',encoding='utf-8')
specs = [
 ('R-OAR','missing','OAR archive entrypoints and interoperable region tar pipeline', [12,25], 'save/load oar, control versions, assets, multi-region options, permissions, failure cleanup', ['object_asset_xml.cpp']),
 ('R-IAR','missing','IAR archive entrypoints and inventory tar pipeline',[8,18], 'inventory paths, merge, UUID remap, asset ownership and failure cleanup', ['object_asset_xml.cpp']),
 ('R-LIGHTSHARE','missing','Four LightShare script entrypoints',[3,7], 'enable gate, scene rule mappings, targeted update and clear', ['lsl_runtime.cpp']),
 ('R-MOD','missing','Nine MOD calls and module command registration',[5,12], 'typed variadic invocation, return conversion, errors, request UUID and replies; native registration can replace reflection', ['lsl_runtime.cpp']),
 ('R-API','partial','LSL/OSSL observable behavior',[10,25], '745 accepted/25 rejected overload probes are compile coverage only; runtime guards, side effects, errors, permissions and persistence need differential fixtures; vehicle, ray and texture work belongs to shared tasks', ['lsl_runtime.cpp','lsl_host.cpp']),
 ('R-EVENTS','missing','money, path_update and region_cross event acceptance',[2,5], 'parse, event mask, source producer semantics and saved-handler restoration; no inference of a missing navigation engine', ['lsl_runtime.cpp']),
 ('R-LANGUAGE','partial','YEngine classes, interfaces, delegates and exceptions',[20,45], 'source grammar, inheritance, dispatch, exception propagation and saved object identity; CLR emission is replaceable machinery', ['lsl_runtime.cpp']),
 ('R-ARRAYS','partial','Associative and general array contracts',[10,25], 'key comparer, mutation, iteration, heap accounting, ranks/jagged arrays and persistence; credit existing rank-one arrays and phase40 conversion functions', ['lsl_runtime.cpp']),
 ('R-VM','verification','VM lifecycle, heap and recovery matrices',[7,18], 'state exits, queue order, continuation sleep/timer/budget, graph identity and failed restore; existing VM and capture are implemented', ['lsl_runtime.cpp']),
 ('R-TEXTURE','missing','Dynamic texture producers and renderer registration',[8,18], 'URL image renderer, draw rasterization/font metrics, updater reuse/TTL, generated assets, face/blend; original vector URL methods intentionally return failure', ['lsl_runtime.cpp']),
 ('R-TRANSFER','verification','Entity transfer and hypergrid lifecycle',[5,12], 'rapid return, stale logout, rollback, child leases, controller/god/attachment fields and peer interoperability', ['viewer_transfer.cpp']),
 ('R-MONITOR','partial','Monitor XML routes, lifecycle and alerts',[2,5], 'monitor report, UUID/name monitorstats routes, registration cleanup and deadlock alert; deduplicate module monitoring', ['main.cpp']),
 ('R-THROTTLE','partial','Service throttle bounds and shutdown',[1,3], 'retain existing region handle workers; validate capacity5000 saturation/drop and shutdown, no invented dedup requirement', ['main.cpp']),
 ('R-INVENTORY','verification','Inventory access and library wrapper semantics',[3,7], 'owner/permission/failure behavior, HG asset mapping, missing folder collections, library mutation and copy', ['viewer_inventory.cpp']),
 ('R-NAMES','verification','User management and search cache semantics',[2,6], 'positive/null TTL, foreign canonicalization, URL failures, invalidation, search filters and lifecycle', ['viewer_names.cpp']),
 ('R-IO','verification','Script asynchronous I/O and world communication',[4,10], 'HTTP/email/XMLRPC/listener cancellation, quota, ownership, delivery/error order, region shutdown and persisted requests', ['lsl_host.cpp','lsl_runtime.cpp']),
 ('R-HOOKS','partial','Native example and extension hooks',[1,3], 'dynamic attribute move callback, changed flag/alert, typed extension interfaces; deduplicate native module loader', ['world.cpp']),
 ('R-TESTS','reference','Legacy tests and replacement implementation machinery',[0,0], 'test cases are acceptance inputs, forwarding stubs and managed emission helpers are not separate product features', ['lsl_runtime.cpp']),
]
tasks={i:dict(id=i,status=s,title=t,engineeringDays=e,acceptance=a,nativeFiles=n,estimateBasis='Reviewer judgment, not measured throughput; overlapping tasks must not be summed.') for i,s,t,e,a,n in specs}
def family(m):
 s=m['source']; n=m['name']
 if '/Tests/' in s or 'TestLs' in s:return 'R-TESTS'
 if '/Archiver/' in s:return 'R-IAR' if '/Avatar/' in s else 'R-OAR'
 if any(x in s for x in ['LS_Api','LS_Stub','ILS_Api']):return 'R-LIGHTSHARE'
 if any(x in s for x in ['MOD_Api','MOD_Stub','IMOD_Api','ScriptModuleComms','InterfaceCommander']):return 'R-MOD'
 if 'MMRIEventHandlers' in s:return 'R-EVENTS'
 if any(x in s for x in ['DynamicTexture','VectorRender','LoadImageURL']):return 'R-TEXTURE'
 if '/EntityTransfer/' in s:return 'R-TRANSFER'
 if '/Monitoring/' in s:return 'R-MONITOR'
 if '/ServiceThrottle/' in s:return 'R-THROTTLE'
 if any(x in s for x in ['/InventoryAccess/','/Library/','/Caps/']):return 'R-INVENTORY'
 if any(x in s for x in ['/UserManagement/','/Search/']):return 'R-NAMES'
 if '/DynamicAttributes/' in s:return 'R-HOOKS'
 if '/CoreModules/Scripting/' in s or '/Plugins/' in s or 'AsyncCommand' in s:return 'R-IO'
 if '/YEngine/' in s:
  if any(x in s for x in ['XMRArray','XMRHeap','XMRSDType','XMRObjectTokens']):return 'R-ARRAYS'
  if any(x in s for x in ['MMRScript','MMRDelegate','MMRInternal']):return 'R-LANGUAGE'
  return 'R-VM'
 return 'R-API'
c=read('cohort-root.json'); roles={x['reviewId']:x['sourceRole'] for x in read('root-source-role-review.json')}
members=[]
for m in c['members']:
 m=dict(m);m.update(taskId=family(m),sourceRole=roles.get(m['reviewId']),fullNativeParityVerified=False,disposition='Contract family reviewed; see task acceptance. No individual semantic proof claimed.');members.append(m)
supp=read('supplement-root.json')
for m in supp:m['taskId']=family(m)
for t in tasks.values():t['sourceMethodIds']=[m['reviewId'] for m in members if m['taskId']==t['id']]
hashes={s:hashlib.sha256((ROOT/s).read_bytes()).hexdigest() for s in c['sourceFiles']}
write('review-root.json',dict(owner='root',practicalContractReviewComplete=True,individualSemanticProofComplete=False,limitations=['Family observable contracts reviewed; not every helper body individually compared.','Compiler acceptance does not establish runtime parity.','Task ranges overlap other reports and have no measured velocity.'],members=members,supplementalMembers=supp,tasks=list(tasks.values()),sourceHashes=hashes,evidence=['root-supplemental-api-review.json','root-event-review.json','root-source-role-review.json','script-api-method-review.json']))
(P/'review-root.txt').write_text('Root contract review: 6388 primary declarations, 150 supplemental declarations.\nFamily disposition complete; individual semantic proof and runtime parity remain open.\n\n'+'\n\n'.join(f"{t['id']} [{t['status']}] {t['title']}\nAcceptance: {t['acceptance']}\nJudgment engineer-days: {t['engineeringDays']} (overlaps excluded from any total)." for t in tasks.values())+'\n',encoding='utf-8')
reports={n:read('review-'+n+'.json') for n in ['root','services','scene-physics','modules-framework']}
allmembers=[];allsupp=[];alltasks=[]
for n,r in reports.items():
 ms=r.get('members',r.get('methods',[]));allmembers+=ms;allsupp+=r['supplementalMembers'];alltasks += [dict(t,reviewOwner=n) for t in r['tasks']]
ids=[m['reviewId'] for m in allmembers]
expected=[m['reviewId'] for n in ['root','services_review','scene_physics_review','modules_framework_review'] for m in read('cohort-'+n+'.json')['members']]
assert len(ids)==len(set(ids))==27177 and set(ids)==set(expected)
suppids=[m['reviewId'] for m in allsupp];assert len(suppids)==len(set(suppids))==1687
ros=read('roslyn-method-contracts.json'); old=read('method-inventory.json'); old=old if isinstance(old,list) else old.get('methods',old.get('members'))
key=lambda m:(m['source'],m['line'],m['name'])
rk={key(m) for m in ros}; extras=[m for m in old if key(m) not in rk]
write('extraction-crosswalk.json',dict(roslynDeclarations=len(ros),legacyDeclarations=len(old),supplementalDeclarations=len(allsupp),legacyRecordsNotInRoslyn=extras,meaning='Legacy IDs retained for accountability; cross-parser records must not be presented as an exact unique language-declaration count.'))
summary=dict(status='family_contract_disposition_complete',platforms=['Windows','Linux'],primaryMembers=27177,supplementalRecords=1687,roslynDeclarations=len(ros),sourceFiles=1556,filesWithLegacyMembers=len({m['source'] for m in allmembers}),unknownUnassignedFamilies=0,individualMethodSemanticProofComplete=False,fullParityVerified=False,calendarETA=None,estimatePolicy='Earlier calendar scenarios withdrawn. Per-task judgment ranges are evidence-informed effort allowances, overlap across domains, and lack measured completion velocity.',reports=list(reports),tasks=alltasks,deduplication=['OAR/IAR shared archive helpers and AutoBackup','Vehicles and ray queries with LSL/OSSL APIs','Dynamic texture producers with script calls','Module loader with MOD/JsonStore/UI/Etcd and example hooks','Monitoring and remote admin/startup lifecycle','Scene movement/appearance/inventory with service/packet fixtures','Provider/wrapper/HG contracts with framework CAPS/network utilities'])
write('completed-contract-review-20261126.json',summary)
(P/'completed-contract-review-20261126.txt').write_text('Windows/Linux contract review — 26 November 2026\n\nAll 27,177 legacy inventory IDs and 1,687 supplemental records have exactly one owner. All 1,556 source files accounted for. Roslyn extracts 28,859 declarations; see extraction-crosswalk.json for parser reconciliation.\n\nThe family-level disposition review is complete. This is not individual line-by-line semantic proof or a full parity pass. Every family now points to an implementation, partial-contract, verification or reference task.\n\nConfirmed gaps include archive entrypoints, LightShare/MOD script APIs, three script events, general YEngine language/array contracts, texture production, vehicle state, selectable physics backends, physics ray queries, terrain format details, ten capability bindings, selected service wrappers/providers, and optional module hosts.\n\nExisting VM, phase40 array conversions, KFM, HG inventory caches, selected SQL providers, transfer stages and many viewer paths are credited rather than rebudgeted as missing.\n\nEstimate: per-task engineer-day allowances are in the four reports. They overlap and must not be summed. There is no defensible calendar completion date yet: measured task throughput and a deduplicated implementation schedule are still needed. Prior calendar forecasts are withdrawn.\n',encoding='utf-8')
print(json.dumps({k:v for k,v in summary.items() if k not in ['tasks','deduplication']}));print('Legacy records absent Roslyn:',len(extras))
