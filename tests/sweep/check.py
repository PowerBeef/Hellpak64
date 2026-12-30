#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the stored results of the two tests that visit all maps.

check.py                      the results in this folder
check.py --same A.log B.log   do two runs of `maps` show the same pictures?
"""
import csv,statistics as st,sys
from pathlib import Path
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
from run import late,lines
# drawsegs, clip entries, vissprites and visplanes that there is room for in each of
# the two halves that split views use
ROOM={'walls':320,'clips':5120,'sprites':144,'floors':128}
def steps(log):return {(int(l[1]),int(l[2])):l[10:12] for l in lines(log) if l[0]=='STEP'}
if sys.argv[1:2]==['--same']:
    a,b=map(steps,sys.argv[2:])
    differ=[k for k in a if a[k]!=b.get(k)]
    print(len(a),'pictures,',len(differ),'differ')
    raise SystemExit(len(a)!=4800 or len(b)!=4800 or bool(differ))
maps=list(csv.DictReader(open(HERE/'0.19-maps.csv')))
assert len(maps)==4800 and len({r['map'] for r in maps})==100
other=list(csv.DictReader(open(HERE/'0.19-maps-gopher64.csv')))
assert [(r['map'],r['step'],r['picture'],r['world']) for r in maps]==[(r['map'],r['step'],r['picture'],r['world']) for r in other]
views=list(csv.DictReader(open(HERE/'0.19-views.csv')))
assert len({r['map'] for r in views})==100
for k,n in ROOM.items():
    most=max(int(r[k]) for r in views);assert most<n,(k,most)
t=[float(r['warm']) for r in views if r['map'][:2]!='DM'];q=[float(r['warm']) for r in views if r['map'][:2]=='DM']
print(f'100 maps with 48 pictures each agree between ares and Gopher64.')
print(f'{len(views)} views: drawing takes {st.mean(t):.1f} ms with one player, 95% within {late(t,.95):.1f}, and {st.mean(q):.1f} ms with four, 95% within {late(q,.95):.1f}. No pool of the renderer is full.')
