"""Describe how closely the scripted operations track the same gameplay path."""
import csv, math
from pathlib import Path

def field_data(path):
    with path.open() as f:
        return [{k:int(r[k]) for k in ('field','viewx','viewy','viewangle','gametic','health','ammo','kills')} for r in csv.DictReader(f)]
def compare(old,current,scene,first,last,pads):
    x,y=[field_data(p/scene/'state.csv')[first-1:last] for p in (old,current)]
    if len(x)!=last-first+1 or len(y)!=len(x):raise ValueError('Incomplete trace '+scene)
    # The active camera changes within a split-screen frame. Do not infer
    # camera-path statistics from strided view data during multiplayer.
    out=dict(scene=scene,first_field=first,last_field=last,players=pads,
             max_tic_gap=max(abs(a['gametic']-b['gametic']) for a,b in zip(x,y)),
             baseline_health=x[-1]['health'],candidate_health=y[-1]['health'],
             baseline_ammo=x[-1]['ammo'],candidate_ammo=y[-1]['ammo'],
             baseline_kills=x[-1]['kills'],candidate_kills=y[-1]['kills'],
             end_xy_gap='',peak_xy_gap='',end_yaw_degrees='',peak_yaw_degrees='')
    if pads==1:
        distance=[math.hypot(a['viewx']-b['viewx'],a['viewy']-b['viewy'])/65536 for a,b in zip(x,y)]
        angle=[abs(((a['viewangle']-b['viewangle']+2**31)%2**32)-2**31)*360/2**32 for a,b in zip(x,y)]
        out.update(end_xy_gap=round(distance[-1],2),peak_xy_gap=round(max(distance),2),
                   end_yaw_degrees=round(angle[-1],2),peak_yaw_degrees=round(max(angle),2))
    return out

def report(old,current):
    with (current/'metrics.csv').open() as f:
        rows=[compare(old,current,r['scene'],int(r['first_field']),int(r['last_field']),int(r['players']))
              for r in csv.DictReader(f) if r['activity']=='movement']
    if not rows:return
    with (current/'motion.csv').open('w') as f:
        w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)

if __name__=='__main__':
    import sys
    report(*map(Path,sys.argv[1:3]))
