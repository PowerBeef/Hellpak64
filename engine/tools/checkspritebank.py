#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Rebuild the FDS1 picture bank, then ask the reader of the game for every size
of every picture and compare it with the patch in the game data."""
from pathlib import Path
import os,re,struct,subprocess,sys,tempfile,zlib
import numpy as np
import fdsprites
from fdindex import directory,read_art
assert __debug__
os.chdir(Path(__file__).resolve().parents[1])
wall=Path('tools/checkwallbank.py').read_text()
header=re.search(r'header=r"""(.*?)"""',wall,re.S)[1]
test=re.search(r'test=r"""(.*?)int main',wall,re.S)[1]+r"""int main(int argc,char **argv){
    assert(argc==5);path=argv[1];fd_mode=atoi(argv[2]);numspritelumps=atoi(argv[3]);
    FILE *out=fopen(argv[4],"wb");
    fd_sprites_open();
    for(int i=0;i<numspritelumps;i++){
        const fd_picture_t *p=fd_pictures+i;
        for(int level=0;level<3;level++){
            const uint32_t v[]={p->height?fd_picture_page(i,level):0,p->left,p->top,p->height?fd_picture_columns(p,level):0,
                p->height?fd_picture_rows(p,level):0,p->height?fd_picture_stride(p,level):0,p->height?fd_picture_size(p,level):0};
            assert(!(v[0]&15) && !(v[5]&7) && !(v[6]&15));
            fwrite(v,4,7,out);
        }
    }
    fclose(out);
    return 0;
}
"""
data=Path('filesystem/cart/games.fdp').read_bytes()
bank=Path('filesystem/cart/sprites.fds').read_bytes()
assert fdsprites.compile_bank(data)[0]==bank,'sprites.fds differs from a rebuilt one'
HOLE=fdsprites.EMPTY
with tempfile.TemporaryDirectory() as td:
    tmp=Path(td)
    (tmp/'dragonfs.h').write_text(header);(tmp/'test.c').write_text(test)
    subprocess.run([os.environ.get('CC_HOST','cc'),'-std=gnu11','-O1','-g','-w','-ffunction-sections','-fdata-sections',
        '-Wl,--gc-sections','-fno-sanitize-recover','-fsanitize=address,undefined','-DLINUX','-DNORMALUNIX',
        '-D__BIG_ENDIAN__','-Isrc','-Ivendor/doom/linuxdoom-1.10','-I'+str(tmp),'src/fdindex.c',tmp/'test.c','-o',tmp/'check'],check=True)
    def run(blob,mode,count,fail=False):
        (tmp/'sprites.fds').write_bytes(blob)
        p=subprocess.run([tmp/'check',tmp/'sprites.fds',str(mode),str(count),tmp/'out.bin'],capture_output=True,
            env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
        assert p.returncode==(42 if fail else 0),(p.returncode,p.stderr)
        if fail:assert p.stderr.startswith(b'FDS1:'),p.stderr
        else:return np.fromfile(tmp/'out.bin','<u4').reshape(-1,3,7)
    # The places in the table are big-endian, the host is not.
    def native(b):
        b=bytearray(b)
        for mode in range(3):
            at,count=struct.unpack_from('>II',b,16+16*mode);n=(8*count+15)&~15
            for i in range(count):b[at+8*i:at+8*i+4]=b[at+8*i:at+8*i+4][::-1]
            struct.pack_into('>I',b,24+16*mode,zlib.crc32(b[at:at+n]))
        struct.pack_into('>I',b,12,zlib.crc32(b[16:64]))
        return bytes(b)
    blob=native(bank);seen=0;counts=[]
    for mode in range(3):
        entries,_=directory(data,mode);names=[e[0] for e in entries]
        colors=np.frombuffer(read_art(data,entries[names.index(b'PLAYPAL')])[:768],'u1').reshape(256,3).astype(int)
        lumps=range(names.index(b'S_START')+1,names.index(b'S_END'));counts.append(len(lumps))
        for i,sizes in zip(lumps,run(blob,mode,len(lumps))):
            patch=read_art(data,entries[i])
            if len(patch)<8:assert not sizes[0][3];continue
            texels,solid=fdsprites.picture(patch)
            for k,(at,left,top,w,h,stride,size) in zip((1,2,4),sizes.tolist()):
                page=np.frombuffer(blob[at:at+w*stride],'u1').reshape(w,stride).copy()
                # Odd columns have the halves of each word swapped.
                page[1::2]=page[1::2].reshape(-1,stride//8,2,4)[:,:,::-1].reshape(-1,stride)
                assert size==(w*stride+15&~15) and (page[:,h:]==HOLE).all()
                page=page[:,:h]
                if k==1:
                    back=np.full_like(texels,HOLE);back[left:left+w,top:top+h]=page
                    assert (back==texels).all(),names[i]
                    base,on=texels[left:left+w,top:top+h],solid[left:left+w,top:top+h]
                    continue
                full=np.zeros((w*k,h*k),bool);full[:on.shape[0],:on.shape[1]]=on
                art=np.zeros((w*k,h*k),'u1');art[:on.shape[0],:on.shape[1]]=base
                full=full.reshape(w,k,h,k);art=art.reshape(w,k,h,k)
                n=full.sum((1,3))
                assert ((page!=HOLE)==(2*n>=k*k)).all(),names[i]
                mean=(colors[art]*full[...,None]).sum((1,3))/np.maximum(n,1)[...,None]
                d=((colors[page]-mean)**2).sum(-1)[page!=HOLE]
                best=((mean[...,None,:]-colors[np.arange(256)!=HOLE])**2).sum(-1).min(-1)[page!=HOLE]
                # Pictures of players keep green apart, all others are as close as can be.
                if names[i][:4]==b'PLAY':
                    green=(art>=112)&(art<128)&full
                    assert (((page>=112)&(page<128))==((2*green.sum((1,3))>n)&(page!=HOLE))).all(),names[i]
                else:assert np.allclose(d,best),names[i]
            seen+=1
    def change(offset,body,table=False,head=True):
        b=bytearray(blob);b[offset:offset+len(body)]=body
        if table:
            for mode in range(3):
                at,count=struct.unpack_from('>II',b,16+16*mode);n=(8*count+15)&~15
                struct.pack_into('>I',b,24+16*mode,zlib.crc32(b[at:at+n]))
        if head:struct.pack_into('>I',b,12,zlib.crc32(b[16:64]))
        return bytes(b)
    at,count=struct.unpack_from('>II',blob,48)
    bad=[blob[:40],change(0,b'FDS0'),change(4,b'\0\0\0\0'),change(13,b'\0',head=False),change(48,b'\0\0\0\0'),
         change(52,struct.pack('>I',count+1)),change(8,b'\xff\xff\xff\xf0'),change(at,b'\xff\xff\xff\x7f',True),change(at,bytes([blob[at]^1]))]
    for b in bad:run(b,2,counts[2],True)
print(f'PASS FDS1 rebuilt byte for byte, {seen} pictures in three sizes, {len(bad)} malformed banks')
