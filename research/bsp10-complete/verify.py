"""Offline review of the four-camera BSP experiments on 0.9."""
from pathlib import Path as P
import math,csv,statistics
d=P(__file__).resolve().parent
def rows(p):
 with (d/p).open(newline='') as f:return list(csv.DictReader(f))
def trial(case):
 r=rows(case+'/state.csv')
 assert len(r)==144 and all(int(a['step'])==t for t,a in enumerate(r,1))
 assert (d/case/'indexed.sha256').read_text().split()[0]=='4ea250edc36c8fc7ae05966dc784931230663e7bfd144209f9ffb241a40e5c3d'
 return r
a=trial('baseline')
bench=rows('summary.csv')
assert {i['build'] for i in bench}=={p.name for p in d.iterdir() if (p/'state.csv').is_file()}
for summary in bench:
 b=trial(summary['build'])
 for i,j in zip(a,b):
    for k in i:
        if k in ('field','output','audio_samples','crc32','pixels','hud','split_count') or k.startswith('fd_rdp_time_') or k in ('fd_rdp_present_waits','fd_rdp_waits'):continue
        assert i[k]==j[k],(summary['build'],k,i['step'])
 def sample(t):
    if summary['timer']=='split':return int(b[t]['split_count'])
    assert summary['timer']=='bsp'
    return (int(b[t]['fd_rdp_time_bsp'])-int(b[t-1]['fd_rdp_time_bsp']))&0xffffffff
 data=sorted(round(sample(t)/46875,6) for t in range(32,144))
 assert len(data)==int(summary['samples'])
 for k,x in [('mean_ms',statistics.mean(data)),('median_ms',statistics.median(data)),('p95_ms',data[math.ceil(.95*len(data))-1]),('max_ms',data[-1])]:
    assert float(summary[k])==round(x,6),(k,x)
counts=trial('counts1')
w=rows('work.csv')
assert len(w)==112
for t,row in enumerate(w,32):
 assert int(row['tic'])==t+1 and round(int(a[t]['split_count'])/46875,5)==float(row['baseline_ms'])
 for k in counts[t]:
    if k.startswith('fd_rdp_test'):assert int(counts[t][k])-int(counts[t-1][k])==int(row[k[11:]])
print('Verified BSP experiment timing summaries, work counters, state and indexed digests.')
