#!/usr/bin/env python3
"""Repeat the live movement scenes with every input a few fields early or late.

range.py ROM ELF NEW_FOLDER [--emulator ares|gopher64] [-j JOBS]

One live run is a single sample: a press that lands one field later can change
the fight. Report the range over several shifts, not one figure.
"""
import argparse,concurrent.futures,csv,os,subprocess,sys
from pathlib import Path
HERE=Path(__file__).resolve().parent
sys.path.insert(0,str(HERE))
import perf
from benchmark import paired
from scenes import SCENES
from symbols import symbols
SHIFTS=(-4,-2,0,2,4)
def moved(events,k,start):
    # Leave the menu presses alone so that every run starts the same match.
    out=[]
    for e in events.split():
        pad,span,keys=e.split(':');a,b=map(int,span.split('-'))
        if a>=start:a+=k;b+=k
        out.append(f'{pad}:{a}-{b}:{keys}')
    return out
def main():
    ap=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('rom',type=Path);ap.add_argument('elf',type=Path);ap.add_argument('out',type=Path)
    ap.add_argument('--emulator',choices=['ares','gopher64'],default='ares');ap.add_argument('-j',type=int,default=2);ap.add_argument('--only')
    o=ap.parse_args();o.out=o.out.resolve();o.out.mkdir(parents=True)
    sym=o.out/'f64.sym';sym.write_text(symbols(o.elf))
    door=next(s for s in SCENES if s['name']=='door')
    quad=next(s for s in SCENES if s['name']=='quad')
    jobs=[(name,k,moved(s['events'],k,start),s['count'],s['pads'],a,b)
          for name,s,start,a,b in [('door',door,130,150,810),('solo',paired(1),800,846,1246),('four',paired(4),1000,1010,1410),('quad',quad,430,410,810)] for k in SHIFTS]
    jobs=[j for j in jobs if not o.only or j[0]==o.only]
    def run(j):
        name,k,events,count,pads,a,b=j
        d=o.out/f'{name}{k:+d}'
        if o.emulator=='ares':
            d.mkdir()
            env=dict(os.environ,ROM=str(o.rom.resolve()),WATCH=str(sym),PADS=str(pads))
            for x in('SAVE','PAL','NO_PAK','POKE','SERIAL'):env.pop(x,None)
            subprocess.run(['bash',str(HERE/'play.sh'),str(d),str(count),'0',*events],env=env,check=True,stdout=subprocess.DEVNULL)
        else:
            sys.path.insert(0,str(HERE.parent/'gopher64'))
            from play import play
            play(d,count,0,events,o.rom.resolve(),sym,pads)
        rows=perf.read(d/'state.csv');m=perf.measure(name,rows,1 if name=='door' else pads,'Enhanced','movement',a,b)
        c=perf.cadence(rows[a-1:b])
        return dict(scene=name,shift=k,fps=m['fps'],low=m['min_fps_120vi'],p95_ms=c['p95_ms'],max_ms=c['maximum_ms'])
    with concurrent.futures.ThreadPoolExecutor(o.j) as pool:rows=list(pool.map(run,jobs))
    with open(o.out/'range.csv','w') as f:
        w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
    for name in('door','solo','four','quad'):
        r=[x for x in rows if x['scene']==name]
        if not r:continue
        g=lambda k:f"{min(x[k] for x in r):.2f} to {max(x[k] for x in r):.2f}"
        print(f"{name}: {g('fps')} fps, slowest two seconds {g('low')}, 95th percentile {g('p95_ms')} ms, longest {g('max_ms')} ms")
if __name__=='__main__':main()
