#!/usr/bin/env python3
"""Offline light-independent footprint experiment on the supplied Phase 1 flats."""
from pathlib import Path
import zipfile,struct,sys,csv,io,base64,json,math,hashlib
from collections import Counter
import numpy as np
home=Path(__file__).resolve().parent
root=home.parents[1]
with zipfile.ZipFile(root/'upload/freedoom-0.13.0.zip') as z:
    data=z.read(next(n for n in z.namelist() if n.lower().endswith('freedoom1.wad')))
n,offset=struct.unpack_from('<II',data,4)
lumps=[]; lookup={}
for j in range(n):
    off,size,name=struct.unpack_from('<II8s',data,offset+16*j)
    name=name.rstrip(b'\0').decode('ascii')
    lumps.append((name,off,size));lookup[name]=j
def read(idx):
    name,off,size=lumps[idx];return data[off:off+size]
flats={name:np.frombuffer(read(i),np.uint8).reshape(64,64) for i,(name,o,s) in enumerate(lumps)
       if lookup['F_START']<i<lookup['F_END'] and s==4096}
rgb=np.frombuffer(read(lookup['PLAYPAL']),np.uint8,count=768).reshape(256,3)
count=Counter()
for i in range(1,5):
 for j in range(1,10):
    start=lookup['E%dM%d'%(i,j)]
    sec=read(next(k for k in range(start,start+12) if lumps[k][0]=='SECTORS'))
    for k in range(0,len(sec),26):
        count[sec[k+4:k+12].rstrip(b'\0').decode('ascii')]+=1
names=[s for s,_ in count.most_common() if s in flats and s!='F_SKY1']
pal=rgb.astype(np.int32)
def mip(ids,step):
    # Convert palette entries to RGB first. No gamma correction.
    means=pal[ids].reshape(64//step,step,64//step,step,3).sum(axis=(1,3),dtype=np.int32)
    out=[]
    for c in np.array_split(means.reshape(-1,3),8):
        dif=c[:,None,:]-pal[None,:,:]*(step*step)
        out.append(np.argmin(np.sum(dif*dif,axis=2,dtype=np.int32),axis=1))
    return np.concatenate(out).reshape(64//step,64//step).astype(np.uint8)
def enc(array):return base64.b64encode(array.tobytes()).decode()
rows=[]
show=dict(palette=enc(rgb),tiles={})
for k,name in enumerate(names):
    indexed=flats[name]
    small=mip(indexed,2);tiny=mip(indexed,4)
    if k<8:show['tiles'][name]=[enc(s) for s in (indexed,small,tiny)]
    # Evaluate every possible sample point, wrap at 64. The reference
    # is an RGB box mean around the same pixel centre. All alignments
    # therefore contribute, including the mip-cell boundaries.
    orig=pal[indexed]
    for step,ids in [(2,small),(4,tiny)]:
        offsets=range(-(step//2),step//2+1)
        w=[.5 if abs(z)==step//2 else 1. for z in offsets]
        tmp=sum(t*np.roll(orig,-dz,axis=0) for dz,t in zip(offsets,w))
        ideal=sum(t*np.roll(tmp,-dz,axis=1)for dz,t in zip(offsets,w))/(step*step)
        test=pal[np.repeat(np.repeat(ids,step,axis=0),step,axis=1)]
        r=dict(name=name,sector_refs=count[name],footprint=step)
        for kind,pic in [('point',orig),('mip',test)]:
            e=np.abs(pic-ideal)
            r[kind+'_mae']=round(float(e.mean()),5)
            # Horizontal movement of exactly one source texel.
            jump=np.abs(pic-np.roll(pic,-1,axis=1))
            r[kind+'_change']=round(float(jump.mean()),5)
            r[kind+'_p95']=int(np.percentile(jump,95,method='higher'))
        rows.append(r)
text=io.StringIO(newline='')
writer=csv.DictWriter(text,fieldnames=rows[0].keys());writer.writeheader();writer.writerows(rows)
if '--verify' in sys.argv:assert (home/'measurements.csv').read_bytes()==text.getvalue().encode()
else:(home/'measurements.csv').write_bytes(text.getvalue().encode())
if '--export' in sys.argv:Path(sys.argv[sys.argv.index('--export')+1]).write_text(json.dumps(show))
print('Flat count',len(names),'examples',names[:8],'lump SHA256',hashlib.sha256(data).hexdigest())
for step in 2,4:
    group=[r for r in rows if r['footprint']==step]
    print(step,'wins',sum(r['mip_mae']<r['point_mae']for r in group),'losses',sum(r['mip_mae']>r['point_mae']for r in group))
    for key in ('mae','change','p95'):
        print(key,[round(float(np.mean([r[method+'_'+key] for r in group])),4)for method in ('point','mip')])
