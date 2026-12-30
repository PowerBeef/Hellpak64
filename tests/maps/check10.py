"""Require exact poses, game state, filter checks, indexed and video checksums."""
from pathlib import Path as P
import sys,shutil,json,hashlib,statistics
import compare,match,audit,scenes,routes
here=P(__file__).resolve().parent
a,b=here/'maps09',here/'maps10'
write='--take' in sys.argv
if write:
    b.mkdir(exist_ok=True)
    for test in ['engine.sha256','libretro.sha256','log','scene','route','log.diagnostic.sha256','scene.diagnostic.sha256','route.diagnostic.sha256']:
        shutil.copyfile(P('maps10')/test,b/test)
assert (a/'libretro.sha256').read_bytes()==(b/'libretro.sha256').read_bytes()
# engine.sha256 lists the sources of 0.10. The current sources differ.
def audits(p):return [l for l in p.read_text().splitlines() if l.startswith('audit,')]
summary={}
for k,m,n in [('log',compare,500),('scene',scenes,1000),('route',routes,2200)]:
    old,new=m.parse(a/k),m.parse(b/k)
    readings=audits(b/k)
    assert readings==audits(a/k)
    assert len(old)==len(new)==len(readings)==n
    for x,y,row in zip(old,new,readings):
        match.compare_one(x,y,False)
        audit.verify_one([int(s) for s in row.split(',')[1:]],y)
    summary[k]=dict(samples=n,indexed_mismatch=0,video_mismatch=0,filter_mismatch=0)
    if k=='log':
        v=[y['zone']-x['zone'] for x,y in zip(old[:400:4],new[:400:4])]
        summary['zone_delta_bytes']=dict(min=min(v),max=max(v),median=statistics.median(v))
text=json.dumps(summary,indent=2)+'\n'
if write:(here/'summary10.json').write_text(text)
assert text==(here/'summary10.json').read_text()
print(summary)
