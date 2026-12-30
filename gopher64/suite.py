#!/usr/bin/env python3
"""Run the ares benchmark scenes in Gopher64 and print the same rates.

suite.py ROM ELF NEW_FOLDER [scene ...] [-j JOBS] [--shift FIELDS]

Gopher64 charges time for every RDP rectangle and scanline, which ares does not.
Its figures are a model as well, so read them next to those from ares.
"""
import argparse,concurrent.futures,hashlib,json,re,sys
from pathlib import Path
HERE=Path(__file__).resolve().parent
sys.dont_write_bytecode=True
sys.path[:0]=[str(HERE),str(HERE.parent/'ares')]
from play import play
from symbols import symbols
import benchmark,perf,scenes

def rates(root):
    return [dict(r) for r in perf.windows(root)]
def main():
    ap=argparse.ArgumentParser(description=__doc__,formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('rom');ap.add_argument('elf');ap.add_argument('out',type=Path);ap.add_argument('only',nargs='*')
    ap.add_argument('-j',type=int,default=2);ap.add_argument('--shift',type=int,default=0)
    o=ap.parse_args();o.out.mkdir(parents=True)
    (o.out/'f64.sym').write_text(symbols(o.elf))
    jobs=[benchmark.paired(1),benchmark.paired(4)]+scenes.RDP_SCENES+scenes.SCENES
    # These two depend on switches of the ares runner.
    jobs=[j for j in jobs if j['name'] not in('pal','missing') and (not o.only or j['name'] in o.only)]
    (o.out/'run.json').write_text(json.dumps(dict(video='Enhanced',scenes=jobs,shift=o.shift,
        rom=hashlib.sha256(Path(o.rom).read_bytes()).hexdigest()),indent=2)+'\n')
    def moved(e):return re.sub(r':(\d+)-(\d+):',lambda m:f":{int(m[1])+o.shift}-{int(m[2])+o.shift}:",e)
    def one(j):
        save=b'\xff'*131072 if j['name']=='checkpoint' else (o.out/'p2.flash').read_bytes() if j['name']=='resume' else None
        d=play(o.out/j['name'],j['count'],j['interval'],moved(j['events']).split(),o.rom,o.out/'f64.sym',j['pads'],save,
               extra=['--disable-expansion-pak','true'] if j.get('no_pak') else [])
        if j['name']=='checkpoint':(o.out/'p2.flash').write_bytes(d)
    with concurrent.futures.ThreadPoolExecutor(o.j) as pool:
        list(pool.map(one,[j for j in jobs if j['name']!='resume']))
    for j in jobs:
        if j['name']=='resume':one(j)
    for r in rates(o.out):
        print(f"{r['scene']:12}{r['first_field']:5}-{r['last_field']:<5}{r['players']}P {r['fps']:6.2f} fps, low {r['min_fps_120vi']:.2f}")
if __name__=='__main__':main()
