"""Require the original Enhanced controller schedules for release comparisons."""
import hashlib,json,sys
from pathlib import Path

BASE_ROM='0e0659f07ff98dad73b797ddee60aec45c81343b1a476219412a73f90c56d43f'
BASE_ELF='b0aec7238f6843ae42e93436fc0bd9e347071e8d7874e89f8086f4bded2f0d14'
SCHEDULE='1c70c1f3dd6b3420cfc34db6af1d2f7db796404c10c0d91617a45f6e91f08863'

RESUME='1:42-60:DOWN 1:85-105:START'

def matched(previous,current):
    if previous['rom']!=BASE_ROM or previous['elf']!=BASE_ELF:
        raise ValueError('Expected the archived Nightshift 0.10 baseline ROM and ELF')
    if any(t.get('video')!='Enhanced' for t in (previous,current)):
        raise ValueError('Both release builds must use Enhanced')
    old=previous['scenes']
    if hashlib.sha256(json.dumps(old,sort_keys=True,separators=(',',':')).encode()).hexdigest()!=SCHEDULE:
        raise ValueError('0.10 baseline schedules changed')
    if len(current['scenes'])!=len(old):raise ValueError('Expected the full 15-scene suite')
    for a,b in zip(old,current['scenes']):
        # The setup menu gained a row in 0.10.1, so Resume takes another route.
        # That scene checks the restored state and is not part of any rate.
        if a['name']=='resume':a=dict(a,events=RESUME)
        if a!=b:raise ValueError('Changed controller schedule or settings in '+a['name'])
    return old

if __name__=='__main__':
    folder=Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parent
    pair=matched(*[json.loads((folder/key/'run.json').read_text()) for key in ('baseline','reference')])
    print('Matched',len(pair),'scenes and',sum(x['count'] for x in pair),'active fields')
