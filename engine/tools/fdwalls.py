#!/usr/bin/env python3
"""Compile the wall textures from the verified FDP bank.

Each page holds 2,048 palette indices, ready for texture memory: 16 x 128
texels as they are, or an area of 64 x 128 at half size or of 256 x 128 at
quarter size. Textures that one can look through have a second set of pages.
See FDW3.md. Integer arithmetic only, so that every machine builds the same
bank."""
import struct,sys,zlib
from pathlib import Path
from fdindex import directory,read_art
import numpy as np
PAGE=2048
HOLE=247                         # no texture uses this palette entry
LEVELS=((1,16),(2,64),(4,256))   # texels averaged per side, columns per page
def posts(patch,at):
    while patch[at]!=255:
        n=patch[at+1];yield patch[at],patch[at+3:at+3+n];at+=n+4
def column(patches,cover,x,height):
    """The texels that repeat along a wall, as the drawer of the original has them:
    from the first post of a patch, or from all patches put together."""
    if cover[x]==1:
        left,_,patch,offsets=next(p for p in patches if p[0]<=x<p[0]+len(p[3]))
        first=next(posts(patch,offsets[x-left]),None)
        return np.frombuffer(first[1],'u1') if first else np.zeros(0,'u1')
    out=np.zeros(height,'u1')
    for left,top,patch,offsets in patches:
        if not left<=x<left+len(offsets):continue
        for delta,texels in posts(patch,offsets[x-left]):
            at=top+delta;n=len(texels)
            if at<0:n+=at;at=0
            n=min(n,height-at)
            if n>0:out[at:at+n]=np.frombuffer(texels,'u1',n)
    return out
def open_column(patches,cover,x,height):
    """The texels of a grate. The rest are holes."""
    out=np.full(128,HOLE,'u1')
    if cover[x]==1:
        left,_,patch,offsets=next(p for p in patches if p[0]<=x<p[0]+len(p[3]))
        for at,texels in posts(patch,offsets[x-left]):
            n=min(len(texels),128-at)
            if n>0:out[at:at+n]=np.frombuffer(texels,'u1',n)
    else:
        n=min(height,128);out[:n]=column(patches,cover,x,height)[:n]
    return out
def textures(data,mode):
    """Every wall texture of a campaign as columns of 128 texels: first as a
    solid wall, then as a grate."""
    entries,_=directory(data,mode)
    ids={e[0]:i for i,e in enumerate(entries)};cache={}
    def read(name):
        i=ids[name]
        if i not in cache:cache[i]=read_art(data,entries[i])
        return cache[i]
    names=[n.split(b'\0')[0] for (n,) in struct.iter_unpack('8s',read(b'PNAMES')[4:])]
    for tag in(b'TEXTURE1',b'TEXTURE2'):
        if tag not in ids:continue
        table=read(tag)
        for i in range(struct.unpack_from('<I',table)[0]):
            at=struct.unpack_from('<I',table,4+4*i)[0]
            width,height,count=struct.unpack_from('<HH4xH',table,at+12)
            patches=[];cover=np.zeros(width,int)
            for j in range(count):
                x,y,k=struct.unpack_from('<hhH',table,at+22+10*j);patch=read(names[k])
                n=struct.unpack_from('<H',patch)[0]
                patches.append((x,y,patch,struct.unpack_from(f'<{n}I',patch,8)))
                cover[max(0,x):max(0,min(width,x+n))]+=1
            repeat=1<<(width.bit_length()-1)
            out=np.zeros((repeat,128),'u1');grate=np.zeros((repeat,128),'u1')
            for x in range(repeat):
                grate[x]=open_column(patches,cover,x,height)
                texels=column(patches,cover,x,height)
                if len(texels):out[x]=np.resize(texels,128) if len(texels)<128 else texels[:128]
            if (out==HOLE).any():raise ValueError('palette entry 247 is in use')
            yield out,grate
class Nearest:
    """The palette entry closest to an average, by squared RGB distance."""
    def __init__(self,palette):self.palette=palette;self.known={}
    def __call__(self,columns,k):
        w,h=columns.shape
        sums=self.palette[columns].reshape(w//k,k,h//k,k,3).sum((1,3))
        key=((sums[...,0]<<24)|(sums[...,1]<<12)|sums[...,2]).ravel()
        keys,inverse=np.unique(key,return_inverse=True)
        known=self.known.setdefault(k,{})
        new=np.array([c for c in keys.tolist() if c not in known],np.int64)
        for part in np.array_split(new,len(new)//4096+1):
            color=np.stack((part>>24,part>>12&4095,part&4095),1)
            d=color[:,None,:]-self.palette[None]*k*k
            known.update(zip(part.tolist(),(d*d).sum(2).argmin(1).tolist()))
        lookup=np.array([known[c] for c in keys.tolist()],'u1')
        return lookup[inverse.ravel()].reshape(w//k,h//k)
# A fixed order in which blocks of equal coverage become solid. It spreads them.
ORDER=np.array([[0,32,8,40,2,34,10,42],[48,16,56,24,50,18,58,26],[12,44,4,36,14,46,6,38],[60,28,52,20,62,30,54,22],
                [3,35,11,43,1,33,9,41],[51,19,59,27,49,17,57,25],[15,47,7,39,13,45,5,37],[63,31,55,23,61,29,53,21]])
def smaller(columns,k,palette):
    """Average the solid texels of each block. As much of the texture stays
    solid as before: the blocks with the most texels do."""
    w,h=columns.shape;W,H=w//k,h//k
    blocks=columns.reshape(W,k,H,k).swapaxes(1,2).reshape(W*H,k*k);solid=blocks!=HOLE
    n=solid.sum(1);out=np.full(W*H,HOLE,'u1')
    order=np.tile(ORDER,(-(-W//8),-(-H//8)))[:W,:H].ravel()
    most=np.lexsort((np.arange(W*H),order,-n))[:(2*int(n.sum())+k*k)//(2*k*k)]
    most=most[n[most]>0]
    usual=np.delete(np.arange(256),HOLE)
    total=(palette[blocks[most]]*solid[most][...,None]).sum(1)
    for at in range(0,len(most),4096):
        d=total[at:at+4096,None]-palette[None,usual]*n[most[at:at+4096],None,None]
        out[most[at:at+4096]]=usual[(d*d).sum(2).argmin(1)]
    return out.reshape(W,H)
def compile_bank(data):
    pages={};sections=[]
    for mode in range(3):
        entries,_=directory(data,mode)
        names=[e[0] for e in entries]
        colors=read_art(data,entries[names.index(b'PLAYPAL')])[:768]
        palette=np.frombuffer(colors,'u1').reshape(256,3).astype(np.int64)
        nearest=Nearest(palette)
        first=[];numbers=[];grates=[]
        def add(texture,reduce):
            at=len(numbers)
            for k,span in LEVELS:
                small=np.tile(texture,(max(1,span//len(texture)),1))
                if k>1:small=reduce(small,k)
                for i in range(0,len(small),span//k):
                    page=small[i:i+span//k].tobytes()
                    assert len(page)==PAGE
                    numbers.append(pages.setdefault(page,len(pages)))
            return at
        for texture,grate in textures(data,mode):
            first.append(add(texture,nearest))
            grates.append(first[-1] if (grate==texture).all() else add(grate,lambda a,k:smaller(a,k,palette)))
        first+=grates
        assert len(numbers)<65536 and len(pages)<65536
        body=struct.pack(f'>{len(first)+len(numbers)}H',*first,*numbers)
        sections.append((len(first)//2,len(numbers),body+bytes(-len(body)%16)))
    head=bytearray(16);at=64
    for count,numbers,body in sections:
        head+=struct.pack('>IIII',at,count,numbers,zlib.crc32(body));at+=len(body)
    head[:16]=struct.pack('>4sIII',b'FDW3',int.from_bytes(data[12:16],'big'),len(pages),zlib.crc32(head[16:]))
    return bytes(head)+b''.join(body for _,_,body in sections)+b''.join(pages)
if __name__=='__main__':
    b=compile_bank(Path(sys.argv[1]).read_bytes());p=Path(sys.argv[2])
    if '--verify' in sys.argv:
        if p.read_bytes()!=b:raise ValueError('FDW3 differs from rebuilt bank')
    else:p.write_bytes(b)
    print('Wall bank FDW3',len(b),'bytes,',int.from_bytes(b[8:12],'big'),'pages')
