#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""How evenly do pictures and movement follow the display?

pace.py FOLDER [FOLDER...]   folders written by ares/range.py

Counts for how many refreshes each picture stays on screen. From 0.12 the game
also reports the moment that a picture shows (fd_rdp_shown, in 256ths of a game
step) and where player 1 looks (fd_rdp_yaw). Movement is even when that moment
advances as fast as the refreshes do. Older versions show whole game steps.
From 0.17 on a picture counts when it goes on the screen, before when it was done,
and the game reports the refresh itself (fd_rdp_refresh). Fields are sampled about
when that happens. So one may see two new pictures after one with none. The first
of the two then gets the moment between.
"""
import collections,csv,statistics,sys
from pathlib import Path
SCENES={'solo':(846,1246),'four':(1010,1410),'quad':(410,810)}
def pictures(run,a,b):
    out=[]
    for i,r in enumerate(list(csv.DictReader(open(run/'state.csv')))[a-1:b]):
        n=int(r['fd_rdp_presents'])
        if out and n==out[-1][1]:continue
        t=int(r['fd_rdp_shown'])/256 if 'fd_rdp_shown' in r else int(r['gametic']);yaw=int(r.get('fd_rdp_yaw',0))
        i=int(r.get('fd_rdp_refresh',i))
        if out and n==out[-1][1]+2 and i>=out[-1][0]+2:
            out.append((i-1,n-1,(out[-1][2]+t)/2,(out[-1][3]+((yaw-out[-1][3]+2**31)%2**32-2**31)//2)%2**32))
        out.append((i,n,t,yaw))
    return out
def measure(folder,scene):
    a,b=SCENES[scene];held=collections.Counter();move=[];turn=[];n=0;t=0
    runs=sorted(Path(folder).glob(scene+'[+-]*'))
    for run in runs:
        p=pictures(run,a,b);rate=[]
        for x,y in zip(p,p[1:]):
            d=y[0]-x[0];held[d]+=1
            move.append(abs((y[2]-x[2])*60/35/d-1))
            rate.append(((y[3]-x[3]+2**31)%2**32-2**31)/65536/d)
        n+=p[-1][1]-p[0][1];t+=b-a+1
        # A turn that the stick holds for at least seven pictures
        for i in range(3,len(rate)-3):
            w=rate[i-3:i+4];m=statistics.median(w)
            if abs(m)>150 and all(v*m>0 for v in w):turn.append(abs(rate[i]/m-1))
    s=lambda e:[round(100*sum(x>1/3 for x in e)/len(e)),round(100*statistics.median(e))] if e else ['','']
    q=sum(held.values())
    return dict(scene=scene,runs=len(runs),fps=round(n/t*60,1),**{f'held_{k}':round(100*(held[k] if k<4 else sum(v for i,v in held.items() if i>=4))/q) for k in(1,2,3,4)},
                **dict(zip(('uneven_percent','median_error_percent'),s(move))),**dict(zip(('turn_uneven_percent','turn_median_error_percent'),s(turn))))
if __name__=='__main__':
    if len(sys.argv)<2:raise SystemExit(__doc__)
    w=None
    for folder in sys.argv[1:]:
        for scene in SCENES:
            r=dict(run=Path(folder).name,**measure(folder,scene))
            if not w:w=csv.DictWriter(sys.stdout,fieldnames=r,lineterminator='\n');w.writeheader()
            w.writerow(r)
