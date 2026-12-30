#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Summarize a console test that ran with console costs.

report.py RUN.log [--save FILE.csv]   or   report.py --compare OLD.csv NEW.csv

Prints milliseconds per picture: the game step, drawing, the part of it that
waits for the RDP, what the RDP still does after that, and how long it is busy
with the indexed canvas and with the output (scaling, light, halos). Last comes
the time of a picture in play. Up to 0.16 the game step overlapped with the end of
the picture before, so it is drawing and the longer of the two. From 0.17 on the
RDP draws all of the output itself and works ahead, so it is game step and drawing.
"""
import collections,csv,sys
NAMES=['4P DM01','4P DM08','4P DM11','4P DM18','1P E1M1','1P E3M9','1P P2 M11','1P P2 M26']
HEAD=['scene','step','game','draw','wait','out','rdp_canvas','rdp_output','world']
def read(log):
    last=before=None;rows=[]
    for line in open(log,'rb'):
        line=line.decode('latin1')
        i=line.find('RDPC,')
        if i>=0:
            v=line[i+5:].strip().split(',')
            if len(v) in(35,37):last=[int(x) for x in v[:7]]
        i=line.find('STEP,')
        if i<0:continue
        f=line[i+5:].strip().split(',')
        if len(f)<11 or last is None:continue
        # The first picture of a scene also covers loading the map.
        if int(f[1]) and before:
            busy=[(a-b)/62500 for a,b in zip(last,before)]
            rows.append([int(f[0]),int(f[1]),*(round(int(x)/46875,3) for x in f[2:6]),round(sum(busy[:3]),3),round(sum(busy[3:]),3),f[10]])
        before=last
    assert len(rows)==8*143,f'{len(rows)} steps'
    return rows
def load(name):
    r=list(csv.reader(open(name)));assert r[0]==HEAD
    return [[int(x[0]),int(x[1]),*map(float,x[2:8]),x[8]] for x in r[1:]]
def mean(rows,scenes):
    q=[r for r in rows if r[0] in scenes]
    ahead=sum(r[6] for r in rows)<len(rows)/2          # hardly any 8-bit canvas
    return [sum(r[i] for r in q)/len(q) for i in range(2,8)]+[sum(r[3]+(r[2] if ahead else max(r[2],r[5])) for r in q)/len(q)]
def show(rows):
    print(f"{'':11}"+''.join(f'{h:>11}' for h in HEAD[2:8]+['picture']))
    for label,s in [(n,[i]) for i,n in enumerate(NAMES)]+[('4 players',range(4)),('1 player',range(4,8))]:
        print(f'{label:11}'+''.join(f'{x:11.2f}' for x in mean(rows,s)))
if __name__=='__main__':
    if len(sys.argv)<2:raise SystemExit(__doc__)
    if sys.argv[1]=='--compare':
        a,b=load(sys.argv[2]),load(sys.argv[3])
        assert [(r[0],r[1],r[8]) for r in a]==[(r[0],r[1],r[8]) for r in b],'Different game states'
        for x in(a,b):show(x)
    else:
        rows=read(sys.argv[1])
        if '--save' in sys.argv:
            with open(sys.argv[sys.argv.index('--save')+1],'w') as f:
                w=csv.writer(f,lineterminator='\n');w.writerow(HEAD);w.writerows(rows)
        show(rows)
