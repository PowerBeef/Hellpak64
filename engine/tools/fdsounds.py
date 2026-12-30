#!/usr/bin/env python3
"""Collect the sound effects of the verified FDP bank, unpacked, so that the
game can start one while the rest of it is still on its way. See FDA1.md."""
import struct,sys,zlib
from pathlib import Path
from fdindex import directory,read_art
TAIL=16                          # samples that the mixer may still blend in
def sounds(data,mode):
    """(name, rate, samples with their tail, length) of every effect."""
    entries,_=directory(data,mode)
    for e in entries:
        if not e[0].startswith(b'DS'):continue
        lump=read_art(data,e)
        kind,rate,n=struct.unpack_from('<HHI',lump)
        if kind!=3 or len(lump)<=8:raise ValueError('not a sound: '+repr(e[0]))
        body=lump[8:]
        if not 0<n<=len(body):n=len(body)
        # Sixteen copies of the first and of the last sample frame the sound.
        first=16 if n>32 else 0;length=n-2*first
        tail=body[first+length:first+length+TAIL]
        yield e[0][2:],rate if 0<rate<=51200 else 11025,body[first:first+length]+tail+bytes([tail[-1] if tail else 128])*(TAIL-len(tail)),length
def compile_bank(data):
    waves={};body=bytearray();sections=[]
    for mode in range(3):
        table=b''
        found=list(sounds(data,mode))
        for name,rate,wave,length in found:
            if wave not in waves:
                waves[wave]=len(body);body+=wave+bytes(-len(wave)%16)
            table+=struct.pack('>8sIII',name,waves[wave],length,rate)
        sections.append((len(found),table+bytes(-len(table)%16)))
    head=bytearray(16);at=64
    for count,table in sections:
        head+=struct.pack('>IIII',at,count,zlib.crc32(table),0);at+=len(table)
    head[:16]=struct.pack('>4sIII',b'FDA1',int.from_bytes(data[12:16],'big'),len(body),zlib.crc32(head[16:]))
    return bytes(head)+b''.join(t for _,t in sections)+bytes(body)
if __name__=='__main__':
    b=compile_bank(Path(sys.argv[1]).read_bytes());p=Path(sys.argv[2])
    if '--verify' in sys.argv:
        if p.read_bytes()!=b:raise ValueError('FDA1 differs from rebuilt bank')
    else:p.write_bytes(b)
    print('Sound bank FDA1',len(b),'bytes')
