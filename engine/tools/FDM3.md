# FDM3 floor pages

A page holds one floor or ceiling texture for the RDP: 64 × 64, 32 × 32 and 16 × 16 texels with 4 bits each, and the 16 entries of the game palette that they use. Texture memory takes the largest level (2,048 bytes) beside 16 light palettes, which 256 colors would not allow.

`tools/fdmip.py` chooses the 16 colors for each texture. It minimizes the squared RGB distance over all three levels, which count alike, starting with a greedy choice and then exchanging single colors until nothing improves. The smaller levels aim at the average of each 2 × 2 or 4 × 4 block of the original. All arithmetic is on integers, so every machine builds the same bank. Of the 238 textures, half stay within 0.11 of 255 levels per channel on average and 95% within 2.6. The first distance level of 0.11, which had all 256 colors at its disposal, was 2.2 away from the true block average. With 16 colors it is 2.4.

| Bytes | Content of a page |
|---:|---|
| 0 | 64 rows of 32 bytes, the left texel in the high bits |
| 2,048 | 32 rows of 16 bytes |
| 2,560 | 16 rows of 8 bytes |
| 2,688 | 16 palette entries, in ascending order and padded with zeros |

All fields of the bank are big-endian. It starts with the magic FDM3, followed by the 32-bit bank identity from games.fdp offset 12, the 32-bit page count and the CRC32 over the lookup rows and the padded directory. Three lookup rows of 256 bytes, one per campaign, hold page numbers starting at one. Zero marks an unused flat. The directory starts at byte 784 with one eight-byte entry per page.

| Entry offset | Width | Meaning |
|---|---:|---|
| 0 | 2 | Absolute page offset in 16-byte units |
| 2 | 2 | Stored bytes excluding padding. 1 through 2,688 indicate raw LZ4. 2,704 indicates a literal page. |
| 4 | 4 | CRC32 of the decoded page |

The directory and each block are padded to a multiple of 16 bytes. All pages are contiguous after padding. The encoder keeps LZ4 only when it saves at least one aligned transfer unit. The reader checks the directory at first use, then requires the exact decompressed length and a matching checksum. It runs on the main thread only.

The game keeps pages in its memory zone, each followed by its 16 colors in all 34 light levels (`src/fdfloor.c`). A page can be evicted once the RDP has finished the view that shows it.

From the engine root run the following with Python 3, NumPy, liblz4 and a host C compiler supporting ASan and UBSan.

```sh
python3 -B tools/fdmip.py filesystem/cart/games.fdp filesystem/cart/flats.fdm --verify
python3 -B tools/checkmip.py
```

The second test runs the game's C code with host-backed DragonFS, reads all pages in forward and reverse order and rejects 18 malformed banks. The separate tests/detail/verify_bank.py checks every texel against the supplied IWADs with its own palette search.
