# Indexed game bank

Build from the three original version 0.13.0 IWADs in a directory tree. The
input folder can contain both extracted ZIPs. No component downloads files.

```sh
# Run from the engine directory. Install liblz4 and Python's numpy first.
python3 tools/fdpack.py ../inputs
python3 tools/checkpack.py ../inputs
```

The optional LIBLZ4 variable provides an explicit shared library location on
systems where ctypes cannot find it. The packer checks the expected input
sizes and CRCs and atomically replaces `filesystem/cart/games.fdp`. Totals are
written to standard output. The recorded totals in `fdpack-report.json` used
liblz4 1.10.0 and NumPy. Compressed bytes can vary across encoder versions.
The verifier requires a host C compiler (CC or cc) and loads its own temporary
copy of the reader with local file I/O. It checks every reference and
last-match lookup, including lowercase queries. It never invokes the game.

## Layout

* All metadata is big endian. The game bank preserves WAD entry order, names,
  markers and duplicate references. Every payload except the optional SG01
  encoding is the exact WAD byte stream. SG01 stores the same lookup results
  in a smaller representation for direct use in RAM.
* Bytes 0..15 contain FDP1 plus three u32 fields for total length, directory
  count (3) and the CRC-32 of bytes 16..63. Three triples of u32 start at 16
  (directory offset, entry count and directory CRC). Bytes 52..55 hold
  the SG01 version tag or all zeros for legacy square-only banks. Bytes
  56..63 are reserved and must be zero. The header ends at byte 64.
* A directory entry is 8 raw name bytes followed by u32 position and u32
  decoded length. The position is a 16-byte aligned offset with a four-bit
  flag field in the low nibble. Only flag 1 is defined. It marks SG01 sight
  rows. An empty marker stores zero position. References from any
  mount can share packet chains, proven by content hash plus byte comparison.
* Each independent packet starts with mode u8, original stride u8, intermediate
  size u16 (only modes 5 and 6), source length u32, payload length u32,
  unfiltered CRC-32 u32. A zero-padded payload ends on a 16-byte boundary.
  A lump ends when accumulated decoded lengths equal its directory length.
  For folded REJECT entries, lengths and CRCs cover the compact bytes.
* Mode 0 is literal. Other modes use raw LZ4 blocks. Mode 1 is unfiltered.
  Mode 2 transposes record bytes. Mode 3 takes modulo-16-bit differences
  within little-endian fields and zigzags before transposition. Mode 5 stores
  texture names from sectors/sidedefs in an opaque sorted 8-byte dictionary.
  Mode 6 records the first subsector segment index then packs two counts per
  byte with zero as an escape. The encoder proves the prefix relation first.
* Map pages stop at record boundaries before 32 KiB. Non-map pages stop at
  8 KiB. Every packet chooses the smallest padded option independently.
  The decoder validates all lengths and restores raw bytes before checking
  their CRC. The loader allocates no memory per packet and uses one shared
  64 KiB pair of staging buffers. It is intentionally single-threaded.
* The host verifier compiles with the big-endian preprocessing symbol defined,
  but still runs on the host. Endianness handling is byte-wise, with no
  native word reinterprets. An emulator or console boot is a separate test.


## SG01 sight data

Only the REJECT entry immediately after a level's SECTORS entry may set
flag 1. The bank builder checks that the source is square and symmetric,
trailing bits are zero and the new table would be smaller. Any asymmetry,
nonzero unused input bits or no size benefit preserves the original square
data with flag zero. Invalid dimensions stop the build. The version and flag
are covered by the header and directory CRCs. Older readers reject the
tagged offsets. The current reader accepts legacy square-only banks.

For a level of n sectors the square byte count is `(n*n+7)>>3`. In SG01 the
lower triangle includes its diagonal. Each row starts at bit zero of a fresh
byte. The number of bytes preceding row i is
`(4*(i>>3) + (i&7))*((i>>3)+1)`. Substituting n gives the table length.
For a lookup use the greater sector index as i. The lesser index j selects
byte `j>>3` in that row and bit `j&7` in the byte. No per-row directory or
runtime decompression beyond the ordinary packet reader is needed. Restore
the original square table by writing each directed lookup bit into its WAD
position, with any remaining padding in the last byte set to zero.

The reader checks the dimensions and flag at mount. Level setup checks the
loaded sector count and entry length before using the cached table. The C
lookup used by the game is also compiled by checkpack.py. It is compared
against the source WAD for every ordered pair, with additional fixtures
for the square fallback, format versions, flags, CRCs and malformed sizes.

The 0.13.0 bank has 100 triangles. The 13,133,712 original directed bits are
represented by 835,208 cache bytes across all maps, down from 1,641,776.
Only the current level's table is needed during play. The complete bank
is 20,195,520 bytes using liblz4 1.10.0. Its header identity binds the render
index and lower-resolution flat bank to this build. Regenerate both after
repacking. The engine Makefile declares those dependencies.
