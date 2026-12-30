"""Compare all cartridge resources through the actual C decoder against inputs."""
import argparse
import ctypes as c
from pathlib import Path
import os
import subprocess
import tempfile
import struct
import zlib
import fdpack

class Lump(c.Structure):
    _fields_=[('name',c.c_char*8),('handle',c.c_int),('offset',c.c_int),('size',c.c_int)]

def sight_fixtures(fd, target, tmp, release):
    """Exercise format selection and rejection with valid outer checksums."""
    n=16
    rows,flag=fdpack.sight_rows(bytes(32),n)
    if len(rows)!=24 or flag!=1:
        raise ValueError("Bad triangular fixture")
    tagged=bytes(31)+b'\x80'
    folded,flag=fdpack.sight_rows(tagged,n)
    if flag!=1 or fd.verify_sight(folded,len(folded),flag,tagged,len(tagged),n):
        raise ValueError("Lost diagonal bit")
    raw=b'\x02'+bytes(31)
    for sectors,data in [(n,raw),(15,bytes(28)+b'\x80'),(2,b'\x01')]:
        if fdpack.sight_rows(data,sectors)!=(data,0) or fd.verify_sight(data,len(data),0,data,len(data),sectors):
            raise ValueError("Lost directed bit, trailing padding or tiny table")
    for sectors,data in [(0,b''),(n,bytes(31)),(n,bytes(33)),(8192,b'')]:
        try:
            fdpack.sight_rows(data,sectors)
        except ValueError:
            continue
        raise ValueError("Accepted bad source dimensions")
    path=Path(tmp)/'sight.fdp'
    def check(*, version=b'SG01',bits=1,tag=b'REJECT',sectors=26*n,
              payload=folded,size=None,fail=False,damaged=False):
        chain=bytearray(fdpack.compress(payload,1,'REJECT'))
        if damaged: chain[12]^=1
        directory=struct.pack('>8sII8sII',b'SECTORS',64,sectors,
                              tag,64|bits,len(payload) if size is None else size)
        # Only the sight entry is read in this fixture.
        mount=struct.pack('>III',64+len(chain),2,zlib.crc32(directory))
        ext=3*mount+version+bytes(8)
        head=struct.pack('>4sIII',b'FDP1',64+len(chain)+len(directory),3,zlib.crc32(ext))
        path.write_bytes(head+ext+chain+directory)
        target.value=os.fsencode(path)
        table=c.POINTER(Lump)()
        count=fd.fdpack_mount(0,c.byref(table))
        if count>0:
            try:
                if fail or count!=2:
                    raise ValueError("Malformed sight directory accepted")
                buf=c.create_string_buffer(table[1].size)
                status=fd.fdpack_read(c.byref(table[1]),buf)
                if bool(status)!=damaged or (not damaged and buf.raw!=payload):
                    raise ValueError("Unexpected sight packet status")
            finally:
                release(table)
        elif not fail:
            raise ValueError("Valid sight directory rejected")
    check()
    check(bits=0,payload=raw)
    check(bits=0,payload=raw,version=bytes(4))
    check(damaged=True)
    check(version=bytes(4),fail=True)
    check(version=b'SG02',fail=True)
    check(bits=2,fail=True)
    check(bits=0,fail=True)
    check(size=23,fail=True)
    check(size=25,fail=True)
    check(sectors=0,fail=True)
    check(sectors=26*n-1,fail=True)
    check(sectors=26*n+26,fail=True)
    check(tag=b'LINEDEFS',fail=True)
    print("Sight fixtures passed for versions, directed fallback, diagonal, padding, lengths and CRCs.")

def main():
    p=argparse.ArgumentParser()
    p.add_argument('files',nargs='+',type=Path)
    p.add_argument('-i','--input',default=Path('filesystem/cart/games.fdp'),type=Path)
    args=p.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        shared=Path(tmp)/'check.so'
        subprocess.run([os.environ.get('CC','cc'),'-O2','-std=c11','-Wall','-Wextra','-Werror',
                        '-fPIC','-shared','-DFDP_HOST','-D__BIG_ENDIAN__','-Isrc','-Ivendor/doom/linuxdoom-1.10',
                        'src/fdpack.c','tools/namecheck.c','vendor/doom/linuxdoom-1.10/w_wad.c',
                        '-Wno-misleading-indentation','-Wno-unused-but-set-variable','-o',str(shared)],check=True)
        fd=c.CDLL(str(shared))
        bank=os.fsencode(args.input)
        target=c.c_char_p.in_dll(fd,'fdpack_host_path')
        target.value=bank
        release=c.CDLL(None).free
        release.argtypes=[c.c_void_p]
        fd.fdpack_mount.argtypes=[c.c_int,c.POINTER(c.POINTER(Lump))]
        fd.fdpack_read.argtypes=[c.POINTER(Lump),c.c_void_p]
        fd.verify_sight.argtypes=[c.c_void_p,c.c_uint,c.c_uint,c.c_void_p,c.c_uint,c.c_uint]
        with args.input.open('rb') as stream:
            legacy=stream.read(64)[52:56]==bytes(4)
        tables=pairs=folded=0
        for mode,path in enumerate(fdpack.resolve(args.files)):
            table=c.POINTER(Lump)()
            count=fd.fdpack_mount(mode,c.byref(table))
            seq=list(fdpack.get_entries(path.read_bytes()))
            if count!=len(seq):raise ValueError(f'Directory mismatch for {path}: {count}')
            for i,(name,data) in enumerate(seq):
                ent=table[i]
                buf=c.create_string_buffer(ent.size)
                if c.string_at(c.byref(ent),8)!=name or fd.fdpack_read(c.byref(ent),buf):
                    raise ValueError(f'Packet mismatch {path} index {i} {name}')
                expected,flags=data,0
                if name==b'REJECT\0\0':
                    n=len(seq[i-1][1])//26
                    if not legacy:
                        expected,flags=fdpack.sight_rows(data,n)
                    if fd.verify_sight(buf,ent.size,ent.offset&15,data,len(data),n):
                        raise ValueError(f'Invalid sector lookup {path} index {i}')
                    tables+=1
                    pairs+=n*n
                    folded+=flags
                if ent.offset&15!=flags or ent.size!=len(expected) or buf.raw!=expected:
                    raise ValueError(f'Payload mismatch {path} index {i} {name}')
            release(table)
            c.c_int.in_dll(fd, 'fd_mode').value=mode
            fd.W_InitMultipleFiles(None)
            fd.W_CheckNumForName.argtypes=[c.c_char_p]
            last={name.split(b'\0')[0]:i for i,(name,_) in enumerate(seq)}
            for name,i in last.items():
                for test in (name,name.lower()):
                    if fd.W_CheckNumForName(test)!=i:raise ValueError(f'Index mismatch {name}')
            if fd.W_CheckNumForName(b'NOSUCH00')!=-1:raise ValueError('Phantom name')
            fd.release_mount()
            print(f'{path.name}: matched {count} names, lengths, payloads in order. {len(last)} case-insensitive last-win lookups.')
        if tables!=sum(x[3] for x in fdpack.OFFICIAL):
            raise ValueError('Incomplete sight coverage')
        print(f'Sight: {pairs:,} directed pairs checked on {tables} maps ({folded} triangles).')
        sight_fixtures(fd,target,tmp,release)
if __name__=='__main__': main()
