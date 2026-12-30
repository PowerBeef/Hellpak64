#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Visit all 100 maps in ares with a test image.

run.py maps|views NEW_FOLDER [ares|gopher64]     build the image, run it, report
run.py report RUN.log [FILE.csv]                 report again

`maps` plays 48 game steps on each map and prints the time, the state of the
game and the picture of every step, and the memory that is left. `views` puts
the cameras at up to 16 places of each map, looks into four directions and draws
each view twice. SERIAL=1 output with CAL=1 counts console costs if ares was
built with ../console-cost."""
import collections,csv,os,re,shutil,subprocess,sys
from pathlib import Path
import statistics as st
sys.dont_write_bytecode=True
ROOT=Path(__file__).resolve().parents[2]
FLAG={'maps':'FD_ALL_MAPS','views':'FD_SWEEP'}
FIELDS={'maps':16000,'views':30000}
VIEW='map place turn x y angle cold cold_wait warm warm_wait pages_ms pages page_waits pieces page_waits2 stream_waits walls clips sprites floors'.split()
def build(kind,out):
    env={k:v for k,v in os.environ.items() if k!='MAKEFLAGS'}
    engine=out/'engine';shutil.copytree(ROOT/'engine',engine,ignore=shutil.ignore_patterns('build*','*.z64'))
    subprocess.run(['make','-C',str(engine),'-j'+os.getenv('JOBS','2'),'TEST=1','N64_EXTRA_CFLAGS=-D'+FLAG[kind]],check=True,env=env,
        stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    shutil.copy(engine/'F64-test.z64',out/'test.z64')
    names=subprocess.check_output(['mips64-elf-nm',str(engine/'build-test/F64-test.elf')],text=True)
    (out/'watch.sym').write_text(f"gametic {re.search(r'(\w+) . gametic',names)[1]}\n")
    shutil.rmtree(engine)
def run(kind,out,emulator='ares'):
    out=Path(out).resolve();out.mkdir(parents=True);build(kind,out)
    if emulator=='gopher64':
        sys.path.insert(0,str(ROOT/'gopher64'))
        from play import play
        play(out,FIELDS[kind],0,[],out/'test.z64',out/'watch.sym',4)
        return report(out/'run.log',None)
    env=dict(os.environ,ROM=str(out/'test.z64'),WATCH=str(out/'watch.sym'),PADS='4',TIMEOUT='7200',SERIAL='1')
    env.setdefault('LP_NUM_THREADS','1')
    subprocess.run(['bash',str(Path(os.getenv('ARES',ROOT/'ares')).resolve()/'play.sh'),str(out),str(FIELDS[kind]),'0'],env=env,check=True,stdout=subprocess.DEVNULL)
    return report(out/'run.log',None)
def lines(log):
    for l in re.finditer(r'(STEP|SCENE|HEAP|VIEW),[^\n\r]*|^END|CPU EXCEPTION[^\n]*|ASSERTION[^\n]*|I_Error[^\n]*',Path(log).read_text(errors='replace').replace('\0',''),re.M):yield l[0].split(',')
def late(v,share):
    v=sorted(v);return v[min(len(v)-1,int(share*len(v)))]
def report(log,save):
    views,steps,heap,ended,faults=[],collections.defaultdict(list),{},False,[]
    names={}
    for l in lines(log):
        if l[0]=='VIEW':views.append([l[1],*map(int,l[2:7])]+[int(x)/46875 for x in l[7:12]]+[int(x) for x in l[12:21][:9]]+[l[-1]])
        elif l[0]=='STEP':steps[int(l[1])].append([int(x)/46875 for x in l[3:7]]+l[10:12])
        elif l[0]=='SCENE':names[int(l[1])]=l[2]
        elif l[0]=='HEAP':heap[l[1]]=int(l[2])
        elif l[0]=='END':ended=True
        else:faults.append(','.join(l))
    if views:
        for title,q in(('one player',[v for v in views if v[0][:2]!='DM']),('four players',[v for v in views if v[0][:2]=='DM'])):
            if not q:continue
            print(f'{title}: {len(q)} pictures')
            for name,i in(('  drawing',8),('  drawing at once after a jump',6),('  of it, for textures',10)):
                t=[v[i] for v in q];print(f'{name}: mean {st.mean(t):.2f}, 95% within {late(t,.95):.2f}, longest {max(t):.2f} ms')
            print('  most walls %d, clips %d, sprites %d, floors %d, pages %d'%(*(max(v[i] for v in q) for i in(16,17,18,19)),max(v[11] for v in q)))
            print('  pictures that waited for a free page %d, for the command stream %d'%(sum(v[12]>0 for v in q),sum(v[15]>0 for v in q)))
        if save:
            w=csv.writer(open(save,'w'),lineterminator='\n');w.writerow(VIEW+['picture'])
            for v in views:w.writerow([round(x,3) if isinstance(x,float) else x for x in v])
    if steps:
        for title,want in(('one player',False),('four players',True)):
            t=[s[0]+s[1] for k,v in steps.items() if (names[k][:2]=='DM')==want for s in v[1:]]
            if t:print(f'{title}: mean {st.mean(t):.2f}, 95% within {late(t,.95):.2f}, longest {max(t):.2f} ms')
        if heap:print('least free memory: %d KB on %s'%(min(heap.values())//1024,min(heap,key=heap.get)))
        if save:
            w=csv.writer(open(save,'w'),lineterminator='\n');w.writerow('map step game draw wait out picture world'.split())
            for k in steps:
                for n,s in enumerate(steps[k]):w.writerow([names[k],n,*(round(x,3) for x in s[:4]),*s[4:]])
    print(len(names),'maps,','complete' if ended and len(names)==100 else 'NOT COMPLETE',*(f'\nFAULT {f}' for f in faults))
    return ended and not faults and len(names)==100
if __name__=='__main__':
    a=sys.argv[1:]
    if len(a) in(2,3) and a[0] in FLAG and a[2:] in([],['ares'],['gopher64']):sys.exit(not run(*a))
    elif len(a) in(2,3) and a[0]=='report':sys.exit(not report(a[1],a[2] if len(a)>2 else None))
    else:raise SystemExit(__doc__)
