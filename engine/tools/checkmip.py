#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the real FDM3 reader with host-backed DragonFS and sanitizers."""
from pathlib import Path
import os,struct,zlib,sys,tempfile,subprocess,ctypes
from fdindex import LZ4
assert __debug__
os.chdir(Path(__file__).resolve().parents[1])
header=r"""
#include <stdio.h>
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
#include <stdlib.h>
#include <assert.h>
#include <string.h>
#include "fdpack.h"
#include "fdmip.h"
int fd_mode;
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
void I_Error(char *msg,...){fprintf(stderr,"%s\n",msg);exit(42);}
int main(int argc,char **argv){
    assert(argc>=3);path=argv[1];
    lumpinfo_t *items=0;
    assert(fdpack_mount(0,&items)>0);
    free(items);
    FILE *out=fopen(argv[2],"wb");assert(out);
    static unsigned char used[768];
    FILE *bank=fopen(path,"rb");fseek(bank,16,SEEK_SET);
    if(fread(used,1,768,bank)!=768)memset(used,1,768);
    fclose(bank);
    static fd_flat_t page __attribute__((aligned(16)));
    const int only=argc>3?atoi(argv[3]):-1;
    if(only>=0){fd_mode=only>>16;fd_flat_load(only&65535,&page);return 0;}
    for(int reverse=0;reverse<2;++reverse){
        for(int i=0;i<768;++i){
            const int index=reverse?767-i:i;
            if(!used[index])continue;
            fd_mode=index/256;
            memset(&page,0xa5,sizeof page);
            fd_flat_load(index%256,&page);
            assert(fwrite(&page,1,sizeof page,out)==2704);
        }
    }
    fclose(out);
    return 0;
}
"""
with tempfile.TemporaryDirectory() as td:
    tmp=Path(td)
    (tmp/'dragonfs.h').write_text(header)
    (tmp/'test.c').write_text(test)
    subprocess.run([os.environ.get('CC_HOST','cc'),'-std=c11','-O1','-g','-no-pie','-ffunction-sections',
                    '-fdata-sections','-Wl,--gc-sections','-fno-omit-frame-pointer','-fno-sanitize-recover',
                    '-fsanitize=address,undefined','-DLINUX','-DNORMALUNIX','-D__BIG_ENDIAN__','-Isrc',
                    '-Ivendor/doom/linuxdoom-1.10','-I'+str(tmp),'src/fdpack.c','src/fdindex.c',
                    tmp/'test.c','-o',tmp/'check'],check=True)
    def run(blob,fail=False,only=()):
        (tmp/'flats.fdm').write_bytes(blob)
        proc=subprocess.run([tmp/'check',tmp/'flats.fdm',tmp/'decoded.bin',*only],capture_output=True,
                          env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
        assert proc.returncode==(42 if fail else 0),proc.stderr
        if fail:assert proc.stderr.startswith(b'FDM3:'),proc.stderr
    b=Path('filesystem/cart/flats.fdm').read_bytes()
    count=int.from_bytes(b[8:12],'big')
    first=784+((count*8+15)&~15)
    assert b[:4]==b'FDM3' and 0<count<256 and zlib.crc32(b[16:first])==int.from_bytes(b[12:16],'big')
    slots=[p for p in b[16:784] if p]
    pages={};raw=[];lz=[]
    for i in range(count):
        pos,n,crc=struct.unpack_from('>HHI',b,784+i*8)
        body=b[16*pos:16*pos+n]
        if n<2704:
            lz.append(16*pos)
            out=ctypes.create_string_buffer(2704)
            assert LZ4.LZ4_decompress_safe(body,out,n,2704)==2704
            body=out.raw
        else:raw.append(16*pos)
        assert zlib.crc32(body)==crc
        pages[i+1]=body
    run(b)
    assert (tmp/'decoded.bin').read_bytes()==b''.join(pages[p] for p in slots+slots[::-1])
    invalid=[b[:15],b[:first-1],b[:-1],b+bytes(16)]
    for offset,body,repair in [(0,b'FDM2',False),(4,bytes([b[4]^1]),False),(8,bytes(4),False),
              (8,b'\xff'*4,False),(16,b'\xff',True),(784,b'\x00\x00',True),(792,b'\xff\xff',True),
              (786,b'\x00\x00',True),(786,b'\x0a\x91',True),(786,b'\x0a\x81',True),
              (788,bytes([b[788]^1]),True),(788,bytes([b[788]^1]),False),
              (lz[0],bytes(8),False),(raw[0],bytes([b[raw[0]]^128]),False)]:
        bad=bytearray(b);bad[offset:offset+len(body)]=body
        if repair:struct.pack_into('>I',bad,12,zlib.crc32(bad[16:first]))
        invalid.append(bad)
    for blob in invalid:run(blob,True)
    empty=next(i for i,p in enumerate(b[16:784]) if not p)
    for index in(3<<16,256,(empty//256)<<16|empty%256):run(b,True,(str(index),))
    print('FDM3 reader passed',len(slots)*2,'reads,',len(pages),'pages,',len(invalid),'malformed banks and 3 bad requests.')
