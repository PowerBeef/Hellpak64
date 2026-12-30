"""Verify sampled state, locked AI checks, indexed stream hashes and timings."""
import csv,hashlib,json,sys,zlib
from pathlib import Path as P
from parse import read_rows,names,timings,encoded
here=P(__file__).resolve().parent
take='--write' in sys.argv
def save(name,data):
    path=here/name
    if take:path.write_bytes(data)
    assert path.read_bytes()==data,name
jobs={}
pixels=zlib.decompress((here/'frames.ci8.zlib').read_bytes())
assert len(pixels)==144*64000
digest=hashlib.sha256(pixels).hexdigest()
assert digest=='4ea250edc36c8fc7ae05966dc784931230663e7bfd144209f9ffb241a40e5c3d'
for k in ['visplay','ray','hot','p','bp','cd','cdp','m','lens09','lens10','live']:
    d=here/k
    assert (d/'indexed.sha256').read_text().split()[0]==digest
    jobs[k]=read_rows(d)
    for a,b in zip(jobs['visplay'],jobs[k]):
        for field in names()+['fd_rdp_shots','fd_rdp_light_hits','fd_rdp_light_blocked','fd_rdp_light_crossings','fd_rdp_other_hits','fd_rdp_lit_cells']:
            if field not in ('split_count','pixels','hud'):assert a[field]==b[field],(k,field,a['step'])
rows,stats=timings(jobs)
save('timings.csv',encoded(stats))
save('samples.csv',encoded(rows))
for row in stats:
    if row['timer']=='split' and row['phase']=='combat':print(row['build'],row['mean_ms'],row['p95_ms'])
import statistics,math
def pct(d,k):return sorted(d)[math.ceil(k*len(d))-1]
def dist(d):return [round(v,6) for v in (statistics.mean(d),pct(d,.50),pct(d,.95),max(d))]
report=[]
for key in jobs:
    combat=[r for r in rows if r['phase']=='combat' and r['build']==key]
    assert len(combat)==112
    for phase,values in [
      ('simulation',[r['tick_ms'] for r in combat]),('draw_join',[r['split_ms'] for r in combat]),
      ('sum_timed',[r['split_ms']+r['tick_ms'] for r in combat])]:
        report.append(dict(zip(['build','section','mean_ms','median_ms','p95_ms','max_ms'],[key,phase,*dist(values)])))
save('budget.csv',encoded(report))
views=[]
for key in ['lens09','lens10']:
  r=jobs[key]
  for i in range(32,144):
    prev,now=r[i-1],r[i]
    for p in range(1,5):
        prefix='fd_rdp_v%d_'%p
        delta=lambda k:(now[k]-prev[k])&0xffffffff
        entry=dict(build=key,tick=i+1,player=p)
        for k in now:
            if k.startswith(prefix):
                ref=k[len(prefix):]
                value=delta(k)
                entry[(ref[5:]+'_ms') if ref.startswith('time_') else ref]=round(value/46875,6) if ref.startswith('time_') else value
                if p==1:assert sum(delta('fd_rdp_v%d_'%j+ref) for j in range(1,5))==delta('fd_rdp_'+ref),(key,i,ref)
        views.append(entry)
save('cameras.csv',encoded(views))
locked=[]
for tag in ['lock09','lock10']:
    d=here/tag
    assert 'ares v148 4 pads, 8388608 bytes RDRAM' in (d/'run.log').read_text()
    with (d/'state.csv').open() as f:samples=list(csv.DictReader(f))
    fields=list(samples[0])[4:]
    assert fields==[x.split()[0] for x in (d/'f64.sym').read_text().splitlines()]
    assert fields[36:40]==['p2_x','p2_y','p2_z','p2_yaw']
    assert len(samples)==144
    for i,s in enumerate(samples,1):
        assert int(s['ready'])&0xffffffff==0xfe64acc1 and int(s['step'])==i
        assert int(s['gametic'])==int(s['leveltime'])==i*512//144 and s['map']=='1'
    locked.append(samples)
for a,b in zip(*locked):
    for k in fields[:2]+fields[4:8]+fields[10:40]:assert a[k]==b[k],(k,b['step'])
assert (int(b['p2_x']),int(b['p2_y']),int(b['p2_yaw'])&0xffffffff)==(1116,739,0xcdba7157)
print('E1M1 matched all 144 checkpoints and cumulative history over 512 ticks.')
