#!/usr/bin/env python3
"""Play a four-pad tap sequence using the supplied ares frontend and matching ELF.

Pass the path to the ares tools directory, engine folder, and empty output path.
The runner reads memory but never writes to game RAM.
"""
from pathlib import Path
import argparse,csv,os,subprocess
p=argparse.ArgumentParser(description=__doc__)
p.add_argument('ares',type=Path)
p.add_argument('engine',type=Path)
p.add_argument('output',type=Path)
a=p.parse_args()
out=a.output.resolve()
out.mkdir(parents=True,exist_ok=True)
elf=(a.engine/'build/F64.elf').resolve()
rom=(a.engine/'F64.z64').resolve()
s={x[2]:int(x[0],16) for x in (l.split() for l in subprocess.check_output(['mips64-elf-nm',elf],text=True).splitlines()) if len(x)==3}
watch=out/'pads.sym'
with watch.open('w') as f:
    for k in ['inmenu','gametic','fd_pads']:
        print(k,'%08x'%s[k],file=f)
    for k in ('fd_pad_actions','fd_pad_short'):
        for i in range(4):
            print(k+str(i+1),'%08x'%(s[k]+i*4),file=f)
events='1:42-60:UP 1:85-105:A 1:130-147:DOWN 1:165-184:DOWN 1:205-224:LEFT 1:250-270:START'.split()
# One-field fire, use and weapon taps across 35 Hz boundaries. A full release
# is supplied between all actions. A fourth-player tap should open pause once.
for j,t in enumerate(range(420,550,7)):
    for i in range(4):
        events.append('%d:%d-%d:%s'%(i+1,t,t,['Z','A','CU','CD'][(i+j)%4]))
events+=['4:568-568:START','1:610-624:B']
subprocess.run([(a.ares/'play.sh').resolve(),out,'665','0',*events],env=dict(os.environ,ROM=str(rom),PADS='4',WATCH=str(watch),LP_NUM_THREADS='1'),check=True)
rows=list(csv.DictReader((out/'state.csv').open()))
assert len(rows)==665
last=rows[-1]
assert int(last['fd_pads'])==4 and int(last['gametic'])>0
for i in range(1,5):
    n=int(last['fd_pad_actions'+str(i)])
    tap=int(last['fd_pad_short'+str(i)])
    print('P%d  action samples %d / taps released by tick %d'%(i,n,tap))
    assert n==19+(i==4) and 0<tap<=n
assert all(int(r['inmenu'])==1 for r in rows[586:610])
assert int(last['inmenu'])==0
print('All 76 one-field action samples and P4 pause delivered once. P1 resumed.')
