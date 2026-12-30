# FDW3 wall pages

`walls.fdw` holds every wall texture as pages that go into the texture memory of the RDP as they are. The game never puts a texture together from its patches.

A wall that is far away shows only every second or fourth texel. So each texture is there at full, at half and at quarter size, and the RDP shows the average of the texels instead of whichever one it hits. A page of the smaller sizes also covers four or sixteen times as much wall, which saves most texture loads.

`tools/fdwalls.py` puts every texture together exactly as the original game does, repeated to 128 rows. Each 2 × 2 or 4 × 4 block of texels becomes the palette entry closest to its average, by squared RGB distance. A tie goes to the lowest entry. All arithmetic is on integers, so every machine builds the same bank.

| Page | Texels, along the wall × upright | Covers |
|---|---:|---:|
| Full size | 16 × 128 | 16 columns |
| Half size | 32 × 64 | 64 columns |
| Quarter size | 64 × 32 | 256 columns |

Grates, bars, vines and other textures that one can look through have a second set of pages with their holes. A hole is palette entry 247, which no texture uses. A plain average would close thin bars or lose them. So as many blocks are solid as the texture has solid texels, and the blocks with the most of them go first. Among equals, a fixed 8 × 8 pattern spreads the choice. Below its lower end such a texture is empty, where a wall would repeat it.

Every page has 2,048 bytes, one per texel, stored column by column. Narrower textures repeat until the page is full. Equal pages are stored once: the 2,893 textures of the three campaigns need 8,633.

| Bytes | Content |
|---:|---|
| 0 | Magic FDW3 |
| 4 | Bank identity from games.fdp offset 12 |
| 8 | Number of pages |
| 12 | CRC32 of bytes 16 to 63 |
| 16 | Three entries of 16 bytes, one per campaign: offset of its table, number of textures, number of page numbers, CRC32 of the table |

All fields are big-endian. A table starts with one 16-bit number per texture, its place in the list of page numbers that follows. The same number of entries comes again for the textures with their holes. A texture without any points to the same pages twice. A texture that is `w` columns wide (the largest power of two within its width) lists max(1, w / 16) pages at full size, then max(1, w / 64) at half size and max(1, w / 256) at quarter size. Tables are padded to 16 bytes. The pages come last.

The game checks the tables when it opens a campaign. Pages go from the cartridge straight into the page memory of `src/fdwall.c`, without a check and without help from the CPU.

```sh
python3 -B tools/fdwalls.py filesystem/cart/games.fdp filesystem/cart/walls.fdw --verify
```
