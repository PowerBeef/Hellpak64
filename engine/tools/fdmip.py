#!/usr/bin/env python3
"""Compile floor and ceiling textures for the RDP from the verified FDP bank.

Each page holds one flat with 16 colors of the game palette and its two
distance levels. See FDM3.md. Integer arithmetic only, so that every machine
builds the same bank."""
import sys,struct,zlib
from pathlib import Path
from fdindex import directory,read_art
from fdpack import lz4
import numpy as np
PAGE=2048+512+128+16
def targets(source,palette,k):
    """Color sums of k x k blocks, with their weight. All levels count alike."""
    rgb=palette[source].reshape(64//k,k,64//k,k,3).sum((1,3),dtype=np.int64).reshape(-1,3)
    colors,ids,count=np.unique(rgb,axis=0,return_inverse=True,return_counts=True)
    return colors,ids.reshape(-1),count*k*k
def distances(colors,palette,k):
    """Squared RGB distance of each block to each palette entry, times 256."""
    d=colors[:,None,:]-palette[None]*k*k
    return (d*d).sum(2)*(256//k**4)
def choose(cost,weight):
    """16 palette entries for all levels. Greedy, then swap while it helps."""
    chosen=[];best=np.full(len(cost),1<<40,np.int64)
    for _ in range(16):
        chosen.append(int((np.minimum(best[:,None],cost)*weight[:,None]).sum(0).argmin()))
        best=np.minimum(best,cost[:,chosen[-1]])
    total=int((best*weight).sum());going=True
    while going:
        going=False
        for i in range(16):
            rest=cost[:,chosen[:i]+chosen[i+1:]].min(1)
            sums=(np.minimum(rest[:,None],cost)*weight[:,None]).sum(0);c=int(sums.argmin())
            if sums[c]<total:chosen[i]=c;total=int(sums[c]);going=True
    return sorted(set(chosen))
def page(raw,palette):
    tile=np.frombuffer(raw,'u1').reshape(64,64)
    levels=[targets(tile,palette,k) for k in(1,2,4)]
    costs=[distances(c,palette,k) for (c,_,_),k in zip(levels,(1,2,4))]
    colors=choose(np.vstack(costs),np.concatenate([w for _,_,w in levels]))
    out=bytearray()
    for (_,ids,_),cost in zip(levels,costs):
        index=cost[:,colors].argmin(1)[ids].astype('u1')   # the lowest index wins a tie
        out+=(index[0::2]<<4|index[1::2]).tobytes()
    return bytes(out)+bytes(colors)+bytes(16-len(colors))
def compile_bank(data):
    pages={};result=[];rows=bytearray(3*256)
    for mode in range(3):
        lumps,_=directory(data,mode)
        names=[l[0] for l in lumps]
        pal=read_art(data,lumps[names.index(b'PLAYPAL')])[:768]
        palette=np.frombuffer(pal,'u1').reshape(256,3).astype(np.int64)
        flats=lumps[names.index(b'F_START')+1:names.index(b'F_END')]
        assert len(flats)<=256
        for i,lump in enumerate(flats):
            if not lump[2]:continue
            assert lump[2]==4096
            raw=read_art(data,lump)
            if (raw,pal) not in pages:
                assert len(pages)<255
                pages[raw,pal]=len(pages)+1
                result.append(page(raw,palette))
            rows[256*mode+i]=pages[raw,pal]
    # Independent raw LZ4 blocks. Offsets are in aligned transfer units,
    # lengths exclude padding.
    count=len(pages)
    bank=bytearray(16)+rows+bytearray((count*8+15)&~15)
    first=len(bank)
    for index,raw in enumerate(result):
        assert len(raw)==PAGE
        compressed=lz4(raw)
        block=compressed if len(compressed)<=PAGE-16 else raw
        struct.pack_into('>HHI',bank,784+index*8,len(bank)//16,len(block),zlib.crc32(raw))
        bank.extend(block)
        bank.extend(bytes(-len(bank)%16))
    bank[:16]=struct.pack('>4sIII',b'FDM3',int.from_bytes(data[12:16],'big'),count,zlib.crc32(bank[16:first]))
    return bank
if __name__=='__main__':
    b=compile_bank(Path(sys.argv[1]).read_bytes());p=Path(sys.argv[2])
    if '--verify' in sys.argv:
        if p.read_bytes()!=b: raise ValueError('FDM3 differs from rebuilt bank')
    else:p.write_bytes(b)
    count=int.from_bytes(b[8:12],'big')
    raw=sum(int.from_bytes(b[786+i*8:788+i*8],'big')==PAGE for i in range(count))
    print('Floor bank FDM3',len(b),'bytes,',count-raw,'compressed and',raw,'raw pages')
