"""Check movement, full frame submissions, trial repeats and player timing."""
import json,sys,csv,math,statistics as st,io
from pathlib import Path as P
d=P(__file__).resolve().parent
def read(p):
    with p.open() as f:return list(csv.DictReader(f))
def report(path,rows):
    buf=io.StringIO()
    out=csv.DictWriter(buf,fieldnames=rows[0].keys(),lineterminator='\n')
    out.writeheader();out.writerows(rows)
    if '--write' in sys.argv:(d/path).write_text(buf.getvalue())
    assert (d/path).read_text()==buf.getvalue(),path
def pct(values,fraction):return sorted(values)[math.ceil(len(values)*fraction)-1]
def meta(p):return json.loads((p/'run.json').read_text())
def schedule(root,name):
    return next(t for t in meta(root)['scenes'] if t['name']==name)
def match(a,b):
    assert len(a)==len(b)>0
    for x,y in zip(a,b):
        assert x.keys()==y.keys()
        for k in x:
            if k not in ['crc32','output']:assert x[k]==y[k],(k,x['field'])
old,new=[d.parent/'ares'/k for k in ('v0.9','baseline')]
runs=d/'runs'
for a,b in [(old,runs/'baseline'),(new,runs/'four'),(new,runs/'tidy-fields')]:
    assert meta(a)['rom']==meta(b)['rom'] and meta(a)['elf']==meta(b)['elf']
    assert schedule(a,'four-rdp')==schedule(b,'four-rdp')
    match(read(a/'four-rdp/state.csv'),read(b/'four-rdp/state.csv'))
for path in ['metrics.csv','timing.csv','audio.csv','cadence.csv']:
    a=read(old/path);b=read(runs/'baseline'/path)
    assert len(a)==len(b)
    for x,y in zip(a,b):
        assert all(x[k]==v for k,v in y.items() if not k.startswith('previous_'))
history=[];table=[]
def calc(root,case,scene):
    assert schedule(old,scene)==schedule(root,scene)
    m=next(r for r in read(root/'metrics.csv') if r['scene']==scene and r['activity']=='movement')
    first,last=int(m['first_field']),int(m['last_field'])
    frames=read(root/scene/'state.csv')[first-1:last]
    assert len(frames)==last-first+1
    def gaps(x,y):return (int(y['audio_samples'])-int(x['audio_samples']))/48
    hits=[]
    for x,y in zip(frames,frames[1:]):
        n=int(y['fd_rdp_presents'])-int(x['fd_rdp_presents'])
        assert n in (0,1)
        if n:hits.append(y)
    dt=[gaps(x,y) for x,y in zip(hits,hits[1:])]
    steps=[int(y['field'])-int(x['field']) for x,y in zip(hits,hits[1:])]
    c=next(r for r in read(root/'cadence.csv') if r['scene']==scene and r['activity']=='movement')
    assert len(dt)==int(c['intervals']) and all(round(pct(dt,q),3)==float(c[k]) for k,q in [('p50_ms',.50),('p95_ms',.95),('maximum_ms',1)])
    for x,y,ms,fields in zip(hits,hits[1:],dt,steps):
        history.append(dict(build=case,scene=scene,start=int(x['field']),end=int(y['field']),fields=fields,ms=round(ms,5)))
    row=dict(build=case,scene=scene,views_fps=m['fps'],low_fps=m['min_fps_120vi'],low_field=m['low_start'],intervals=len(dt),p50_ms=c['p50_ms'],p95_ms=c['p95_ms'],max_ms=c['maximum_ms'],spread_ms=round(st.pstdev(dt),3),six_or_more=sum(n>=6 for n in steps),seven_or_more=sum(n>=7 for n in steps),ticks_per_second=m['ticks_s'])
    table.append(row)
for root,label in [(old,'0.9'),(new,'0.10')]:
    for scene in ['four-rdp','quad','trio-rdp','trio','duel-rdp','solo-rdp']:calc(root,label,scene)
for k in ('hot','p','bp','m','cd','cdp'):calc(runs/(k+'-fields'),k,'four-rdp')
report('pace.csv',table);report('gaps.csv',history)
players=[]
r=read(d.parent/'tests/replay/cameras.csv')
for k in ('lens09','lens10'):
    for player in range(1,5):
        cells=[a for a in r if a['build']==k and int(a['player'])==player]
        assert len(cells)==112
        totals={key:sum(int(a[key]) for a in cells) for key in ['uploads','commands','flat_loads','scene_hits']}
        mean={key:round(st.mean(float(a[key]) for a in cells),4) for key in ['camera_ms','bsp_ms','planes_ms','masked_ms','walljoin_ms','submit_ms']}
        players.append(dict(build=k,player=player,**mean,**totals))
report('players.csv',players)
print('Reproduced baseline metrics, 0.10 four-player repeats, frame intervals and per-player counters.')
