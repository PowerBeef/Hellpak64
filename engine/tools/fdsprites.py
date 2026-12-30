#!/usr/bin/env python3
"""Compile monsters, items, effects and weapons from the verified FDP bank into
pictures that go to texture memory as they are. See FDS1.md. Integer arithmetic
only, so that every machine builds the same bank."""
import struct,sys,zlib
from pathlib import Path
from fdindex import directory,read_art
import numpy as np
EMPTY=247                        # no sprite and no wall uses this palette entry
LEVELS=(1,2,4)
GREEN=slice(112,128)             # turns into the color of each player
def picture(patch):
    """Palette entries by column and row, and which of them are solid."""
    w,h=struct.unpack_from('<HH',patch)
    out=np.full((w,h),EMPTY,'u1');solid=np.zeros((w,h),bool)
    for x,at in enumerate(struct.unpack_from(f'<{w}I',patch,8)):
        while patch[at]!=255:
            y,n=patch[at],patch[at+1];k=min(n,h-y)
            out[x,y:y+k]=np.frombuffer(patch,'u1',k,at+3);solid[x,y:y+k]=True
            at+=n+4
    if (out[solid]==EMPTY).any():raise ValueError('palette entry 247 is in use')
    return out,solid
def closest(total,n,palette,allowed):
    """The palette entry nearest to total/n. A tie goes to the lowest one."""
    best=np.empty(len(n),'u1');entries=np.nonzero(allowed)[0]
    for at in range(0,len(n),4096):
        d=total[at:at+4096,None]-palette[None,entries]*n[at:at+4096,None,None]
        best[at:at+4096]=entries[(d*d).sum(2).argmin(1)]
    return best
def smaller(texels,solid,k,palette,player):
    """Average the solid texels of each block. Half a block makes it solid."""
    w,h=texels.shape;W,H=-(-w//k),-(-h//k)
    full=np.full((W*k,H*k),EMPTY,'u1');mask=np.zeros((W*k,H*k),bool)
    full[:w,:h]=texels;mask[:w,:h]=solid
    blocks=lambda a:a.reshape(W,k,H,k).swapaxes(1,2).reshape(W*H,k*k)
    full,mask=blocks(full),blocks(mask)
    n=mask.sum(1);on=np.nonzero(2*n>=k*k)[0]
    out=np.full(W*H,EMPTY,'u1')
    total=(palette[full]*mask[...,None]).sum(1)
    usual=np.ones(256,bool);usual[EMPTY]=False
    if player:
        green=np.zeros(256,bool);green[GREEN]=True
        mine=2*(mask&green[full]).sum(1)>n
        for choice,allowed in((on[mine[on]],green),(on[~mine[on]],usual&~green)):
            out[choice]=closest(total[choice],n[choice],palette,allowed)
    else:out[on]=closest(total[on],n[on],palette,usual)
    return out.reshape(W,H)
def page(texels):
    """Columns of whole 64-bit words. Texture memory swaps the halves of each
    word in odd lines, so they are stored that way."""
    w,h=texels.shape;stride=(h+7)&~7
    out=np.full((w,stride),EMPTY,'u1');out[:,:h]=texels
    odd=out[1::2].reshape(-1,stride//8,2,4)
    out[1::2]=odd[:,:,::-1].reshape(-1,stride)
    b=out.tobytes()
    return b+bytes(-len(b)%16)
def compile_bank(data):
    blobs={};sections=[];size=0
    for mode in range(3):
        entries,_=directory(data,mode);names=[e[0] for e in entries]
        palette=np.frombuffer(read_art(data,entries[names.index(b'PLAYPAL')])[:768],'u1').reshape(256,3).astype(np.int64)
        body=b''
        for i in range(names.index(b'S_START')+1,names.index(b'S_END')):
            patch=read_art(data,entries[i])
            if len(patch)<8:body+=bytes(8);continue
            player=names[i][:4]==b'PLAY'
            key=(patch,player,palette.tobytes())
            if key not in blobs:
                texels,solid=picture(patch)
                if solid.any():
                    x,y=(np.nonzero(solid.any(a))[0] for a in(1,0))
                    x0,x1,y0,y1=int(x[0]),int(x[-1])+1,int(y[0]),int(y[-1])+1
                else:x0,x1,y0,y1=0,1,0,1
                texels,solid=texels[x0:x1,y0:y1],solid[x0:x1,y0:y1]
                if x1-x0>256 or y1-y0>255 or y0>255:raise ValueError(names[i])
                blob=b''.join(page(texels if k==1 else smaller(texels,solid,k,palette,player)) for k in LEVELS)
                blobs[key]=(size//16,x0,y0,x1-x0-1,y1-y0,blob);size+=len(blob)
            body+=struct.pack('>IBBBB',*blobs[key][:5])
        sections.append((len(body)//8,body+bytes(-len(body)%16)))
    head=b'';at=64
    for count,body in sections:head+=struct.pack('>IIII',at,count,zlib.crc32(body),0);at+=len(body)
    head=struct.pack('>4sIII',b'FDS1',int.from_bytes(data[12:16],'big'),size,zlib.crc32(head))+head
    return head+b''.join(body for _,body in sections)+b''.join(b[5] for b in blobs.values()),len(blobs)
if __name__=='__main__':
    b,n=compile_bank(Path(sys.argv[1]).read_bytes());p=Path(sys.argv[2])
    if '--verify' in sys.argv:
        if p.read_bytes()!=b:raise ValueError('FDS1 differs from rebuilt bank')
    else:p.write_bytes(b)
    print('Sprite bank FDS1',len(b),'bytes,',n,'pictures')
