"""Observed AI cadence with explicitly judgment-sized remaining milestones."""
import json,re,statistics
from pathlib import Path
from datetime import datetime
N=Path(__file__).resolve().parents[1];P=N/'parity-audit'
observed=[]
for f in (N/'build-https').glob('*phase*-verification.json'):
 m=re.search(r'phase(\d+)',f.name)
 if not m or not 27<=int(m[1])<=43:continue
 d=json.loads(f.read_text(encoding='utf-8-sig'))
 if d.get('passed') and d.get('checkedAtUtc'):observed.append(dict(phase=int(m[1]),report=f.name,time=d['checkedAtUtc']))
observed.sort(key=lambda x:x['phase'])
assert [x['phase'] for x in observed]==list(range(27,44))
times=[datetime.fromisoformat(x['time']) for x in observed]
gaps=[(b-a).total_seconds()/3600 for a,b in zip(times,times[1:])]
pace=sum(gaps)/len(gaps)
base=json.loads((P/'forecast-20261127-reconciled.json').read_text())
# Size by observable remaining contracts, not by the human-day estimates.
large={'R-LANGUAGE','R-ARRAYS','R-VM','R-API','scene-bullet-backend','scene-vehicle-state','S03','S11','GROUPSV2','XMLRPCGROUPS','WEBRTC','NATIVE-MODULES','R-OAR','R-IAR','R-TEXTURE'}
small={'R-LIGHTSHARE','R-EVENTS','R-THROTTLE','R-HOOKS','AUTOBACKUP','WEBSOCKET','PHYSICSCOMMANDS','AVATARCOMMANDS','READY','SCENECOMMANDS','S02','S06','S12','S13','scene-basic-backend','scene-pos-backend'}
rows=[]
for t in base['tasks']:
 i=t['id']
 if not any(t['retained']):size=[0,0];reason='Absorbed/reference: no extra implementation budget.'
 elif i=='FINAL':size=[0,0];reason='Separately budgeted active-hour integration allowance.'
 elif i in large:size=[8,16];reason='Several source/runtime/protocol paths, failure behavior and two-platform acceptance; 8–16 recent-sized milestones.'
 elif i in small:size=[1,3];reason='Narrow adapter/config/callback contract; 1–3 recent-sized milestones.'
 else:size=[3,6];reason='Feature boundary with happy/error/lifecycle and two-platform cases; 3–6 recent-sized milestones.'
 rows.append(dict(id=i,package=t['package'],milestoneEquivalentRange=size,sizingBasis=reason))
count=[sum(r['milestoneEquivalentRange'][k] for r in rows) for k in [0,1]]
# Novel domains carry larger work-per-milestone uncertainty than recent VM work.
transfer=[1.25,2.0];integration=[24,60]
hours=[count[k]*pace*transfer[k]+integration[k] for k in [0,1]]
out=dict(asOf='2026-11-27',status='provisional_AI_wall_time_forecast',observed=observed,observedIntervals=len(gaps),observedElapsedHours=sum(gaps),meanMinutesPerCompletedMilestone=pace*60,medianMinutes=statistics.median(gaps)*60,remainingMilestoneEquivalents=count,taskSizing=rows,domainTransferMultiplier=transfer,finalIntegrationActiveHours=integration,forecastActiveHours=hours,calendarWeeksAtDailyActiveHours={str(h):[round(v/h/7,1) for v in hours] for h in [4,8,12,24]},scope=base['scope'],limitations=['Milestone equivalents are judgment sizing, not observed future work or a statistical confidence interval.','Recent sample is one scripting-heavy session, not representative coverage of every remaining domain.','Verification timestamps measure intervals between recorded completions; they do not prove uninterrupted model compute or capture work before phase27.','No automatic background execution is implied. Calendar scenarios require the stated active work hours every day.','No validated actual throughput yet for remaining external-provider integrations; access/waiting can extend elapsed time.','This estimate supersedes human engineer-day scenarios as the relevant planning model for AI delivery; it does not turn them into observed AI velocity.'])
(P/'ai-throughput-forecast-20261127.json').write_text(json.dumps(out,indent=2)+'\n',encoding='utf-8')
text=['# AI rewrite pace estimate — 27 November 2026','',f"Observed: {len(gaps)} completed milestone intervals over {sum(gaps):.2f} elapsed hours, averaging {pace*60:.1f} minutes. Uses embedded passed verification timestamps, phases27–43; supplemental reports are not double-counted.",'',f"Remaining sizing: {count[0]}–{count[1]} recent-sized milestone equivalents. Each task has an explicit sizing row in the JSON. This is judgment sizing, not a measured remaining count.",'',f"Calculation: milestone equivalents × {pace:.3f} observed hours × 1.25–2.0 allowance for unfamiliar domains, plus 24–60 active hours for final integration.",'',f"Result: approximately {hours[0]:.0f}–{hours[1]:.0f} active work hours.",'']
for h,w in out['calendarWeeksAtDailyActiveHours'].items():text.append(f'- {h} active hours every day: {w[0]}–{w[1]} calendar weeks.')
text+=['','Confidence is low. This is an evidence-anchored planning range, not a reliable completion commitment. Task sizing and cross-domain multiplier dominate the uncertainty.','']+['- '+s for s in out['limitations']]
(P/'ai-throughput-forecast-20261127.md').write_text('\n'.join(text)+'\n',encoding='utf-8')
print(json.dumps({k:v for k,v in out.items() if k not in ['taskSizing','observed','limitations']},indent=2))
