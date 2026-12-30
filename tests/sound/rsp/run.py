#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Play the RSP sound test: run.py ares|gopher64 NEW_FOLDER"""
import os,subprocess,sys
from pathlib import Path
sys.dont_write_bytecode=True
here=Path(__file__).resolve().parent;root=here.parents[2]
rom=here/'sound-test.z64';out=Path(sys.argv[2]).resolve();out.mkdir(parents=True)
sym=out/'watch.sym';sym.write_text('gametic 80000400\n')
if sys.argv[1]=='ares':
    env=dict(os.environ,ROM=str(rom),WATCH=str(sym),PADS='4',TIMEOUT='600',SERIAL='1',LP_NUM_THREADS='1')
    subprocess.run(['bash',str(root/'ares/play.sh'),str(out),'2400','0'],env=env,check=True,stdout=subprocess.DEVNULL)
else:
    sys.path.insert(0,str(root/'gopher64'))
    from play import play
    play(out,2400,0,[],rom,sym,4)
lines=[l for l in (out/'run.log').read_text(errors='replace').replace('\0','').splitlines() if l.startswith(('SOUND','TIME','END'))]
print('\n'.join(lines))
if lines[-1:]!=['END'] or ',0 samples differ,0 outside,' not in lines[0]:raise SystemExit('FAILED')
