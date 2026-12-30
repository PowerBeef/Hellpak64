#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Unpack the songs and the instrument bank and turn them little-endian, for the
host test of the mixer. prepare.py MUSIC_FOLDER OUT_FOLDER"""
import sys
from pathlib import Path
from struct import pack,unpack_from,calcsize
import ctypes
LZ4=ctypes.CDLL('liblz4.so.1')

def unpack_asset(b):
    assert b[:4]==b'DCA5'
    def number(i):
        v=s=0
        while 1:
            c=b[i];i+=1;v|=(c&127)<<s;s+=7
            if c<128:return v,i
    size,i=number(5);full,i=number(i);_,i=number(i)
    out=ctypes.create_string_buffer(full)
    assert LZ4.LZ4_decompress_safe(b[len(b)-size:],out,size,full)==full
    return out.raw

def swap(kinds,b,at=0):
    return pack('<'+kinds,*unpack_from('>'+kinds,b,at))

def song(b):
    d=unpack_asset(b);assert d[:4]==b'MD64'
    return swap('4sBBHIIIIII',d)+d[32:]

ENV='hhhhfhhh'
def bank(b):
    magic,version,flags,presets,regions,samples,tables,size,data=unpack_from('>4sBBHHHIII',b)
    t=unpack_asset(b[tables:tables+size]);o=b''
    kinds=[('HBBHHI',presets),('HBBBBBBbbhhhf'+ENV+ENV+'hH',regions),('IIQIIIIIBBH',samples)]
    at=0
    for k,n in kinds:
        for _ in range(n):o+=swap(k,t,at);at+=calcsize('>'+k)
    out=bytearray(b)
    out[:24]=swap('4sBBHHHIII',b)
    for i in range(samples):
        s=unpack_from('>II',t,presets*12+regions*60+i*40)[0]
        out[s:s+32]=swap('4sbbbbiiiiII',b,s)
        n=unpack_from('>i',b,s+12)[0]
        out[s+32:s+32+2*n]=swap(f'{n}h',b,s+32)
    del out[tables:];out+=o
    return bytes(out)

src,dst=map(Path,sys.argv[1:3])
dst.mkdir(parents=True,exist_ok=True)
(dst/'bank.sf64').write_bytes(bank((src/'bank.sf64').read_bytes()))
n=0
for f in sorted(src.glob('[012]/*.mid64')):
    (dst/f'{f.parent.name}-{f.name}').write_bytes(song(f.read_bytes()));n+=1
print(n,'songs')
