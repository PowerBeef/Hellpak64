#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""compare.py OLD.log NEW.log OLD NEW OUT.csv: two versions on all maps, from the
logs of `run.py maps`. The time of a picture is its drawing and the longer of the
game step and what the RDP still does after it. From 0.17 on the RDP works ahead,
so it is the game step and the drawing."""
import csv,statistics as st,sys
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from run import lines
def load(log,version):
    ahead=int(version.split('.')[1])>=17
    r=[{} for _ in range(100)]
    for l in lines(log):
        if l[0]=='STEP':t=[int(x)/46875 for x in l[3:7]];r[int(l[1])][int(l[2])]=(t[1]+(t[0] if ahead else max(t[0],t[3])),l[10],l[11])
    assert all(len(m)==48 for m in r);return r
names=[f'E{e}M{m}' for e in range(1,5) for m in range(1,10)]+[f'MAP{m:02}' for m in range(1,33)]+[f'DM{m:02}' for m in range(1,33)]
a,b=sys.argv[3:5];old,new=load(sys.argv[1],a),load(sys.argv[2],b);change=[]
with open(sys.argv[5],'w') as f:
    w=csv.writer(f,lineterminator='\n');w.writerow(['map','players','pictures','same_world','same_picture',f'ms_{a}',f'ms_{b}'])
    for n,x,y in zip(names,old,new):
        t=[st.mean(v[0] for v in m.values()) for m in(x,y)];change.append((t[1]/t[0]-1,n,*t))
        w.writerow([n,4 if n[:2]=='DM' else 1,48,*(sum(x[k][i]==y[k][i] for k in x) for i in(2,1)),*(round(v,3) for v in t)])
change.sort();print('change in time from %+.1f%% (%s) to %+.1f%% (%s), median %+.1f%%'%(100*change[0][0],change[0][1],100*change[-1][0],change[-1][1],100*st.median(c[0] for c in change)))
for label,want in(('one player',False),('four players',True)):
    q=[c for c in change if (c[1][:2]=='DM')==want];print(label,'%.2f -> %.2f ms'%(st.mean(c[2] for c in q),st.mean(c[3] for c in q)))
