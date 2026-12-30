#!/usr/bin/env python3
"""Build the renderer's index from the finalized FDP1 bank.

A texture's name, width and height are all that the game needs to know. Its
texels are in walls.fdw. The sprite directory has the width and the two signed
offsets of every picture, whose texels are in sprites.fds.
"""
import argparse
import ctypes
import ctypes.util
import os
from pathlib import Path
import struct
import zlib

LZ4 = ctypes.CDLL(os.environ.get("LIBLZ4") or ctypes.util.find_library("lz4") or "liblz4.so.1")
LZ4.LZ4_decompress_safe.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int, ctypes.c_int]
LZ4.LZ4_decompress_safe.restype = ctypes.c_int


def checked(test, msg):
    if not test:
        raise ValueError(msg)


def directory(bank, mode):
    off, count, crc = struct.unpack_from(">III", bank, 16 + 12 * mode)
    raw = bank[off:off + 16 * count]
    checked(len(raw) == 16 * count and zlib.crc32(raw) == crc, "Invalid FDP1 directory")
    seq = [(name.split(b"\0")[0], pos, n) for name, pos, n in struct.iter_unpack(">8sII", raw)]
    return seq, crc


def read_art(bank, entry):
    """Only raw and LZ4-coded non-map resources occur in the index."""
    name, pos, size = entry
    result = bytearray()
    while len(result) < size:
        mode, width, mid, n, m, crc = struct.unpack_from(">BBHIII", bank, pos)
        checked(0 < n <= 32768 and 0 < m <= 32768 and width == 1 and not mid, "Invalid art block")
        data = bank[pos + 16:pos + 16 + m]
        checked(len(data) == m, "Short art block")
        if mode == 1:
            dest = ctypes.create_string_buffer(n)
            checked(LZ4.LZ4_decompress_safe(data, dest, m, n) == n, "LZ4 decode failed")
            data = dest.raw
        else:
            checked(mode == 0 and m == n, "Unsupported art codec")
        checked(zlib.crc32(data) == crc, "Bad CRC for " + repr(name))
        result.extend(data)
        pos += 16 + ((m + 15) & ~15)
    checked(len(result) == size, "Art length mismatch")
    return bytes(result)


def make_section(bank, mode):
    entries, crc = directory(bank, mode)
    ids = {name: i for i, (name, _, _) in enumerate(entries)}

    def read(name):
        return read_art(bank, entries[ids[name]])

    table = bytearray()
    textures = 0
    for tag in (b"TEXTURE1", b"TEXTURE2"):
        if tag not in ids:
            continue
        tx = read(tag)
        num = struct.unpack_from("<I", tx)[0]
        for i in range(num):
            pos = struct.unpack_from("<I", tx, 4 + 4 * i)[0]
            name, w, h = struct.unpack_from("<8s4xHH", tx, pos)
            checked(w > 0 and h > 0, "Empty texture")
            table.extend(struct.pack(">8sHH", name, w, h))
            textures += 1
    sprites = bytearray()
    first = ids[b"S_START"] + 1
    last = ids[b"S_END"]
    for entry in entries[first:last]:
        w, left, top = struct.unpack_from("<H2xhh", read_art(bank, entry))
        sprites.extend(struct.pack(">Hhh", w, left, top))
    body = struct.pack(">IIII", textures, first, last - first, 0) + table + sprites
    body += bytes(-len(body) % 16)
    print(f"mode {mode}: {textures} textures, {last-first} sprites, {len(body)} bytes")
    return body, crc


def build(bank):
    magic, size, modes, crc = struct.unpack_from(">4sIII", bank)
    checked(magic == b"FDP1" and size == len(bank) and modes == 3 and
            zlib.crc32(bank[16:64]) == crc, "Invalid bank")
    out = bytearray(64)
    for mode in range(modes):
        body, key = make_section(bank, mode)
        checked(len(body) <= 262144, "Section exceeds runtime limit")
        struct.pack_into(">IIII", out, 16 + 16 * mode, len(out), len(body), zlib.crc32(body), key)
        out.extend(body)
    struct.pack_into(">4sIII", out, 0, b"FDI2", len(out), crc, zlib.crc32(out[16:64]))
    return out


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("bank", type=Path)
    ap.add_argument("index", type=Path)
    args = ap.parse_args()
    data = build(args.bank.read_bytes())
    tmp = args.index.with_suffix(".fdi.tmp")
    tmp.write_bytes(data)
    tmp.replace(args.index)
