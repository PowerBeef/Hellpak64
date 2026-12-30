#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Every song with random sound effects, mixed by the game and by an ideal mixer.
check.py [RDK_SOURCE]     needs gcc and numpy

Without the sources of the RDK, which has the MIDI player and the synthesizer,
it checks the stored results of the last run."""
import csv,re,subprocess,sys,tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
here=Path(__file__).resolve().parent;sys.path.insert(0,str(here))
from compare import compare
table=here/'0.14.csv'
def run(rdk):
    with tempfile.TemporaryDirectory() as tmp:
        tmp=Path(tmp)
        subprocess.run(['bash',here/'build.sh',rdk,tmp],check=True,stderr=subprocess.DEVNULL)
        subprocess.run([sys.executable,here/'prepare.py',here.parents[1]/'engine/filesystem/cart/music',tmp/'music'],check=True,stdout=subprocess.DEVNULL)
        def play(song):
            # Once through and five seconds into the repeat.
            length=int.from_bytes(song.read_bytes()[24:28],'little')/1000+5
            for name in ('mix','ideal'):
                r=subprocess.run([tmp/name,tmp/'music',song.name,tmp/f'{song.name}.{name}',str(length)],capture_output=True,text=True)
                if r.returncode:raise SystemExit(f'{song.name} {name}: {r.stderr}')
                if name=='mix':
                    used,missing=map(int,re.search(r'(\d+) bytes of samples, (\d+) missing',r.stderr).groups())
                    stretches=float(re.search(r'([\d.]+) stretches',r.stderr)[1])
            row=dict(song=song.stem,seconds=round(length),sample_bytes=used,missing=missing,stretches=stretches,**compare(tmp/f'{song.name}.mix',tmp/f'{song.name}.ideal'))
            for name in ('mix','ideal'):(tmp/f'{song.name}.{name}').unlink()
            return row
        with ThreadPoolExecutor(2) as pool:rows=list(pool.map(play,sorted((tmp/'music').glob('*.mid64'))))
    with open(table,'w',newline='') as f:
        w=csv.DictWriter(f,rows[0],lineterminator='\n');w.writeheader();w.writerows(rows)
rdk=Path(sys.argv[1]) if len(sys.argv)>1 else here.parents[1]/'sdk/rdk'
if (rdk/'src/audio').is_dir():run(rdk)
else:print('No RDK sources, checking the stored results.')
rows=[{k:v if k=='song' else float(v) for k,v in r.items()} for r in csv.DictReader(open(table))]
print(len(rows),'songs,',round(sum(r['seconds'] for r in rows)/60),'minutes')
print('noise at least',min(r['noise_db'] for r in rows),'dB below the sound; loudness of 46 ms within',max(r['level_db'] for r in rows),'dB')
print('samples in memory at most',int(max(r['sample_bytes'] for r in rows)),'bytes, median',int(sorted(r['sample_bytes'] for r in rows)[len(rows)//2]),'; stretches per block',round(sum(r['stretches'] for r in rows)/len(rows),1))
assert len(rows)==110 and not any(r['missing'] for r in rows) and min(r['noise_db'] for r in rows)>36 and max(r['level_db'] for r in rows)<.5
