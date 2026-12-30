#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Save on a chip that takes its time, and listen for gaps in the sound.

gap.py ROM ELF NEW_FOLDER [MS]

ares erases at once. In a copy of the ares folder, apply slow-chip.patch (patch
-d ares -p1), touch ares/ares/n64/n64.cpp, run make and set ARES to that folder.
The scene starts a new game, leaves E1M1 and saves when E1M2 begins."""
import csv,itertools,os,re,subprocess,sys
from pathlib import Path
sys.dont_write_bytecode=True
ROOT=Path(__file__).resolve().parents[2];ARES=Path(os.getenv('ARES',ROOT/'ares')).resolve()
sys.path.insert(0,str(ROOT/'ares'))
from audio_check import inspect
from symbols import symbols
if len(sys.argv) not in(4,5):raise SystemExit(__doc__)
rom,elf,out=(Path(p).resolve() for p in sys.argv[1:4]);ms=int(sys.argv[4]) if len(sys.argv)>4 else 500
out.mkdir(parents=True)
names=dict((p[2],p[0]) for p in (l.split() for l in subprocess.check_output(['mips64-elf-nm',str(elf)],text=True).splitlines()) if len(p)==3)
(out/'w.sym').write_text(symbols(elf));(out/'chip.flash').write_bytes(b'\xff'*131072)
env=dict(os.environ,ROM=str(rom),WATCH=str(out/'w.sym'),PADS='1',SAVE=str(out/'chip.flash'),PCM=str(out/'audio.s16'),ERASE_MS=str(ms),POKE=f"540:{names['gameaction']}:6")
events='1:60-76:A 1:110-124:UP 1:140-154:UP 1:170-184:UP 1:200-214:START 1:600-612:A 1:660-672:A 1:720-732:A 1:780-792:A'
subprocess.run(['bash','play.sh',str(out),'1100','0',*events.split()],cwd=ARES,env=env,check=True,stdout=subprocess.DEVNULL)
rows=list(csv.DictReader(open(out/'state.csv')))
first=next(i for i,r in enumerate(rows) if r['gamemap']=='2')+20
heard=inspect(out/'audio.s16',int(rows[first]['audio_samples']),int(rows[-1]['audio_samples']))
erased=re.findall(r'FLASH erased page \d+ after ([\d.]+) ms, (\d+) commands ignored',(out/'run.log').read_text(errors='replace'))
chip=(out/'chip.flash').read_bytes()
print(f"erased after {erased or 'no time, not a slow chip'}, longest silence {heard['longest_zero_ms']} ms, checkpoint of map {chip[18] if chip[:4]==b'FD64' else None}, last step {rows[-1]['gametic']}")
raise SystemExit(not(erased and all(n=='0' for _,n in erased) and heard['longest_zero_ms']<5 and chip[:4]==b'FD64' and chip[18]==2))
