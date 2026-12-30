#!/usr/bin/env python3
"""N64 replay comparison helpers."""
import argparse,csv,hashlib,io,math,statistics,sys
from pathlib import Path
import numpy as np
from PIL import Image
sys.dont_write_bytecode=True
from record import names

def check(ok,msg):
    if not ok:raise ValueError(msg)
def digest(p):return hashlib.sha256(p.read_bytes()).hexdigest()

def read_rows(folder):
    log=(folder/'run.log').read_text()
    check('ares v148 4 pads, 8388608 bytes RDRAM' in log and 'Vulkan Enabled: using paraLLEl-RDP' in log and
          ' audio samples ' in log,'Missing ares completion')
    with (folder/'state.csv').open() as f:
        rows=[{k:int(v,16 if k=='crc32' else 10) for k,v in r.items()} for r in csv.DictReader(f)]
    check(list(rows[0])[4:]==[line.split()[0] for line in (folder/'f64.sym').read_text().splitlines()],'Wrong probe list')
    check(len(rows)==144,'Expected 144 committed game tics')
    for i,r in enumerate(rows,1):
        check(r['ready']&0xffffffff==0xfe64acc1 and r['ready']==rows[0]['ready'],'Invalid sample')
        check(r['step']==r['gametic']==r['leveltime']==r['fd_rdp_presents']==i and r['map']==1 and
              r['views']==4*i and r['split_count']>0,f'Incomplete step {i}')
        if i>1:check(r['field']>rows[i-2]['field'],'Field order')
        for p in range(1,5):
            pre=f'p{p}_'
            sign=1 if p%2 else -1
            shoot=int(i>32)
            check(r[pre+'health']>0 and r[pre+'state']==0,f'Player {p} not alive at {i}')
            check((r[pre+'turn'],r[pre+'fwd'],r[pre+'side'],r[pre+'buttons'])==
                  (946*sign,50*shoot,40*sign*shoot,shoot),f'Input mismatch P{p} tick {i}')
            if i>1:
                before=rows[i-2]
                check((r[pre+'yaw']-before[pre+'yaw']-946*sign*65536)&0xffffffff==0,f'Yaw mismatch P{p} tick {i}')
    return rows

def encoded(rows):
    s=io.StringIO()
    w=csv.DictWriter(s,fieldnames=rows[0],lineterminator='\n')
    w.writeheader();w.writerows(rows)
    return s.getvalue().encode()

def timings(traces):
    costs=[];summary=[]
    for case,items in traces.items():
        stages=[k for k in items[0] if k.startswith('fd_rdp_time_')]
        history=[]
        for n,row in enumerate(items):
            detail=dict(build=case,tic=n+1,phase='combat' if n>=32 else 'turn',split_ms=round(row['split_count']/46875,6))
            for k in stages:
                delta=(row[k]-(items[n-1][k] if n else 0))&0xffffffff
                detail[k[12:]+'_ms']=round(delta/46875,6)
            history.append(detail)
        costs.extend(history)
        for phase,a,b in [('turn',1,32),('turn_warm',2,32),('combat',33,144),('all',1,144)]:
            selected=history[a-1:b]
            for key in history[0]:
                if not key.endswith('_ms'):continue
                data=sorted(r[key] for r in selected)
                summary.append(dict(build=case,phase=phase,first_tic=a,last_tic=b,samples=len(data),timer=key[:-3],
                                    mean_ms=round(statistics.mean(data),6),median_ms=round(statistics.median(data),6),
                                    p95_ms=data[math.ceil(.95*len(data))-1],max_ms=data[-1]))
    return costs,summary

