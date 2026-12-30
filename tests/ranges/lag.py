#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Time from the look at the pads to the screen, in live play.

lag.py F64.z64 F64.elf OUT [SCENE...]     in the ares folder, scenes solo and four

The image needs the counters of fdpace.c: make N64_EXTRA_CFLAGS=-DFD_LAG. Set
CAL=1 for console costs.
"""
import csv,subprocess,sys
from pathlib import Path
sys.path.insert(0,'.')
import range as live
NAMES=('fd_lag_sum','fd_lag_count','fd_lag_most','fd_lag_missed')
WINDOW={'solo':(846,1246),'four':(1010,1410),'quad':(410,810)}
plain=live.symbols
def symbols(elf):
    table=plain(elf).rstrip('\n')
    lines=subprocess.run(['mips64-elf-nm',str(elf)],capture_output=True,text=True,check=True).stdout.splitlines()
    for n in NAMES:
        at=[l.split()[0] for l in lines if l.split()[-1]==n]
        if len(at)!=1:raise SystemExit(f'{n}: build with -DFD_LAG')
        table+=f'\n{n} {at[0]}'
    return table+'\n'
live.symbols=symbols
rom,elf,out=sys.argv[1:4]
for scene in sys.argv[4:] or ['solo','four']:
    sys.argv=['range.py',rom,elf,f'{out}/{scene}','-j','2','--only',scene]
    live.main()
    a,b=WINDOW[scene];lag=[];fps=[];most=0;missed=0
    for run in sorted(Path(out,scene).glob(scene+'*')):
        if not (run/'state.csv').exists():continue
        r=list(csv.DictReader(open(run/'state.csv')));x,y=r[a-1],r[b-1]
        gain=lambda k:int(y[k],0)-int(x[k],0)
        lag.append(gain('fd_lag_sum')*64/gain('fd_lag_count')/46875);fps.append(gain('fd_lag_count')*60/(b-a))
        missed+=gain('fd_lag_missed')
        most=max(most,int(y['fd_lag_most'],0)/46875)
    print(f'{scene}: {sum(lag)/len(lag):.1f} ms ({min(lag):.1f} to {max(lag):.1f}), longest {most:.1f}, {sum(fps)/len(fps):.1f} pictures a second, {missed} at another refresh than they were drawn for')
