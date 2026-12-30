#!/usr/bin/env python3
"""Checkpoint, respawn and option scenes in ares.

check.py ROM ELF NEW_FOLDER

Uses saves made the way 0.8 to 0.10 wrote them. POKE in the runner causes the
deaths and level exits. Prints one line per check and fails on the first miss.
"""
import csv,os,struct,subprocess,sys,zlib
from pathlib import Path
ARES=Path(__file__).resolve().parents[2]/'ares'
sys.dont_write_bytecode=True
sys.path.insert(0,str(ARES))
if len(sys.argv)!=4:raise SystemExit(__doc__)
from symbols import symbols
ROM,elf,OUT=(Path(p).resolve() for p in sys.argv[1:]);OUT.mkdir(parents=True)
nm={}
for l in subprocess.check_output(['mips64-elf-nm',str(elf)],text=True).splitlines():
    p=l.split()
    if len(p)==3:nm.setdefault(p[2],int(p[0],16))
base=symbols(elf)
P=nm['players']; H,ST,AR=32,4,36
extra={'autosave':nm['fd_autosave'],'safe_map':nm['safe_map'],'settings':nm['fd_settings'],'pstate':P+ST,'armor':P+AR,'usegamma':nm['usegamma'],'fdstage':nm['stage']}
(OUT/'w.sym').write_text(base+''.join(f'{k} {v:08x}\n' for k,v in extra.items() if k not in base))
probes=dict((l.split()[0],int(l.split()[1],16)) for l in base.splitlines())
assert probes['health']==P+H,(probes['health']-P)
def run(name,count,events,save=None,poke=(),snap=0,pads=1):
    d=OUT/name;d.mkdir()
    env=dict(os.environ,ROM=str(ROM),WATCH=str(OUT/'w.sym'),PADS=str(pads))
    if save is not None:
        f=OUT/(name+'.flash'); f.write_bytes(save); env['SAVE']=str(f)
    if poke:env['POKE']=','.join(f'{t}:{a:08x}:{v}' for t,a,v in poke)
    subprocess.run(['bash','play.sh',str(d),str(count),str(snap),*events.split()],cwd=ARES,env=env,check=True,stdout=subprocess.DEVNULL)
    rows=[{k:(int(v) if k!='crc32' else v) for k,v in r.items()} for r in csv.DictReader(open(d/'state.csv'))]
    return rows,(OUT/(name+'.flash')).read_bytes() if save is not None else None
def old(p1=None,p2=None,health=77,clip=46,gen=5):
    b=bytearray(128);b[0:8]=bytes([70,68,54,52,1,128,0,0]);b[8:12]=struct.pack('>I',gen)
    for m,r in enumerate((p1,p2)):
        if r:b[16+40*m:36+40*m]=bytes([1,r[0],r[1],2,health,25,1,0,0,2,0,7,0,clip,0,9,0,0,0,0])
    b[124:]=struct.pack('>I',zlib.crc32(bytes(b[:124])))
    return bytes(b)+b'\xff'*(131072-128)
def show(tag,ok,msg):
    print(('ok   ' if ok else 'FAIL ')+tag+': '+msg,flush=True)
    if not ok:raise SystemExit(1)
G=nm['gameaction'];blank=b'\xff'*131072
if __name__=='__main__':
    # Start on the title resumes a 0.10 save.
    r,f=run('resume_v1',330,'1:60-76:START',old(p1=(2,4)),snap=60)
    a=r[-1];show('Start resumes a 0.10 checkpoint',(a['gameepisode'],a['gamemap'],a['health'],a['clip'] if 'clip' in a else a['p1_clip'])==(2,4,77,46),f"E{a['gameepisode']}M{a['gamemap']} health {a['health']} clip {a['p1_clip']}")
    show('Loading writes nothing',f==old(p1=(2,4)),'chip unchanged')
    # Death on the checkpoint map restores the gear. Same scene, killed by hand.
    r,f=run('death',620,'1:60-76:START 1:440-456:A',old(p1=(2,4)),[(380,P+H,0),(380,P+ST,1)],snap=40)
    a=r[-1];show('Death on the checkpoint map',a['health']==77 and a['p1_clip']==46 and a['p1_shell']==9 and a['pstate']==0 and a['leveltime']<200,f"health {a['health']} clip {a['p1_clip']} shells {a['p1_shell']} state {a['pstate']} time {a['leveltime']}")
    # Death on a map entered without a checkpoint is a normal pistol start.
    r,f=run('death_plain',620,'1:60-76:START 1:440-456:A',blank,[(380,P+H,0),(380,P+ST,1)])
    a=r[-1];show('Death without a checkpoint',(a['health'],a['p1_clip'],a['p1_shell'])==(100,50,0),f"health {a['health']} clip {a['p1_clip']}")
    # New game over an occupied slot asks. Default keeps the save.
    ev='1:60-76:A 1:110-124:UP 1:140-154:UP 1:170-184:UP 1:200-214:START 1:260-276:%s'
    sv=old(p1=(1,5))
    r,f=run('keep',900,ev%'A'+' 1:600-612:A 1:660-672:A 1:720-732:A 1:780-792:A',sv,[(520,G,6)],snap=60)
    a=r[-1];show('Keep: next map does not save',f==sv and a['gamemap']==2 and a['autosave']==0,f"map {a['gamemap']} autosave {a['autosave']} chip {'same' if f==sv else 'CHANGED'}")
    r,f=run('replace',900,'1:60-76:A 1:110-124:UP 1:140-154:UP 1:170-184:UP 1:200-214:START 1:240-254:DOWN 1:280-296:A 1:600-612:A 1:660-672:A 1:720-732:A 1:780-792:A',sv,[(540,G,6)],snap=60)
    a=r[-1];page=f[65536:65536+128]
    show('Replace: next map saves',a['gamemap']==2 and page[4]==2 and page[16:19]==bytes([1,1,2]) and f[:128]==sv[:128],f"map {a['gamemap']} new page v{page[4]} E{page[17]}M{page[18]}")
    # Another episode must not touch this one.
    r,f=run('other_ep',330,'1:60-76:START',f)
    a=r[-1];show('Resume the new save',a['gamemap']==2,f"E{a['gameepisode']}M{a['gamemap']}")
    # Options from the pause menu survive a power cycle.
    r,f=run('options',760,'1:60-76:START 1:330-344:START 1:360-374:DOWN 1:390-404:A 1:420-430:RIGHT 1:440-450:DOWN 1:460-470:LEFT 1:480-490:DOWN 1:500-510:RIGHT 1:520-530:RIGHT 1:540-550:DOWN 1:560-570:A 1:580-590:DOWN 1:600-610:RIGHT 1:640-654:B 1:690-704:START',blank,snap=20)
    r2,_=run('options2',300,'1:60-76:START',f,snap=50)
    want=r[-1]['settings']&0xffffffff;got=r2[-1]['settings']&0xffffffff
    show('Options persist',want==got==0x09070200 and r2[-1]['usegamma']==2,f"{want:08x} then {got:08x}, gamma {r2[-1]['usegamma']}")
