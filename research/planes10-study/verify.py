"""Offline verification of the plane trials against the captured 0.9 replay."""
from pathlib import Path as P
from parse import read_rows, names, timings, encoded

here=P(__file__).resolve().parent
base=read_rows(here/'reference')
digest='4ea250edc36c8fc7ae05966dc784931230663e7bfd144209f9ffb241a40e5c3d'
assert (here/'reference/indexed.sha256').read_text().split()[0]==digest
jobs={'0.9':base}
for key in 'abcdef':
    path=here/key
    jobs[key]=read_rows(path)
    assert (path/'indexed.sha256').read_text().split()[0]==digest
    for a,b in zip(base,jobs[key]):
        for field in names()+['fd_rdp_shots','fd_rdp_light_hits','fd_rdp_light_blocked',
                'fd_rdp_light_crossings','fd_rdp_other_hits','fd_rdp_lit_cells','fd_rdp_mip16',
                'fd_rdp_mip32','fd_rdp_native','fd_rdp_flat_loads','fd_rdp_strip_hits']:
            if field not in ('split_count','pixels','hud'):
                assert a[field]==b[field],(key,field,a['step'])
_,stats=timings(jobs)
assert (here/'timings.csv').read_bytes()==encoded(stats)
for key in jobs:
    print(key,' '.join(f"{r['timer']} {r['mean_ms']:.3f}/{r['p95_ms']:.3f}"
        for r in stats if r['phase']=='combat' and r['build']==key and r['timer'] in ('planes','bsp','split')))
