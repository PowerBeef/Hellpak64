# FDS1 pictures

`sprites.fds` holds every monster, item, effect and weapon in a form that goes to the RDP's texture memory as it is. The game copies a picture from the cartridge into free memory when it first shows, and the RDP takes it from there.

A sprite that is far away covers fewer pixels than it has texels. Like the walls, each picture comes in three sizes, so that the RDP shows averages instead of whichever texel it hits:

| Size | Used when a pixel spans | Texels of the original in one |
|---|---|---:|
| Full | up to 1.5 texels | 1 |
| Half | up to 3 texels | 2 × 2 |
| Quarter | more | 4 × 4 |

`tools/fdsprites.py` cuts off the empty border first. A block of the smaller sizes is solid if at least half of its texels are, and takes the palette entry closest to their average by squared RGB distance. A tie goes to the lowest entry. A hole is entry 247, which no sprite uses. Pictures of players keep their greens (entries 112 to 127) apart from everything else, because those turn into the color of each player. All arithmetic is on integers, so every machine builds the same bank.

| Bytes | Content |
|---:|---|
| 0 | Magic FDS1 |
| 4 | Bank identity from games.fdp offset 12 |
| 8 | Bytes of all pictures |
| 12 | CRC32 of bytes 16 to 63 |
| 16 | Three entries of 16 bytes, one per campaign: offset of its table, number of sprite lumps, CRC32 of the table, 0 |

All fields are big-endian. A table has eight bytes for each lump between S_START and S_END: where its picture begins, counted in 16 bytes from the first one, then one byte each for the left and the upper border that was cut off, the width minus one and the height. A lump without a picture is all zero. Tables are padded to 16 bytes. The pictures come last. The same picture in several campaigns is stored once: 1,304 remain.

A picture has its three sizes one after another, each padded to 16 bytes. The texels go column by column. A column fills whole words of 64 bits. The RDP loads all of them as a single line, so the two halves of every word in an odd column are already swapped, the way texture memory wants them.

The game checks the tables when it opens a campaign. Pictures go straight from the cartridge into memory, without a check and without help from the CPU.

```sh
python3 -B tools/fdsprites.py filesystem/cart/games.fdp filesystem/cart/sprites.fds --verify
```
