#!/usr/bin/env python3
"""Build an indexed, random-access DragonFS game bank from Freedoom 0.13.0.
Usage (from engine): python3 tools/fdpack.py path/to/unpacked/IWADs
Python 3.10+, numpy, shared liblz4 (LIBLZ4 may specify its path).
Generated data retains the original resource order and losslessly encoded contents.
"""
import argparse
from collections import Counter
import ctypes as ct
import ctypes.util
import hashlib
import json
import os
from pathlib import Path
import struct
import zlib
import numpy as np

OFFICIAL = [
    ('freedoom1.wad', 28795076, 0x5B55E156, 36),
    ('freedoom2.wad', 28787748, 0x68A76EB5, 32),
    ('freedm.wad', 22218796, 0xE5636B13, 32)
]
STRIDES = dict(THINGS=10, LINEDEFS=14, SIDEDEFS=30, VERTEXES=4, SEGS=12,
               SSECTORS=4, NODES=28, SECTORS=26, REJECT=1, BLOCKMAP=2)
lib = ct.CDLL(os.environ.get('LIBLZ4') or ct.util.find_library('lz4') or 'liblz4.so.1')
lib.LZ4_versionString.restype = ct.c_char_p

def lz4(data):
    buf = ct.create_string_buffer(lib.LZ4_compressBound(len(data)))
    n = lib.LZ4_compress_HC(data, buf, len(data), len(buf), 9)
    if n <= 0:
        raise ValueError("LZ4 failed")
    return buf.raw[:n]

def remap(x, w):
    a = np.frombuffer(x, dtype='u1').reshape(-1, w)
    nn = 3 if w == 30 else 2
    y = a[:, 4:4+8*nn].copy().view('V8')
    names, ix = np.unique(y.flatten(), return_inverse=True)
    if len(names) > 255:
        return None
    f = np.column_stack([a[:, :4], a[:, 4+nn*8:], ix.reshape(-1, nn).astype('u1')])
    return bytes([len(names)]) + names.tobytes() + f.T.tobytes()

def prefixes(b):
    pairs = list(struct.iter_unpack('<HH', b))
    q = pairs[0][1]
    packed = bytearray((len(pairs)+1)//2)
    outliers = bytearray()
    for j,(n, start) in enumerate(pairs):
        if start != q:
            return None
        q += n
        if not 1 <= n <= 15:
            outliers.extend(struct.pack('<H', n))
            n = 0
        packed[j//2] |= n << ((j%2)*4)
    return b[2:4] + packed + outliers

def transforms(data, w, tag):
    yield 1, data
    if w == 1:
        return
    u = np.frombuffer(data, dtype='<u2').reshape(-1, w//2)
    yield 2, u.view('u1').T.tobytes()
    d = np.diff(u, axis=0, prepend=np.zeros_like(u[:1]))
    z = ((d << 1) ^ (np.uint16(0) - (d >> 15))).astype('<u2')
    yield 3, z.view('u1').T.tobytes()
    if w in (26,30):
        yield 5, remap(data,w)
    if tag == 'SSECTORS':
        yield 6, prefixes(data)

def compress(data, w, tag):
    def pad(n):
        return (n+15) & ~15
    best, mode, mid = data, 0, 0
    for kind, raw in transforms(data, w, tag):
        if not raw or len(raw) > 32768:
            continue
        c = lz4(raw)
        if pad(len(c)) < pad(len(best)):
            best, mode, mid = c, kind, (len(raw) if kind >= 5 else 0)
    header = struct.pack('>BBHIII', mode, w, mid, len(data), len(best), zlib.crc32(data))
    return header + best + bytes(-len(best) % 16)

def get_entries(data):
    tag, n, pos = struct.unpack_from('<4sII', data)
    if tag != b'IWAD' or pos + 16*n > len(data):
        raise ValueError('Invalid directory')
    for i in range(n):
        o, s, name = struct.unpack_from('<II8s', data, pos+i*16)
        if s and o+s > len(data):
            raise ValueError('Lump outside WAD')
        yield name, data[o:o+s]

SIGHT_VERSION = b'SG01'
SIGHT_FOLDED = 1

def sight_rows(raw, count):
    """Keep direction and padding unless the smaller encoding is exact."""
    if not 1 <= count <= 8191 or len(raw) != (count*count + 7)//8:
        raise ValueError("Unexpected REJECT dimensions")
    if count <= 8:
        return raw, 0
    bits = np.unpackbits(np.frombuffer(raw, dtype='u1'), bitorder='little')
    matrix = bits[:count*count].reshape(count, count)
    if bits[count*count:].any() or not np.array_equal(matrix, matrix.T):
        return raw, 0
    packed = b''.join(np.packbits(row[:i+1],bitorder='little').tobytes()
                      for i,row in enumerate(matrix))
    if len(packed) >= len(raw):
        return raw, 0
    return packed, SIGHT_FOLDED

def build(wads, target):
    data_bank = bytearray(64)
    data_bank[52:56] = SIGHT_VERSION
    shared = {}
    stats, codec, total = [], Counter(), Counter()
    for mount, (file, (expected, size, crc, nmap)) in enumerate(zip(wads, OFFICIAL)):
        src = file.read_bytes()
        if len(src) != size or zlib.crc32(src) != crc:
            raise ValueError(f"{file} does not match {expected} v0.13.0")
        seq = list(get_entries(src))
        names = [n.split(b'\0')[0].decode('ascii') for n, _ in seq]
        directory = bytearray()
        maps = 0
        until = -1
        for idx, (name, raw) in enumerate(seq):
            tag = names[idx]
            if not raw and names[idx+1:idx+11] == list(STRIDES):
                maps += 1
                until = idx + 10
            is_map = idx <= until and tag in STRIDES
            w = STRIDES[tag] if is_map else 1
            if len(raw)%w:
                raise ValueError('Unexpected map data layout')
            total['raw_map' if is_map else 'raw_other'] += len(raw)
            flags = 0
            if is_map and tag == 'REJECT':
                total['sight_source'] += len(raw)
                raw, flags = sight_rows(raw,len(seq[idx-1][1])//STRIDES['SECTORS'])
                total['sight_cached'] += len(raw)
                total['sight_triangle' if flags else 'sight_square'] += 1
            key = hashlib.sha256(raw).digest()
            off = 0
            if raw:
                if key in shared:
                    off, other = shared[key]
                    if raw != other:
                        raise ValueError('Nonidentical match')
                else:
                    off = len(data_bank)
                    shared[key] = (off,raw)
                    stride = (32768 if is_map else 8192)//w*w
                    for j in range(0,len(raw),stride):
                        p = compress(raw[j:j+stride],w,tag)
                        data_bank.extend(p)
                        codec[p[0]] += 1
                    total['stored_map' if is_map else 'stored_other'] += len(data_bank)-off
                    total['unique_map' if is_map else 'unique_other'] += len(raw)
            directory.extend(struct.pack('>8sII',name,off | flags,len(raw)))
        if maps != nmap:
            raise ValueError('Incomplete maps')
        struct.pack_into('>III', data_bank, 16+mount*12, len(data_bank), len(seq), zlib.crc32(directory))
        data_bank.extend(directory)
        stats.append(dict(archive=expected,bytes=size,crc32=f'{crc:08X}',maps=maps,lumps=len(seq)))
    struct.pack_into('>4sIII',data_bank,0,b'FDP1',len(data_bank),3,zlib.crc32(data_bank[16:64]))
    if len(data_bank)>63*1024*1024:
        raise ValueError('Exceeds allowed cartridge size')
    target.parent.mkdir(exist_ok=True, parents=True)
    tmp = target.with_suffix('.tmp')
    tmp.write_bytes(data_bank)
    tmp.replace(target)
    return dict(archives=stats,totals=total,packet_modes=codec,
                unique_objects=len(shared),total_bytes=len(data_bank),
                directory_and_header=len(data_bank)-total['stored_map']-total['stored_other'],
                sha256=hashlib.sha256(data_bank).hexdigest(),lz4=lib.LZ4_versionString().decode())

def resolve(files):
    if len(files)==3:
        return files
    if len(files)!=1 or not files[0].is_dir():
        raise ValueError('Provide one folder or three WAD files in order (Phase 1, Phase 2, FreeDM)')
    out=[]
    for name,*_ in OFFICIAL:
        matches=[p for p in files[0].rglob('*') if p.name.lower()==name and p.is_file()]
        if len(matches)!=1:
            raise ValueError('Need exactly one '+name)
        out.append(matches[0])
    return out

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('files',nargs='+',type=Path)
    p.add_argument('-o','--out',type=Path,default=Path('filesystem/cart/games.fdp'))
    args=p.parse_args()
    print(json.dumps(build(resolve(args.files),args.out),indent=2))
