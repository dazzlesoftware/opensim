"""Explicit task ownership and conditional effort forecast, 2026-11-27."""
import json, math, hashlib
from pathlib import Path
from datetime import date, timedelta
P=Path(__file__).resolve().parents[1]/'parity-audit'
def load(n):return json.loads((P/n).read_text(encoding='utf-8'))
rows=[]
for domain in ['root','services','scene-physics','modules-framework']:
 for t in load('review-'+domain+'.json')['tasks']:
  e=t.get('engineeringDays',t.get('remainingEngineerDays',t.get('effortEngineeringDays')))
  e=[e['optimistic'],e['mostLikely'],e['pessimistic']] if isinstance(e,dict) else [e[0],(e[0]+e[1])/2,e[1]]
  rows.append(dict(id=t['id'],domain=domain,title=t.get('title',t.get('family')),original=e,retained=e[:],reason='Distinct observable contract; retains its focused Windows/Linux tests.'))
R={r['id']:r for r in rows}
def revise(i,e,owners,why):
 R[i].update(retained=e,budgetOwners=owners,reason=why)
revise('R-ARRAYS',[6,12,20],['R-ARRAYS'],'Credits phase41 element types, phase42 foreign ranks and phase43 accessor evaluation. Remaining associative arrays, ownership/identity, general layouts and persistence retain budget; unverified class draft receives no completion credit.')
revise('R-API',[6,11,17],['R-API','scene-vehicle-state','scene-physics-ray-query','R-TEXTURE','GROUPSV2','XMLRPCGROUPS'],'API row retains guards, conversion, call/result and side-effect matrices; vehicle state/rays/renderers/group backends are budgeted once by named owners.')
revise('AUTOBACKUP',[1,2,4],['AUTOBACKUP','R-OAR'],'Archive serialization owned by R-OAR; retain scheduler, retention, config and failure/restart integration.')
revise('WEBSOCKET',[0.5,1,2],['WEBSOCKET','S10'],'S10 owns upgrade/framing/transport; retain optional echo module registration and cleanup.')
revise('R-HOOKS',[0.5,1,2],['R-HOOKS','NATIVE-MODULES'],'Loader/lifecycle owned by NATIVE-MODULES; retain example move/DynAttrs callback and alert behavior.')
revise('R-MONITOR',[1,2,3],['R-MONITOR','MONITORING'],'Retain monitorstats XML routes/report/deadlock integration. Shared stats lifecycle/watchdog/console owned by MONITORING.')
revise('scene-asset-transfer-and-agent',[1,2,3],['scene-asset-transfer-and-agent','R-TRANSFER','S11'],'Retain scene subscription/cleanup boundary; transfer state and live packet contracts owned by R-TRANSFER and S11.')
revise('scene-avatar-modules',[1,3,5],['scene-avatar-modules','NPC','GROUPSV2','R-NAMES'],'Retain chat/combat/dialog/gesture/god scene hooks; NPC, groups and name/search internals owned by named feature rows.')
revise('AVATARCOMMANDS',[1,2,4],['AVATARCOMMANDS','NPC','scene-avatar-modules'],'Retain command parsing/access/output; no duplicate avatar/NPC implementation.')
revise('PHYSICSCOMMANDS',[0.5,1,2],['PHYSICSCOMMANDS','scene-ubode-controller'],'Retain command parsing/selection/errors; backend implementation/testing belongs to physics rows.')
revise('V01',[3,5,8],['V01','S01','S02','S03','S04','S05','S06','S08','S09','S12','S13'],'Retain existing endpoint/connector interoperability matrix; new-feature happy/error paths already included in S rows are not repeated.')
revise('V02',[2,4,6],['V02','S03'],'Retain existing SQLite/schema/historical migration matrix; newly exposed SQL provider matrices included in S03.')
revise('V03',[2,4,6],['V03','S10','S11'],'Retain generic HTTP/UDP cancellation/throttle/auth/range contracts; websocket and specific packet tests owned by S10/S11.')
absorbed={
 'scene-ode-abi':['scene-ubode-controller','scene-bullet-backend','scene-basic-backend','scene-pos-backend'],
 'scene-physics-contracts':['scene-vehicle-state','scene-physics-ray-query','scene-meshing','scene-ubode-controller'],
 'F-MODELS':['scene-scene-objects','S11','V01','R-VM','R-ARRAYS'],
 'F-CAPS':['S01','R-INVENTORY','UI'],
 'F-COLLECTIONS':['R-THROTTLE','S02','S12','S13','V03','R-VM'],
 'F-ARCHIVES':['R-OAR','R-IAR'],
 'F-NETUTIL':['V03','R-IO','S04','S05','S06','S10'],
 'F-INTERFACES':['NATIVE-MODULES','R-MOD','R-HOOKS'],
 'F-CONSOLE':['TOOLS','DIAGNOSTICS','SCENECOMMANDS','MONITORING'],
 'F-CONFIG':['NATIVE-MODULES','READY','REMOTEADMIN','TOOLS'],
}
for i,owners in absorbed.items():revise(i,[0,0,0],owners,'Cross-cutting declaration/helper contract absorbed into named feature acceptance; no separate implementation clone. Exact source membership remains in domain report.')
# Scalar/path/time/crypto utilities retain an independent boundary matrix.
groups={
 'Scripting and VM':['R-LIGHTSHARE','R-MOD','R-API','R-EVENTS','R-LANGUAGE','R-ARRAYS','R-VM','R-IO','ROUTER','JSONSTORE'],
 'Physics and vehicles':[i for i in R if i.startswith('scene-') and any(s in i for s in ['backend','vehicle','ode-','meshing','physics-'])]+['PHYSICSCOMMANDS'],
 'Scene, terrain and viewer':['R-TRANSFER','R-INVENTORY','R-NAMES','S01','S11','UI','MATERIALS','PRIMLIMITS','NPC','AVATARCOMMANDS']+[i for i in R if i.startswith('scene-') and not any(s in i for s in ['backend','vehicle','ode-','meshing','physics-','legacy'])],
 'Services and databases':['S02','S03','S04','S05','S06','S08','S09','S10','S12','S13','V01','V02','V03','WEBSOCKET'],
 'Archives and rendering':['R-OAR','R-IAR','AUTOBACKUP','R-TEXTURE','S07','WORLDVIEW','TREES','F-ARCHIVES'],
 'Optional communications':['IRCSTACK','IRCBRIDGE','CONCIERGE','ETCD','VIVOX','WEBRTC','FREESWITCH','GROUPSV2','XMLRPCGROUPS','OFFLINE','MONEY','SNAPSHOT'],
 'Operations and framework':[]}
seen=set()
for g,ids in groups.items():
 for i in ids:
  assert i in R and i not in seen,(i,g)
  seen.add(i);R[i]['package']=g
for i in R:
 if i not in seen:groups['Operations and framework'].append(i);R[i]['package']='Operations and framework'
# Additional final integration is explicitly separate from focused feature tests.
rows.append(dict(id='FINAL',title='Clean Windows/Linux packages, fresh-account two-viewer sessions, build/edit/save/restart, managed-grid interoperability and regression repair',domain='integration',original=[0,0,0],retained=[10,20,35],package='Final integration',reason='Cross-feature release acceptance only; does not repeat focused unit/contract fixtures. Includes Windows/Linux packaging; excludes macOS and ARM64.'))
tot=[sum(r['retained'][k] for r in rows) for k in range(3)]
raw=[sum(r['original'][k] for r in rows) for k in range(3)]
packages={g:[sum(r['retained'][k] for r in rows if r['package']==g) for k in range(3)] for g in list(groups)+['Final integration']}
def business_end(days):
 d=date(2026,11,27)
 for _ in range(math.ceil(days)):
  d+=timedelta(days=1)
  while d.weekday()>4:d+=timedelta(days=1)
 return d.isoformat()
scenarios=[]
for capacity in [1,2,3]:
 # Capacity is productive engineer-equivalents, after collaboration overhead.
 # Final acceptance follows the feature work; never divide it across workers.
 final=[10,20,35]
 productive=[(v-final[k])/capacity+final[k] for k,v in enumerate(tot)]
 scenarios.append(dict(effectiveContributors=capacity,weeks=[round(v/5,1) for v in productive],weekdayOnlyDates=[business_end(v) for v in productive],assumptions='Five productive engineer-days/week per effective contributor; final integration runs serially after features. Effective capacity already accounts for coordination/dependency idle time. No holidays, queue gaps, external access waits or competing work. Parallel scenarios require staffed independent streams; review agents are not staffing.'))
out=dict(asOf='2026-11-27',status='conditional_planning_estimate_not_delivery_commitment',scope='Full observable Windows/Linux parity, including original optional modules/providers and interoperability; macOS/ARM64 excluded. Equivalent native implementation allowed; no identical internal C# machinery requirement.',confidence='Low-to-moderate: contract-family review complete, many inner bodies and runtime matrices still open; no calibrated whole-project velocity.',units='Productive engineer-days; midpoint of two-ended domain ranges is a planning center, not measured most-likely duration.',rawEffort=raw,reconciledEffort=tot,packages=packages,scenarios=scenarios,tasks=rows,remainingWorkSha256=hashlib.sha256((P.parent/'remaining-work.json').read_bytes()).hexdigest(),completionGates=['Every retained task acceptance in original domain reports passes on Windows/Linux.','Optional/provider services tested against real available peers, not only fake transports.','Fresh accounts, clothing, simultaneous avatars, movement, build/edit, saves and restart pass in packaged builds.','No unresolved behavior gap waived to declare full parity.'],limits=['Bounds are planning scenarios, not statistical confidence intervals or guarantees.','No conversion from AI wall-clock hours to human engineer-days has been validated.','Unbounded external service access/credentials waiting cannot be assigned a reliable finish date.','Discovery repairs included within task upper allowances; a newly found feature outside those contracts requires forecast revision.'])
assert len({r['id'] for r in rows})==len(rows)
(P/'forecast-20261127-reconciled.json').write_text(json.dumps(out,indent=2)+'\n',encoding='utf-8')
lines=['# Windows/Linux parity estimate — 27 November 2026','',out['scope'],'',out['confidence'],'','All original task IDs have one budget row. Absorbed rows retain explicit budget-owner references; acceptance obligations remain in the domain reports. Cross-platform focused tests are included once. FINAL adds only cross-feature package acceptance.','', '| Work package | Low | Planning center | High |','|---|---:|---:|---:|']
for g,v in packages.items():lines.append('| '+g+' | '+' | '.join(str(round(x,1)) for x in v)+' |')
lines+=['',f'Raw allowances: {raw}. Reconciled effort including final integration: {tot} productive engineer-days.','', 'These are judgment allowances, not calibrated throughput or statistical confidence intervals.','']
for s in scenarios:lines.append(f"{s['effectiveContributors']} effective contributor(s): {s['weeks']} working weeks; weekday-only finish scenarios {s['weekdayOnlyDates']}. Assumes sustained staffing from 27 November 2026; excludes holidays/waits. Not a delivery promise.")
lines+=['','## Overlap decisions','']
for r in rows:
 if r['retained']!=r['original'] and r['id']!='FINAL':lines.append(f"- {r['id']}: {r['original']} -> {r['retained']}. {r['reason']} Owners: {', '.join(r.get('budgetOwners',[]))}.")
lines+=['','## Every task budget','']
for r in rows:lines.append(f"- {r['id']} ({r['package']}): {r['retained']}. {r['title']}")
lines+=['','## Limits and completion gates','']+['- '+s for s in out['limits']+out['completionGates']]
(P/'forecast-20261127-reconciled.md').write_text('\n'.join(lines)+'\n',encoding='utf-8')
print(json.dumps(dict(raw=raw,total=tot,packages=packages,scenarios=scenarios),indent=2))
