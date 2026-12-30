#!/usr/bin/env python3
"""Read one test directory and optionally compare against a previous metrics.csv."""
import argparse, csv, json
from pathlib import Path

def windows(root):
    current=json.loads((root/'run.json').read_text()).get('video')
    for name,players,opening,still,moving in (
        ('solo',1,(150,360),(605,815),(846,1246)),
        ('four',4,(380,570),(804,994),(1010,1410))):
        scene=name+'-rdp'
        src=root/scene/'state.csv'
        if not src.exists():continue
        rows=read(src)
        yield measure(scene,rows,players,current,'stationary',*opening)
        yield measure(scene,rows,players,current,'stationary',*still)
        if len(rows)>=moving[1]:
            yield measure(scene,rows,players,current,'movement',*moving)
    for scene,players,a,b in [('door',1,150,810),('phase2',1,168,314),('duel',2,295,565),('trio',3,390,590),('quad',4,410,810),
                              ('phase2-rdp',1,500,700),('duel-rdp',2,380,650),('trio-rdp',3,580,830)]:
        p=root/scene/'state.csv'
        if p.exists():yield measure(scene,read(p),players,current,'movement',a,b)

def matches(r,video):
    # Compiled-out selection variables cannot be observed. A missing field
    # is left absent from the raw trace. Verify those the ELF still exposes.
    enhanced=video in ('Enhanced','Diagnostic')
    flags=dict(fd_rdp=int(enhanced or video=='RDP'),fd_bloom=int(video in ('Fine + Glow','Enhanced')),
               fd_fast=int(enhanced or video in ('Fast','Turbo','RDP')),fd_turbo=int(video=='Turbo'))
    return all(k not in r or r[k]==v for k,v in flags.items())

def read(path):
    with path.open() as stream:
        return [{k:int(v,16 if k=='crc32' else 10) for k,v in row.items()} for row in csv.DictReader(stream)]

def cadence(span):
    # fd_rdp_presents counts a whole frame submission, once after all views.
    # Both boundaries must be observed inside the window. Do not invent
    # timestamps if two handoffs arrive between successive field samples.
    previous=None
    gaps=[]
    multi=0
    for a,b in zip(span,span[1:]):
        n=(b['fd_rdp_presents']-a['fd_rdp_presents'])&0xffffffff
        if n==0: continue
        if n>1:
            multi+=1
            previous=None
            continue
        if previous is not None:
            elapsed=b['audio_samples']-previous['audio_samples']
            if elapsed<=0:raise ValueError('Invalid emulated sample interval')
            gaps.append(elapsed)
        previous=b
    if not gaps:raise ValueError('No complete presentation intervals')
    gaps.sort()
    def rank(p):return round(gaps[(p*len(gaps)+99)//100-1]/48,3)
    return dict(intervals=len(gaps),multi_fields=multi,p50_ms=rank(50),p95_ms=rank(95),maximum_ms=rank(100))

def measure(scene,rows,pads,video,activity,a,b):
    span=rows[a-1:b]
    if len(span)!=b-a+1: raise ValueError(f'{scene} missing fields {a}–{b}')
    for pos,r in enumerate(span,a):
        if not (r['field']==pos and r['fd_pads']==pads and not r['inmenu'] and not r['paused']
                and r['fd_mode']==(2 if pads>1 else int(scene.startswith('phase2'))) and r['gamemap']==1
                and matches(r,video)
                and not r['automapactive']):
            raise ValueError(f'{scene} outside expected {video} gameplay at field {pos}')
    first,last=span[0],span[-1]
    def delta(k):return last[k]-first[k]
    samples=delta('audio_samples')
    seconds=samples/48000
    views=delta('framecount')
    ticks=delta('gametic')
    if min(views,seconds,ticks)<=0:raise ValueError(scene+' simulation or rendering stalled')
    if activity=='movement':
        if len({r['crc32'] for r in span})<5:raise ValueError(scene+' frozen picture')
        # Animated skies and flashing palettes can change pixels without motion.
        for player in range(1,pads+1):
            if not any(r[f'p{player}_move'] for r in span):
                raise ValueError(f'{scene} has no movement command for P{player}')
        if pads==1 and len({(r['viewx'],r['viewy']) for r in span})<3:
            raise ValueError(scene+' has no solo camera motion')
    # Overlapping 120-field windows are just over two seconds at NTSC.
    # Count only the engine's rendered views, without inferring visibility or latency.
    rates=[(y['framecount']-x['framecount'])*48000/(pads*(y['audio_samples']-x['audio_samples']))
           for x,y in zip(span,span[120:])]
    floor=min(rates)
    low_start=a+rates.index(floor)
    return dict(scene=scene,players=pads,video=video,activity=activity,first_field=a,last_field=b,
                seconds=round(seconds,5),views=views,ticks=ticks,fps=round(views/pads/seconds,4),
                ticks_s=round(ticks/seconds,4),min_fps_120vi=round(floor,4),low_start=low_start)

def compare_work(root,baseline,work):
    """Counter totals have different frame counts. Compare per-view cost too."""
    source=baseline.with_name('rdp-work.csv')
    if not source.exists():return
    def key(row):return tuple(str(row[k]) for k in ('scene','activity','first_field','last_field'))
    with source.open() as f: old={key(r):r for r in csv.DictReader(f)}
    updates=[]
    for current in work:
        prior=old.get(key(current))
        if prior is None: continue
        for k in sorted(n for n in current if n.startswith('fd_rdp_')):
            views=current['views']
            before=int(prior['views'])
            info=dict(scene=current['scene'],activity=current['activity'],
                      first_field=current['first_field'],last_field=current['last_field'],
                      counter=k,baseline_views=before,candidate_views=views,
                      baseline_total=prior.get(k,''),candidate_total=current[k],
                      baseline_per_view='',candidate_per_view=round(current[k]/views,5),
                      difference_per_view='',percent_per_view='')
            if k in prior:
                x=int(prior[k])/before
                y=current[k]/views
                info.update(baseline_per_view=round(x,5),difference_per_view=round(y-x,5),
                            percent_per_view=round((y/x-1)*100,3) if x else '')
            updates.append(info)
    if updates:
        with (root/'rdp-counters.csv').open('w') as f:
            writer=csv.DictWriter(f,fieldnames=updates[0])
            writer.writeheader()
            writer.writerows(updates)

def report(root,baseline=None):
    reference={}
    def key(row):return tuple(str(row[x]) for x in ('scene','players','activity','first_field','last_field'))
    if baseline:
        with baseline.open() as f:
            reference={key(x):x for x in csv.DictReader(f)}
    data=list(windows(root))
    if not data:raise ValueError('No measured scenes found')
    lines=[]
    comparisons=[]
    work=[]
    pacing=[]
    profile=[]
    for row in data:
        fps=row['fps']
        if row['video'] in ('RDP','Enhanced','Diagnostic'):
            trace=read(root/row['scene']/'state.csv')
            first=trace[row['first_field']-1]
            last=trace[row['last_field']-1]
            if 'fd_rdp_presents' in first:
                head={k:row[k] for k in ('scene','players','video','activity','first_field','last_field')}
                timing=cadence(trace[row['first_field']-1:row['last_field']])
                old={f'previous_{k}':'' for k in timing}
                if baseline and reference.get(key(row),{}).get('video')=='Enhanced':
                    path=baseline.parent/row['scene']/'state.csv'
                    if path.exists():
                        before=read(path)[row['first_field']-1:row['last_field']]
                        old={f'previous_{k}':v for k,v in cadence(before).items()}
                pacing.append(dict(**head,**timing,**old))
            delta={k:(last[k]-first[k])&0xffffffff for k in first if k.startswith('fd_rdp_')}
            for k,total in delta.items():
                if not k.startswith('fd_rdp_time_'):continue
                cost=total/46875
                profile.append(dict(scene=row['scene'],activity=row['activity'],players=row['players'],
                                    first_field=row['first_field'],last_field=row['last_field'],
                                    phase=k.removeprefix('fd_rdp_time_'),count_delta=total,
                                    ms_total=round(cost,5),ms_per_frame=round(cost*row['players']/row['views'],5),
                                    ms_per_view=round(cost/row['views'],5),ms_per_tic=round(cost/row['ticks'],5)))
            if delta:
                info={k:row[k] for k in ('scene','activity','first_field','last_field','views')}
                info.update(delta)
                if all(k in delta for k in ('fd_rdp_pixels','fd_rdp_cpu_pixels')):
                    total=delta['fd_rdp_pixels']+delta['fd_rdp_cpu_pixels']
                    info['rdp_wall_percent']=round(100*delta['fd_rdp_pixels']/total,3) if total else ''
                    info['rdp_pixels_per_view']=round(delta['fd_rdp_pixels']/row['views'],2)
                work.append(info)
        prior=reference.get(key(row))
        compare=''
        if baseline:
            row.update(previous_video='',previous_fps='',change_percent='',previous_low='',low_change_percent='')
            if prior:
                prev=float(prior['fps'])
                low=float(prior['min_fps_120vi'])
                row.update(previous_video=prior['video'],previous_fps=prev,change_percent=round(100*(fps/prev-1),2),previous_low=low,low_change_percent=round(100*(row['min_fps_120vi']/low-1),2))
                compare=f' vs {prior["video"]} {prev:.2f} ({row["change_percent"]:+.1f}%)'
                if prior['video']=='Enhanced':
                    comparisons.append(row.copy())
        lines.append('{scene:11s} {first_field:4d}–{last_field:<4d} {players}P {video:12s} {activity:10s} {seconds:4.2f} s {views:4d} views {fps:5.2f} fps, low {min_fps_120vi:5.2f} over 120 fields, {ticks_s:5.2f} tics/s'.format(**row)+compare)
    with (root/'metrics.csv').open('w') as stream:
        writer=csv.DictWriter(stream,fieldnames=data[0])
        writer.writeheader()
        writer.writerows(data)
    if comparisons:
        with (root/'rdp-comparison.csv').open('w') as stream:
            writer=csv.DictWriter(stream,fieldnames=comparisons[0])
            writer.writeheader()
            writer.writerows(comparisons)
    if pacing:
        with (root/'cadence.csv').open('w') as stream:
            writer=csv.DictWriter(stream,fieldnames=pacing[0])
            writer.writeheader()
            writer.writerows(pacing)
    if profile:
        with (root/'timing.csv').open('w') as stream:
            writer=csv.DictWriter(stream,fieldnames=profile[0])
            writer.writeheader()
            writer.writerows(profile)
    if work:
        with (root/'rdp-work.csv').open('w') as stream:
            writer=csv.DictWriter(stream,fieldnames=work[0])
            writer.writeheader()
            writer.writerows(work)
    if baseline and profile and baseline.with_name('timing.csv').exists():
        def phasekey(row):
            return tuple(str(row[k]) for k in ('scene','activity','players','first_field','last_field','phase'))
        with baseline.with_name('timing.csv').open() as f:
            timers={phasekey(row):row for row in csv.DictReader(f)}
        with (root/'timing-comparison.csv').open('w') as stream:
            names=['scene','activity','players','first_field','last_field','phase','previous_ms_per_frame','ms_per_frame','difference_ms_per_frame','previous_ms_per_view','ms_per_view','previous_count_delta','count_delta']
            writer=csv.DictWriter(stream,fieldnames=names,extrasaction='ignore')
            writer.writeheader()
            for r in profile:
                prev=timers.get(phasekey(r))
                rec=dict(r)
                if prev:
                    rec.update(previous_ms_per_frame=prev['ms_per_frame'],previous_ms_per_view=prev['ms_per_view'],
                               previous_count_delta=prev['count_delta'],
                               difference_ms_per_frame=round(r['ms_per_frame']-float(prev['ms_per_frame']),5))
                writer.writerow(rec)
    if baseline and work: compare_work(root,baseline,work)
    out='\n'.join(lines)+'\n'
    (root/'metrics.txt').write_text(out)
    print(out,end='')

if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('directory',type=Path)
    ap.add_argument('baseline',nargs='?',type=Path)
    args=ap.parse_args()
    report(args.directory,args.baseline)
