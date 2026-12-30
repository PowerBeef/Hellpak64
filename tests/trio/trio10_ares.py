"""Check a 3P shortcut capture with all controllers, then a missing port 3."""
from pathlib import Path
import csv,sys
def trace(path,fields,pads):
    d=Path(path)
    log=(d/'run.log').read_text()
    assert f'Fields {fields} outputs ' in log and f'ares v148 {pads} pads, 8388608 bytes RDRAM' in log
    with (d/'state.csv').open() as f:rows=[{k:int(v,16 if k=='crc32' else 10) for k,v in row.items()} for row in csv.DictReader(f)]
    assert len(rows)==fields and rows[-1]['field']==fields
    last=rows[-1]
    assert last['fd_pads']==3 and last['fd_mode']==2 and last['fd_rdp']==1 and last['audio_samples']>0
    assert not any(r['stage'] for r in rows if 40<=r['field']<=85)
    return rows
ready=trace(sys.argv[1],425,3)
assert not ready[-1]['paused'] and ready[-1]['gametic']>100 and ready[-1]['fd_rdp_shots']>0
for p in range(1,5):
    prefix=f'p{p}_'
    fire=spent=0
    for a,b in zip(ready,ready[1:]):
        if a['gametic']<=10:continue
        assert 0<=b['gametic']-a['gametic']<=12
        fire+=sum(b[prefix+'cmd'+str(t%12)]&1 for t in range(a['gametic'],b['gametic']))
        spent+=int(any(a[prefix+k]>b[prefix+k] for k in ('clip','shell','rocket','cell')))
    assert (fire>0)==(p<=3)
    if p<=3: assert spent>0
    print('P%d attack commands %d, sampled ammunition decreases %d'%(p,fire,spent))
missing=trace(sys.argv[2],265,2)
assert missing[-1]['paused'] and missing[-1]['inmenu'] and not any(r['gametic'] for r in missing)
print('FreeDM C-Up shortcut launched three players and waited for absent port 3.')
