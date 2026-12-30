#!/usr/bin/env python3
"""Play the console test ROM in an emulator and keep its log.

run.py ROM ELF ares|gopher64 NEW_FOLDER

Build the ROM with `make -C engine TEST=1`. It takes no input and stops by
itself after eight scenes. ares/ or gopher64/ must be built first.
"""
import os,re,subprocess,sys
from pathlib import Path
sys.dont_write_bytecode=True
ROOT=Path(__file__).resolve().parents[2]
FIELDS=7000
def run(rom,elf,emulator,out):
    rom,out=Path(rom).resolve(),Path(out).resolve();out.mkdir(parents=True)
    sym=out/'watch.sym'
    names=subprocess.check_output(['mips64-elf-nm',str(elf)],text=True)
    sym.write_text(f"gametic {re.search(r'(\w+) . gametic',names)[1]}\n")
    if emulator=='ares':
        env=dict(os.environ,ROM=str(rom),WATCH=str(sym),PADS='4',TIMEOUT='1200',SERIAL='1')
        for k in('SAVE','PAL','NO_PAK','POKE','PCM','RAW','RECORD'):env.pop(k,None)
        env.setdefault('LP_NUM_THREADS','1')
        subprocess.run(['bash',str(ROOT/'ares/play.sh'),str(out),str(FIELDS),'0'],env=env,check=True,stdout=subprocess.DEVNULL)
    else:
        sys.path.insert(0,str(ROOT/'gopher64'))
        from play import play
        play(out,FIELDS,0,[],rom,sym,4)
    text=(out/'run.log').read_text(errors='replace').replace('\0','')
    lines=[m[0] for m in re.finditer(r'(STEP|SCENE|PHASE|WRITE),[^\n\r]*|^END',text,re.M)]
    (out/'result.csv').write_text('\n'.join(lines)+'\n')
    if lines[-1:]!=['END']:raise SystemExit('The test did not finish. See '+str(out/'run.log'))
if __name__=='__main__':
    if len(sys.argv)!=5 or sys.argv[3] not in('ares','gopher64'):raise SystemExit(__doc__)
    run(*sys.argv[1:])
