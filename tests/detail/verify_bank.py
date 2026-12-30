#!/usr/bin/env python3
"""Independent check of every stored floor texel against the original IWAD and PLAYPAL."""
import numpy as np
import sys,struct,zlib,zipfile,hashlib,csv,io
from pathlib import Path as P
d=P(__file__).resolve().parent
root=d.parents[1]; cart=root/'engine/filesystem/cart'
b=(cart/'flats.fdm').read_bytes()
PAGE=2704
magic,key,n,crc=struct.unpack_from('>4sIII',b)
with (cart/'games.fdp').open('rb')as f:assert key==int.from_bytes(f.read(16)[12:16],'big')
import ctypes as ct,ctypes.util,os
lib=ct.CDLL(os.environ.get("LIBLZ4") or ct.util.find_library("lz4") or "liblz4.so.1")
lib.LZ4_decompress_safe.argtypes=[ct.c_void_p,ct.c_void_p,ct.c_int,ct.c_int]
start=784+((n*8+15)&~15)
assert magic==b'FDM3' and 0<n<=255 and crc==zlib.crc32(b[16:start])
stored={}
for page in range(n):
    unit,size,check=struct.unpack_from('>HHI',b,784+page*8)
    assert unit*16==start and (0<size<=PAGE-16 or size==PAGE)
    payload=b[start:start+size]
    assert len(payload)==size
    if size<PAGE:
        buf=ct.create_string_buffer(PAGE)
        assert lib.LZ4_decompress_safe(payload,buf,size,PAGE)==PAGE
        payload=buf.raw
    assert zlib.crc32(payload)==check
    stored[page+1]=payload
    start+=(size+15)&~15
assert len(b)==start
pages={}; entries=[]; null=0; error={1:[],2:[],4:[]}
for mode,name in enumerate(('freedoom1','freedoom2','freedm')):
    with zipfile.ZipFile(root/'upload'/('freedm-0.13.0.zip' if mode==2 else 'freedoom-0.13.0.zip'))as z:
        wad=z.read(next(x for x in z.namelist() if x.endswith('/'+name+'.wad') or x==name+'.wad'))
    count,start=struct.unpack_from('<II',wad,4)
    raw=list(struct.iter_unpack('<II8s',wad[start:start+16*count]))
    names=[x[2].rstrip(b'\0')for x in raw]
    def read(i):
        a,m,_=raw[i];return wad[a:a+m]
    pal=read(names.index(b'PLAYPAL'))[:768]
    colors=np.frombuffer(pal,'u1').reshape(256,3).astype('i4')
    for i,t in enumerate(range(names.index(b'F_START')+1,names.index(b'F_END'))):
        p=b[16+256*mode+i];data=read(t)
        if not data:
            assert not p;null+=1;continue
        assert 1<=p<=n and len(data)==4096
        rawhash=hashlib.sha256(data+pal).hexdigest()
        entries.append(dict(game=name,flat=i,name=names[t].decode(),page=p,source_and_palette=rawhash))
        if p in pages:
            assert pages[p]==rawhash;continue
        pages[p]=rawhash
        tile=colors[np.frombuffer(data,'u1').reshape(64,64)]
        page=stored[p];chosen=list(page[2688:]);used=len(chosen)
        while used>1 and not chosen[used-1]:used-=1
        chosen=chosen[:used]
        # Distinct palette entries in ascending order, then zeros.
        assert chosen==sorted(set(chosen)) and not any(page[2688+used:])
        for scale,offset in ((1,0),(2,2048),(4,2560)):
            sums=sum(tile[x::scale,y::scale] for x in range(scale) for y in range(scale)).reshape(-1,3)
            packed=np.frombuffer(page[offset:offset+2048//scale**2],'u1')
            index=np.stack([packed>>4,packed&15],1).reshape(-1)
            assert index.max()<used
            # Every texel has the closest of the 16 colors. Direct squared
            # differences, independent of the builder's formulation.
            goal=sums.astype('i8')[:,None,:]-scale*scale*colors[chosen].astype('i8')[None]
            cost=(goal*goal).sum(2)
            assert (cost[np.arange(len(index)),index]==cost.min(1)).all(),(mode,i,p,scale)
            error[scale].append(np.abs(sums/scale**2-colors[np.array(chosen)[index]]).mean())
assert set(pages)==set(range(1,n+1)) and len(set(pages.values()))==n
text=io.StringIO(newline='')
writer=csv.DictWriter(text,fieldnames=entries[0].keys(),lineterminator='\n')
writer.writeheader();writer.writerows(entries)
if '--write' in sys.argv:(d/'pages.csv').write_text(text.getvalue())
else:assert (d/'pages.csv').read_bytes()==text.getvalue().encode()
print(len(entries),'flat records,',null,'markers,',n,'distinct pages,',n*5376,'texels verified.')
for k,e in error.items():print('Level',64//k,'mean error per channel: median %.2f, 95th percentile %.2f, largest %.2f of 255'%(np.median(e),np.percentile(e,95),max(e)))
