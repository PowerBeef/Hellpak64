#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The means of the stored fights, as the documents name them."""
import csv,statistics as st
from pathlib import Path
HERE=Path(__file__).resolve().parent
def load(name):
    r={}
    for x in csv.DictReader(open(HERE/f'{name}.csv')):r.setdefault(x['version'],{})[x['map']]={k:float(v) for k,v in x.items() if k not in('version','map')}
    return r
def means(name):
    """Of the maps that both versions played"""
    r=load(name);both=[m for m in r['0.19'] if m in r['0.20']]
    return both,{v:{k:st.mean(r[v][m][k] for m in both) for k in r[v][both[0]]} for v in r}
def main():
    maps,m=means('fights');assert len(maps)==12
    print('Fixed fights: drawing takes',*(f"{v} {x['draw']:.2f} ms" for v,x in m.items()))
    for name,title in(('arenas','Four players'),('campaign','One player')):
        maps,m=means(name)
        for v,x in m.items():print(f"{title}, {len(maps)} maps, {v}: {x['rate']:.1f} pictures a second, each view {(x['upper']+x['lower'])/2:.1f}, delay {x['delay']:.1f} ms")
        old,new=m['0.19'],m['0.20'];assert new['delay']<old['delay'] and new['upper']>=old['upper']-1,name
if __name__=='__main__':main()
