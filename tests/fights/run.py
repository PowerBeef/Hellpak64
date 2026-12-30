#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Let a bot fight on the heaviest maps in ares, with a test image.

run.py fights NEW_FOLDER                         twelve fixed fights, one step per picture
run.py turns NEW_FOLDER [PLAYERS]                the fights again, each picture also in two halves
run.py live NEW_FOLDER PLAYERS [EVERY] [STEPS]   the real game loop, on every map or every EVERYth
run.py report RUN.log [OTHER.log]                report again, or compare two versions
run.py save FILE.csv VERSION RUN.log [...]       one line for each map

Set ARES to a copy of the ares folder with ../console-cost and CAL=1 to count
the costs of a console. Without them the times say little."""
import os,re,shutil,signal,statistics as st,subprocess,sys,time
from pathlib import Path
sys.dont_write_bytecode=True
ROOT=Path(__file__).resolve().parents[2]
TICKS=46875                                     # in a millisecond
REFRESH=TICKS*1001/60                           # an NTSC television's
def run(out,flags,fields):
    out=Path(out).resolve();out.mkdir(parents=True)
    env={k:v for k,v in os.environ.items() if k!='MAKEFLAGS'}
    engine=out/'engine';shutil.copytree(ROOT/'engine',engine,ignore=shutil.ignore_patterns('build*','*.z64'))
    subprocess.run(['make','-C',str(engine),'-j'+os.getenv('JOBS','2'),'TEST=1','N64_EXTRA_CFLAGS='+flags],check=True,env=env,
        stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    shutil.copy(engine/'F64-test.z64',out/'test.z64')
    names=subprocess.check_output(['mips64-elf-nm',str(engine/'build-test/F64-test.elf')],text=True)
    (out/'watch.sym').write_text(f"gametic {re.search(r'(\w+) . gametic',names)[1]}\n")
    shutil.rmtree(engine)
    env=dict(os.environ,ROM=str(out/'test.z64'),WATCH=str(out/'watch.sym'),PADS='4',TIMEOUT='7200',SERIAL='1')
    env.setdefault('LP_NUM_THREADS','1')
    p=subprocess.Popen(['bash',str(Path(os.getenv('ARES',ROOT/'ares')).resolve()/'play.sh'),str(out),str(fields),'0'],env=env,stdout=subprocess.DEVNULL,start_new_session=True)
    log=out/'run.log'
    while p.poll() is None:                     # how long it takes depends on the speed of the game
        time.sleep(2)
        if log.exists() and re.search(rb'^END|EXCEPTION|ASSERTION',log.read_bytes(),re.M):
            time.sleep(1);os.killpg(p.pid,signal.SIGTERM);p.wait()
    return report(out/'run.log')
def load(log):
    scenes,rows,ended,faults={},[],False,[]
    for m in re.finditer(r'(LIVE|STEP|SCENE),[^\n\r]*|^END|CPU EXCEPTION[^\n]*|ASSERTION[^\n]*|I_Error[^\n]*',Path(log).read_text(errors='replace').replace('\0',''),re.M):
        l=m[0].split(',')
        if l[0]=='STEP':rows.append((int(l[3])/TICKS,int(l[4])/TICKS,l[10],l[11]))
        elif l[0]=='LIVE':rows.append(tuple(map(int,l[1:8])))
        elif l[0]=='SCENE':scenes[l[2]]=rows;rows=[]
        elif l[0]=='END':ended=True
        else:faults.append(m[0])
    return scenes,ended,faults
def since(a,b):return ((a-b+2**31)%2**32-2**31)/TICKS
def share(v,p):v=sorted(v);return v[min(len(v)-1,int(p*len(v)))]
def live(rows):
    """Pictures and fresh views in a second, and how old the picture's buttons are on the screen"""
    shown,last=[],None
    for r in rows:
        n=(r[5]+round(REFRESH))%2**32
        while last is not None and since(n,last)<8:n=(n+round(REFRESH))%2**32
        last=n;shown.append(n)
    use=range(20,len(rows));time=since(shown[-1],shown[20])/1000
    delay=[since(shown[i],rows[i][0]) for i in use]
    panes=[rows[i][6]>>8&3 or 3 for i in use]
    return dict(rate=len(delay)/time,views=[sum(bool(p&b) for p in panes)/time for b in(1,2)],turns=sum(p!=3 for p in panes)/len(panes),
        delay=st.mean(delay),late=share(delay,.95),work=st.mean(since(rows[i][2],rows[i][0]) for i in use))
def report(log,other=None):
    a,ended,faults=load(log);b=load(other)[0] if other else {}
    fixed=len(next(iter(a.values()))[0])==4;means=[]
    for name,rows in a.items():
        if len(rows)<60:print(f'{name:6} only {len(rows)} pictures');continue
        if fixed:
            draw=[r[1] for r in rows];line=f'{name:6} drawing {st.mean(draw):5.2f} ms, longest {max(draw):5.1f}, game step {st.mean(r[0] for r in rows):5.2f}';mean=[st.mean(draw)]
            if name in b:
                w=b[name];t=st.mean(r[1] for r in w);n=min(len(w),len(rows))
                line+=f' | {t:5.2f} ({100*(t/mean[0]-1):+.1f}%), pictures that differ {sum(rows[i][2]!=w[i][2] for i in range(n))}, worlds {sum(rows[i][3]!=w[i][3] for i in range(n))}';mean+=[t]
        else:
            q=live(rows);line=f"{name:6} {q['rate']:4.1f} pictures a second, each view {q['views'][0]:4.1f} {q['views'][1]:4.1f}, in turns {100*q['turns']:3.0f}%, delay {q['delay']:4.1f} ms, 95% within {q['late']:4.1f}"
            mean=[q['rate'],st.mean(q['views']),q['delay']]
            if name in b and len(b[name])>=60:w=live(b[name]);line+=f" | {w['rate']:4.1f}, views {st.mean(w['views']):4.1f}, delay {w['delay']:4.1f}";mean+=[w['rate'],st.mean(w['views']),w['delay']]
        print(line);means.append(mean)
    width=max(map(len,means));full=[m for m in means if len(m)==width]
    print(len(means),'maps, means:',*(f'{st.mean(c):.2f}' for c in zip(*full)),'complete' if ended else 'NOT COMPLETE',*(f'\nFAULT {f}' for f in faults))
    return ended and not faults
def save(file,runs):
    with open(file,'w') as f:
        for n,(version,log) in enumerate(runs):
            scenes,ended,faults=load(log);assert ended and not faults,log
            for name,rows in scenes.items():
                if len(rows)<60:continue
                if len(rows[0])==4:q=dict(draw=st.mean(r[1] for r in rows),longest=max(r[1] for r in rows),step=st.mean(r[0] for r in rows))
                else:
                    q=live(rows);u,l=q.pop('views');q=dict(rate=q['rate'],upper=u,lower=l,turns=q['turns'],delay=q['delay'],late=q['late'])
                if not n and f.tell()==0:f.write('version,map,'+','.join(q)+'\n')
                f.write(f'{version},{name},'+','.join(f'{v:.3f}' for v in q.values())+'\n')
    return True
if __name__=='__main__':
    a=sys.argv[1:]
    if len(a)==2 and a[0]=='fights':sys.exit(not run(a[1],'-DFD_FIGHTS=1',20000))
    elif len(a) in(2,3) and a[0]=='turns':sys.exit(not run(a[1],'-DFD_FIGHTS=1 -DFD_TURNS -DFD_FIGHT_PLAYERS='+(a[2] if len(a)>2 else '4'),30000))
    elif len(a) in(3,4,5) and a[0]=='live':
        every,steps=a[3] if len(a)>3 else '1',a[4] if len(a)>4 else '600'
        sys.exit(not run(a[1],f'-DFD_LIVE={steps} -DFD_LIVE_PLAYERS={a[2]} -DFD_LIVE_EVERY={every}',(100//int(every)+1)*(int(steps)*2+600)))
    elif len(a) in(2,3) and a[0]=='report':sys.exit(not report(*a[1:]))
    elif len(a)>3 and len(a)%2==0 and a[0]=='save':save(a[1],zip(a[2::2],a[3::2]))
    else:raise SystemExit(__doc__)
