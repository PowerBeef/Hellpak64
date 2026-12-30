# FDA1 sound effects

`sounds.fda` holds every sound effect the way the mixer reads it: 8-bit unsigned samples without compression. A sound starts as soon as its first few kilobytes are in memory, and the rest follows while it plays.

Every effect of the game data begins and ends with 16 copies of one sample, which are not part of the sound. `tools/fdsounds.py` leaves out the first 16. Sixteen bytes stay behind the end, because the mixer blends each sample with the next one.

| Bytes | Content |
|---:|---|
| 0 | Magic FDA1 |
| 4 | Bank identity from games.fdp offset 12 |
| 8 | Bytes of all samples |
| 12 | CRC32 of bytes 16 to 63 |
| 16 | Three entries of 16 bytes, one per campaign: offset of its table, number of sounds, CRC32 of the table, 0 |

All fields are big-endian. A table has 20 bytes for each sound: its name without DS in eight bytes, then where its samples begin, counted from the first one, their number and their rate in Hz. Tables are padded to 16 bytes. The samples come last. Each sound begins at a multiple of 16 bytes. Equal sounds are stored once, also across campaigns, and share their memory in the game.

The game checks the tables when it opens a campaign. Samples go straight from the cartridge into memory, without a check and without help from the CPU.

```sh
python3 -B tools/fdsounds.py filesystem/cart/games.fdp filesystem/cart/sounds.fda --verify
```
