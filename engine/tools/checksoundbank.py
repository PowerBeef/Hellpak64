#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Rebuild the FDA1 sound bank, then ask the reader of the game for every sound
effect and compare it with the lump in the game data."""
from pathlib import Path
import os,re,struct,subprocess,sys,tempfile,zlib
import fdsounds
from fdindex import directory,read_art
assert __debug__
os.chdir(Path(__file__).resolve().parents[1])
wall=Path('tools/checkwallbank.py').read_text()
header=re.search(r'header=r"""(.*?)"""',wall,re.S)[1]
test='#include "sounds.h"\n'+re.search(r'test=r"""(.*?)int main',wall,re.S)[1]+r"""
void Z_Free(void *p){free(p);}
int main(int argc,char **argv){
    assert(argc==3);path=argv[1];fd_mode=atoi(argv[2]);
    fd_sounds_open();
    for(int i=1;i<NUMSFX;i++)printf("%s %u %d %d %d\n",S_sfx[i].name,(unsigned)fd_sounds[i].rom,(int)fd_sounds[i].length,(int)fd_sounds[i].rate,(int)fd_sounds[i].same);
    return 0;
}
"""
data=Path('filesystem/cart/games.fdp').read_bytes()
bank=Path('filesystem/cart/sounds.fda').read_bytes()
assert fdsounds.compile_bank(data)==bank,'sounds.fda differs from a rebuilt one'
with tempfile.TemporaryDirectory() as td:
    tmp=Path(td)
    (tmp/'dragonfs.h').write_text(header);(tmp/'test.c').write_text(test)
    subprocess.run([os.environ.get('CC_HOST','cc'),'-std=gnu11','-O1','-g','-w','-ffunction-sections','-fdata-sections',
        '-Wl,--gc-sections','-fno-sanitize-recover','-fsanitize=address,undefined','-DLINUX','-DNORMALUNIX','-include','strings.h',
        '-D__BIG_ENDIAN__','-Isrc','-Ivendor/doom/linuxdoom-1.10','-I'+str(tmp),'src/fdindex.c','vendor/doom/linuxdoom-1.10/sounds.c',
        tmp/'test.c','-o',tmp/'check'],check=True)
    def run(blob,mode,fail=False):
        (tmp/'sounds.fda').write_bytes(blob)
        p=subprocess.run([tmp/'check',tmp/'sounds.fda',str(mode)],capture_output=True,env={**os.environ,'ASAN_OPTIONS':'detect_leaks=0'})
        assert p.returncode==(42 if fail else 0),(p.returncode,p.stderr)
        if fail:assert p.stderr.startswith(b'FDA1:'),p.stderr
        return [l.split() for l in p.stdout.decode().splitlines()]
    heard=0
    for mode in range(3):
        entries,_=directory(data,mode);lumps={e[0]:e for e in entries};shown=run(bank,mode)
        for i,(name,at,length,rate,same) in enumerate(shown,1):
            at,length,rate,same=map(int,(at,length,rate,same))
            e=lumps.get(b'DS'+name.upper().encode())
            assert bool(e)==bool(length),name
            if not e:continue
            lump=read_art(data,e);n=struct.unpack_from('<I',lump,4)[0]
            if not 0<n<=len(lump)-8:n=len(lump)-8
            pad=16 if n>32 else 0;wave=lump[8+pad:8+n-pad]
            assert length==len(wave) and bank[at:at+length]==wave and not at&15 and rate==struct.unpack_from('<H',lump,2)[0],name
            # What follows the end goes on at the level of the last sample.
            assert at+length+16<=len(bank) and (not pad or bank[at+length:at+length+16]==lump[8+n-16:8+n]),name
            first=next(int(s[4]) for s in shown if s[1]==str(at) and int(s[2]))
            assert same==first,name
            heard+=1
    def change(offset,body,table=False,head=True):
        b=bytearray(bank);b[offset:offset+len(body)]=body
        if table:
            for mode in range(3):
                at,count=struct.unpack_from('>II',b,16+16*mode);n=(20*count+15)&~15
                struct.pack_into('>I',b,24+16*mode,zlib.crc32(b[at:at+n]))
        if head:struct.pack_into('>I',b,12,zlib.crc32(b[16:64]))
        return bytes(b)
    at,count=struct.unpack_from('>II',bank,48)
    bad=[bank[:40],change(0,b'FDA0'),change(4,b'\0\0\0\0'),change(13,b'\0',head=False),change(48,b'\0\0\0\0'),
         change(52,struct.pack('>I',count+3)),change(8,b'\xff\xff\xff\xf0'),change(at,bytes([bank[at]^1]))]
    for field,value in((8,0x7ffffff0),(8,8),(12,0),(12,0x7fffffff),(16,0),(16,60000)):
        bad.append(change(0,b'F',True))
        b=bytearray(bank)
        for i in range(count):struct.pack_into('>I',b,at+20*i+field,value)
        struct.pack_into('>I',b,56,zlib.crc32(b[at:at+((20*count+15)&~15)]));struct.pack_into('>I',b,12,zlib.crc32(b[16:64]))
        bad[-1]=bytes(b)
    for b in bad:run(b,2,True)
print(f'PASS FDA1 rebuilt byte for byte, {heard} sounds as in the game data, {len(bad)} malformed banks')
