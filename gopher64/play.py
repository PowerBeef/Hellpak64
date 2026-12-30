"""Run one scripted scene in the traced Gopher64 build. Same arguments as ares/play.sh:
play.py OUT FIELDS SNAP [events]   with ROM, WATCH, PADS, SAVE in the environment."""
import hashlib,os,shutil,subprocess,sys,time
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
from bk2 import log
HERE=Path(__file__).resolve().parent
def play(out,fields,snap,events,rom,watch,pads=1,save=None,seed=1,extra=()):
    out=Path(out).resolve();out.mkdir(parents=True,exist_ok=True)
    home=out/'home';shutil.rmtree(home,ignore_errors=True)
    saves=home/'data/gopher64/saves'
    saves.mkdir(parents=True);(home/'run').mkdir(mode=0o700)
    (out/'input.txt').write_text(log(events,pads,fields+400))
    env=dict(os.environ,HOME=str(home),XDG_DATA_HOME=str(home/'data'),XDG_CONFIG_HOME=str(home/'config'),
             XDG_CACHE_HOME=str(home/'cache'),XDG_RUNTIME_DIR=str(home/'run'),SDL_AUDIODRIVER='dummy',
             LP_NUM_THREADS='1',G64_TRACE=str(out),G64_WATCH=str(watch),G64_FIELDS=str(fields),G64_SNAP=str(snap))

    b=Path(rom).read_bytes();digest=hashlib.sha256(b).hexdigest().upper()
    if save is not None:
        name=b[0x20:0x34].decode('latin1').replace('\0','').strip()
        for n in (f'{name}-{digest}.fla',):(saves/n).write_bytes(save)
    cmd=['xvfb-run','-a','-s','-screen 0 640x480x24',str(HERE/'src/target/release/gopher64'),
         '--disable-speed-limiter','--rng-seed',str(seed),'--bk2-input-log',str(out/'input.txt'),*extra,str(rom)]
    with open(out/'run.log','w') as f:
        r=subprocess.run(cmd,env=env,stdout=f,stderr=subprocess.STDOUT,timeout=1200)
    got=[p for p in saves.glob('*.fla')]
    data=got[0].read_bytes() if got else None
    if not (out/'state.csv').stat().st_size:raise RuntimeError((out/'run.log').read_text()[-800:])
    return data
if __name__=='__main__':
    a=sys.argv
    s=os.environ.get('SAVE');s=Path(s).read_bytes() if s else None
    t=time.time()
    d=play(a[1],int(a[2]),int(a[3]),a[4:],os.environ['ROM'],os.environ['WATCH'],int(os.environ.get('PADS',1)),s)
    print(round(time.time()-t,1),'s, save',len(d) if d else None)
