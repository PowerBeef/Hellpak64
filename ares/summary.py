#!/usr/bin/env python3
"""Generate a direct, paired Enhanced comparison from the staged evidence."""
import csv,json,sys
from pathlib import Path
from matching import matched
root=Path(sys.argv[1]).resolve() if len(sys.argv)>1 else Path(__file__).resolve().parent
old,new=root/'baseline',root/'reference'
def read(path):
    with path.open() as f:return list(csv.DictReader(f))
def section(s):print('## '+s+'\n')
def table(headers,body):
    print('| '+' | '.join(headers)+' |')
    print('| '+' | '.join(['---']+['---:']*(len(headers)-1))+' |')
    for row in body:print('| '+' | '.join(map(str,row))+' |')
    print()
def fmt(val):return f'{float(val):.2f}'
def f3(val):return f'{float(val):.3f}'
def change(val):return f'{float(val):+.2f}%'
def key(r):return (r['scene'],r['first_field'],r['last_field'])
def label(r):return r['scene']+' '+r['first_field']+'–'+r['last_field']
before,after=[json.loads((d/'run.json').read_text()) for d in (old,new)]
cases=matched(before,after)
rates=read(new/'metrics.csv')
if len(rates)!=14 or any(d['previous_video']!='Enhanced' or d['video']!='Enhanced' for d in rates):
    raise ValueError('Expected 14 pairs of Enhanced intervals')
print('# Nightshift 0.10.1 compared with 0.10 in ares v148\n')
print(f'Both builds use Enhanced for all {len(cases)} matching controller schedules and {sum(c["count"] for c in cases):,} active video fields. These results cover one full suite per build. Separate trial sets should be evaluated independently.\n')
for version,d in [('0.10',before),('0.10.1',after)]:print(version+' ROM SHA-256 `'+d['rom']+'`\n')
for activity in ['movement','stationary']:
    section(activity.title()+' throughput')
    table(['Scene and fields','0.10 FPS','0.10.1 FPS','Change','0.10 low','0.10.1 low','0.10 ticks/s','0.10.1 ticks/s'],
        [[label(d),fmt(d['previous_fps']),fmt(d['fps']),change(d['change_percent']),fmt(d['previous_low']),fmt(d['min_fps_120vi']),fmt(prev['ticks_s']),fmt(d['ticks_s'])] for d,prev in zip(rates,read(old/'metrics.csv')) if d['activity']==activity])
print('FPS counts started player views divided by active players and elapsed emulated seconds. A low is the minimum overlapping 120-field rate. Earlier stationary windows precede the pause. Later stationary windows follow it. Identical controller events can still cause different routes during combat.\n')
section('Time between full-frame submissions')
pace=read(new/'cadence.csv')
if len(pace)!=14 or not all(r['previous_intervals'] for r in pace):raise ValueError('Incomplete paired cadence')
table(['Scene and fields','Intervals 0.10 / 0.10.1','0.10 median','0.10.1 median','0.10 p95','0.10.1 p95','0.10 max','0.10.1 max'],
    [[label(r),r['previous_intervals']+' / '+r['intervals'],*[fmt(r[p+k]) for k in ('p50_ms','p95_ms','maximum_ms') for p in ('previous_','')]] for r in pace])
print('Milliseconds between observed handoffs for a whole frame, sampled once per video field. Resolution is about 16.7 ms. Percentiles use nearest rank over complete intervals. See cadence.csv for counts of fields with multiple submissions, whose adjacent intervals are excluded. These figures do not measure display latency.\n')
section('Intervals with a slower measurement')
gaps={key(r):r for r in pace}
slower=[]
for r in rates:
    g=gaps[key(r)]
    dfps=float(r['fps'])-float(r['previous_fps'])
    dlow=float(r['min_fps_120vi'])-float(r['previous_low'])
    dp95=float(g['p95_ms'])-float(g['previous_p95_ms'])
    if dfps<0 or dlow<0 or dp95>0:
        slower.append([label(r),f'{dfps:+.4f}',f'{dlow:+.4f}',f'{dp95:+.3f}'])
if slower:
    table(['Scene and fields','FPS difference','Low FPS difference','P95 difference (ms)'],slower)
    print('Differences show 0.10.1 minus 0.10. This table includes every lower average rate, lower 120-field low or longer p95, even when another metric improved. Tiny shifts below one field can reflect sampling. Check route divergence and repeated trials before assigning a cause.\n')
else:
    print('No lower FPS, lower 120-field low or longer p95 was observed in the matched windows.\n')
section('CPU time on the moving routes')
profile=read(new/'timing-comparison.csv')
def times(d,phase):
    found=next((x for x in profile if key(x)==key(d) and x['phase']==phase),None)
    if not found or not found['previous_ms_per_frame']:raise ValueError('Missing paired timer '+phase)
    return f3(found['previous_ms_per_frame'])+' / '+f3(found['ms_per_frame'])
movement=[d for d in rates if d['activity']=='movement']
table(['Scene','Cameras','BSP','Planes','Sprites and masks','Wall joins','Overlay'],
      [[d['scene'],*[times(d,x) for x in ('camera','bsp','planes','masked','walljoin','overlay')]] for d in movement])
print('Each cell shows 0.10 / 0.10.1 in milliseconds per game frame, normalized across all cameras. The emulated Count register advances at 46,875 ticks per millisecond. Elapsed phases include preemption. Camera time already includes BSP, plane, mask and wall join work. The raw deltas and additional phases are in timing-comparison.csv.\n')
section('Wall submission and synchronization')
work={key(d):d for d in read(old/'rdp-work.csv')}
rows=read(new/'rdp-work.csv')
def per(d,k):return fmt(int(d['fd_rdp_'+k])/int(d['views']))
def both(d,k):return per(work[key(d)],k)+' / '+per(d,k)
def waits(d,k):return work[key(d)]['fd_rdp_'+k]+' / '+d['fd_rdp_'+k]
table(['Scene','Uploads / view','Rects / view','Wall waits','Handoff waits','RDP wall share (%)'],
    [[d['scene'],both(d,'uploads'),both(d,'commands'),waits(d,'waits'),waits(d,'present_waits'),fmt(work[key(d)]['rdp_wall_percent'])+' / '+(fmt(d['rdp_wall_percent']) if d['rdp_wall_percent'] else '–')] for d in rows if d['activity']=='movement'])
print('Cells show 0.10 / 0.10. A pending join counts one request to wait. The elapsed times above show its cost with any interrupt time included. The wall share covers instrumented opaque wall pixels. See rdp-counters.csv for all counters, including effects and cache activity.\n')
if rows and all('fd_rdp_scene_'+k in rows[0] for k in ('hits','copies','rejects','full')):
    section('Scene reuse in 0.10.1')
    def only(d,phase):
        x=next((t for t in profile if key(t)==key(d) and t['phase']==phase),None)
        return f3(x['ms_per_frame']) if x else '–'
    table(['Scene and fields','Views','Hits','Stored','Rejected','Store failures','Reuse ms/frame','Store ms/frame'],
          [[label(d),d['views'],*[d['fd_rdp_scene_'+k] for k in ('hits','copies','rejects','full')],only(d,'reuse'),only(d,'copy')] for d in rows])
    print('A hit restores prepared world data for one camera. The reuse timer includes eligibility checks, including those that miss. Stores include copying the world data after a redraw. Counts may differ by one near sample boundaries. A movement script can include stationary moments.\n')
first=next(iter(work.values()))
extra=sorted(k for k in rows[0] if k.startswith('fd_rdp_') and k not in first)
if extra:
    section('Additional 0.10.1 counters')
    extension=[]
    for k in extra:
        is_timer=k.startswith('fd_rdp_time_')
        def average(activity):
            portion=[row for row in rows if row['activity']==activity]
            # Weight by the number of started camera views, not by window count.
            return sum(int(d[k]) for d in portion)/sum(int(d['views']) for d in portion)/(46875 if is_timer else 1)
        extension.append(['`'+k+'`','ms / view' if is_timer else 'count / view',
                          f"{average('stationary'):.6f}",f"{average('movement'):.6f}"])
    table(['Symbol','Unit','Stationary','Movement'],extension)
    print('Only the new build exports these counters. Averages use all observed camera views within the indicated activity. Refer to rdp-counters.csv for the individual intervals.\n')
section('Route differences')
paths=read(new/'motion.csv')
table(['Scene','Largest tick gap','Peak position gap','End position gap','End yaw gap (°)','P1 health','P1 bullets'],
      [[d['scene'],d['max_tic_gap'],d['peak_xy_gap'] or '–',d['end_xy_gap'] or '–',d['end_yaw_degrees'] or '–',d['baseline_health']+' / '+d['candidate_health'],d['baseline_ammo']+' / '+d['candidate_ammo']] for d in paths])
print('Distances use map units at the same video fields. A split-screen sample can point to any active camera, so those coordinates are omitted. Player-one inventory columns show 0.10 / 0.10.1 at the last field. All movement windows require a movement or turn command on each active port.\n')
section('Captured image differences')
images=read(new/'quality.csv')
if len(images)!=2:raise ValueError('Missing image pair')
table(['View','Output','0.10 tick','0.10.1 tick','Pixels changed','World changed','World mean error','Max channel error','Shared CRCs'],
      [[d['scene'],d['output'],d['baseline_tic'],d['tic'],d['full_frame_changed'],d['world_changed'],d['mae'],d['max_channel_error'],d['shared_crcs']] for d in images])
print('Native 640 × 480 captures have 307,200 RGB pixels. The world mask excludes margins, HUD, weapons and crosshairs. A nonzero channel error on the 0–255 scale can reflect lighting, animation or a different simulation tick. The error only measures image differences.\n')
for r in images:
    for v,k in [('0.10','baseline_metadata_output'),('0.10.1','metadata_output')]:
        if r[k]!=r['output']:print(f"{r['scene']} {v} used the exact requested image with adjacent, CRC-matched metadata for output {r[k]}.\n")
section('Audio')
audio=[read(p/'audio.csv') for p in (old,new)]
table(['Build','Windows','Full scale samples','Exact silence ≥5 ms','Longest zero run (ms)','Total ≥5 ms (ms)'],
      [[v,len(data),sum(int(r['full_scale_samples']) for r in data),sum(int(r['zero_runs_5ms']) for r in data),max(float(r['longest_zero_ms']) for r in data),f3(sum(float(r['zero_ms_5ms']) for r in data))] for v,data in zip(('0.10','0.10.1'),audio)])
print('A silent sample requires exact zeros in both channels. Silence can be intentional. The data alone cannot diagnose a mixer underrun. The two audio.csv files retain every window separately.\n')
section('Gameplay, saves and compatibility')
for v,p in [('0.10',old),('0.10.1',new)]:
    print('### '+v+'\n')
    for s in (p/'results.txt').read_text().splitlines():print('- '+s)
    print()
print('Both builds capture completed attack commands and all four ammunition pools per active player. A weapon change with attack commands and no observed ammunition decrease confirms the commands alone. Hardware performance and full campaign completion remain unverified.')
