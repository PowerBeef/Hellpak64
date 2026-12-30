#!/usr/bin/env python3
"""Capture each checked live tic once from a diagnostic ROM."""
import argparse,os,sys,subprocess,hashlib
from pathlib import Path
sys.dont_write_bytecode=True
HERE=Path(__file__).resolve().parent
HEADER='ready step pixels hud gametic leveltime prng rng views split_count mobjs_hash mobjs thinkers sectors_hash sectors map'.split()
ACTOR='x y z yaw eye health armor state weapon pending bullets shells cells rockets fwd side turn buttons refire damage'.split()
def names():
    return HEADER+[f'p{n}_{k}' for n in range(1,5) for k in ACTOR]
def capture(out,host):
    elf=out/'engine/build/F64.elf'
    rom=out/'engine/F64.z64'
    rows=subprocess.check_output(['mips64-elf-nm','-aS',str(elf)],text=True).splitlines()
    table={}
    for line in rows:
        words=line.split()
        if len(words)!=4 or words[2] not in 'BbDdGgSsRr':continue
        addr,size,_,name=words
        if name=='proof' or (name.startswith('fd_rdp_') and name.isidentifier() and int(size,16)==4):
            if name in table:raise ValueError('Ambiguous '+name)
            table[name]=(int(addr,16),int(size,16))
    base,length=table.pop('proof')
    if length!=4*len(names()):raise ValueError('Probe layout mismatch')
    original=(out/'rom.sha256').read_text()
    for p in (rom,elf):
        if hashlib.sha256(p.read_bytes()).hexdigest() not in original:raise ValueError(f'Input changed {p}')
    sym=out/'f64.sym'
    sym.write_text(''.join(f'{k} {base+4*j:08x}\n' for j,k in enumerate(names()))+
                   ''.join(f'{k} {v[0]:08x}\n' for k,v in sorted(table.items())))
    env=dict(os.environ,ROM=str(rom),PADS='4',LP_NUM_THREADS='1',WATCH=str(sym),TIMEOUT='1200')
    for k in ('SAVE','NO_PAK','PAL','PCM','RAW','RECORD'):env.pop(k,None)
    target=out/'trace'
    target.mkdir()
    subprocess.run([host/'play.sh',target,'1600','0'],env=env,cwd=host,check=True)
    for p in (rom,elf):
        if hashlib.sha256(p.read_bytes()).hexdigest() not in original:raise ValueError(f'Input changed {p}')
    print('Finished',out)
if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('folder',type=Path)
    ap.add_argument('--host',type=Path,default=HERE/'host')
    args=ap.parse_args()
    capture(args.folder.resolve(),args.host.resolve())
