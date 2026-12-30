#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Rebuild the FDW3 wall bank, then ask the reader of the game for every page
of every texture and compare it with an average of the original texels."""
from pathlib import Path
import os,struct,subprocess,sys,tempfile,zlib
import numpy as np
import fdwalls
from fdindex import directory,read_art
assert __debug__
os.chdir(Path(__file__).resolve().parents[1])
header=r"""
#include <stdint.h>
typedef uint32_t pi_addr_t;
int dfs_open(const char *);
int dfs_close(int);
int dfs_size(int);
int dfs_seek(int,int,int);
int dfs_read(void *,int,int,int);
uint32_t dfs_rom_addr(const char *);
"""
test=r"""
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <assert.h>
#include <string.h>
#include "doomtype.h"
#include "fdindex.h"
int fd_mode,numtextures,numspritelumps,*texturewidthmask;
static const char *path;
static FILE *f[8];
int dfs_open(const char *p){
    int k=0;
    while(k<8 && f[k])k++;
    assert(k<8);
    f[k]=fopen(strcmp(p,"/games.fdp")?path:"filesystem/cart/games.fdp","rb");
    assert(f[k]);
    return k;
}
int dfs_close(int h){int n=fclose(f[h]);f[h]=0;return n;}
int dfs_size(int h){long off=ftell(f[h]);fseek(f[h],0,SEEK_END);int n=ftell(f[h]);fseek(f[h],off,SEEK_SET);return n;}
int dfs_seek(int h,int off,int mode){return fseek(f[h],off,mode);}
int dfs_read(void *p,int size,int n,int h){return fread(p,size,n,f[h]);}
uint32_t dfs_rom_addr(const char *p){return 0;}
void *Z_Malloc(int n,int tag,void *user){return aligned_alloc(16,(n+15)&~15);}
void I_Error(char *msg,...){va_list a;va_start(a,msg);vfprintf(stderr,msg,a);exit(42);}
int main(int argc,char **argv){
    // widths.bin holds the campaign, the number of textures and their masks.
    assert(argc==4);path=argv[1];
    FILE *in=fopen(argv[2],"rb"),*out=fopen(argv[3],"wb");
    int h[2];assert(in && out && fread(h,4,2,in)==2);
    fd_mode=h[0];numtextures=h[1];
    texturewidthmask=malloc(4*numtextures+4);assert(fread(texturewidthmask,4,numtextures,in)==(size_t)numtextures);
    fd_walls_open();
    for(int t=0;t<numtextures;t++)for(int grate=0;grate<2;grate++)for(int level=0;level<3;level++)
        // Any column of a page must lead to that page.
        for(int c=0;c<2*texturewidthmask[t]+2;c+=8){
            const uint32_t at=fd_walls_page(t,level,c,grate);
            assert(!(at&15) && fwrite(&at,4,1,out)==1);
        }
    fclose(out);
    return 0;
}
"""
data=Path('filesystem/cart/games.fdp').read_bytes()
bank=Path('filesystem/cart/walls.fdw').read_bytes()
assert fdwalls.compile_bank(data)==bank,'walls.fdw differs from a rebuilt one'
with tempfile.TemporaryDirectory() as td:
    tmp=Path(td)
    (tmp/'dragonfs.h').write_text(header);(tmp/'test.c').write_text(test)
    subprocess.run([os.environ.get('CC_HOST','cc'),'-std=gnu11','-O1','-g','-w','-ffunction-sections','-fdata-sections',
        '-Wl,--gc-sections','-fno-sanitize-recover','-fsanitize=address,undefined','-DLINUX','-DNORMALUNIX',
        '-D__BIG_ENDIAN__','-Isrc','-Ivendor/doom/linuxdoom-1.10','-I'+str(tmp),'src/fdindex.c',tmp/'test.c','-o',tmp/'check'],check=True)
    def run(blob,fail=False):
        (tmp/'walls.fdw').write_bytes(blob)
        p=subprocess.run([tmp/'check',tmp/'walls.fdw',tmp/'widths.bin',tmp/'out.bin'],capture_output=True,
            env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
        assert p.returncode==(42 if fail else 0),(p.returncode,p.stderr)
        if fail:assert p.stderr.startswith(b'FDW3:'),p.stderr
        else:return np.fromfile(tmp/'out.bin','<u4')
    asked=worst=0
    # The table is big-endian, the host is not.
    def native(b):
        b=bytearray(b)
        for mode in range(3):
            at,count,numbers,_=struct.unpack_from('>IIII',b,16+16*mode);n=(2*(2*count+numbers)+15)&~15
            b[at:at+n]=np.frombuffer(bytes(b[at:at+n]),'>u2').astype('<u2').tobytes()
            struct.pack_into('>I',b,28+16*mode,zlib.crc32(b[at:at+n]))
        struct.pack_into('>I',b,12,zlib.crc32(b[16:64]))
        return bytes(b)
    blob=native(bank)
    for mode in range(3):
        entries,_=directory(data,mode)
        colors=np.frombuffer(read_art(data,entries[[e[0] for e in entries].index(b'PLAYPAL')])[:768],'u1').reshape(256,3).astype(int)
        walls=list(fdwalls.textures(data,mode))
        (tmp/'widths.bin').write_bytes(struct.pack('<2i',mode,len(walls))+np.array([len(w)-1 for w,_ in walls],'<i4').tobytes())
        places=iter(run(blob).tolist())
        for both in walls:
          for grate,w in enumerate(both):
            for k,span in fdwalls.LEVELS:
                solid=total=0
                for c in range(0,2*len(w),8):
                    at=next(places)
                    page=np.frombuffer(blob[at:at+2048],'u1').reshape(span//k,128//k)
                    # The eight columns from here on, in the original and in the page
                    texels=w[np.arange(c,c+8)%len(w)].reshape(8//k,k,128//k,k)
                    shown=page[c%span//k:][:8//k]
                    here=texels!=fdwalls.HOLE;n=here.sum((1,3))
                    if not grate:assert here.all() and (shown!=fdwalls.HOLE).all()
                    solid+=(shown!=fdwalls.HOLE).sum()*k*k;total+=n.sum()
                    # Nothing appears where the original has nothing.
                    assert not ((shown!=fdwalls.HOLE)&(n==0)).any()
                    source=(colors[texels]*here[...,None]).sum((1,3))/np.maximum(n,1)[...,None]
                    seen=colors[shown]
                    d=((seen-source)**2).sum(-1)
                    d[shown==fdwalls.HOLE]=0
                    # Nothing else in the palette may be closer.
                    if asked%97==0:
                        best=((source[...,None,:]-colors[np.arange(256)!=fdwalls.HOLE])**2).sum(-1).min(-1)
                        best[shown==fdwalls.HOLE]=0
                        assert np.allclose(d,best)
                    worst=max(worst,d.mean()**.5);asked+=1
                # As much of a grate is solid as before. Repeats of a narrow one differ.
                if grate and len(w)>=k:assert abs(solid-total)<=max(64,total/20),(solid,total)
        assert next(places,None) is None
    good=(tmp/'widths.bin').read_bytes()
    def change(offset,body,table=False,head=True):
        b=bytearray(blob);b[offset:offset+len(body)]=body
        if table:
            for mode in range(3):
                at,count,numbers,_=struct.unpack_from('>IIII',b,16+16*mode);n=(2*(2*count+numbers)+15)&~15
                struct.pack_into('>I',b,28+16*mode,zlib.crc32(b[at:at+n]))
        if head:struct.pack_into('>I',b,12,zlib.crc32(b[16:64]))
        return bytes(b)
    at,count,numbers,_=struct.unpack_from('>IIII',blob,48);pages=int.from_bytes(blob[8:12],'big')
    bad=[blob[:40],change(0,b'FDW0'),change(4,b'\0\0\0\0'),change(13,b'\0',head=False),change(48,b'\0\0\0\0'),
         change(52,struct.pack('>I',count+1)),change(56,b'\xff\xff\xff\xff'),change(8,b'\0\x0f\xff\xff'),
         change(at+4*count,struct.pack('<H',pages),True),change(at,b'\xff\xff',True),change(at,bytes([blob[at]^1]))]
    for b in bad:run(b,True)
print(f'PASS FDW3 rebuilt byte for byte, {asked} page requests, {len(bad)} malformed banks')
