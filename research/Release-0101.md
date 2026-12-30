# 0.10.1 engineering record

## What the second emulator showed

Gopher64 charges the RDP 16 clocks for each rectangle and 16 more for each of its scanlines. On that basis 0.10 waited 6 to 11 ms per picture for wall strips one or two pixels wide. ares charges nothing, so the wait never appeared in earlier results.

## Kept

| Change | ares | Gopher64 |
| --- | ---: | ---: |
| One rectangle for a pair of columns from the same texture page. T steps from one column to the next. | about -1% | -6.5% |
| Walls go to the RDP in groups of 32 during the BSP walk. Flats follow once it is done. | no change over four placements | another -7% |
| Code placement behind the renderer, best of ten | -1% to -2% | not searched |

From the first group until `fd_wall_join`, no line of the canvas may enter the data cache. `fd_wall_begin` drops them all, and short tiers that the CPU draws are written uncached. `engine/tools/checkwall.py` models memory and cache separately and runs the groups as early and as late as possible. It fails if a texture row is not written back, if a cached write reaches the canvas, or if a packed field is left in a command.

## Tried and dropped

- Sending shorter columns to the RDP (12 or 6 rows in solo, 6 or 3 in split screen instead of 24 and 12). Every scene with four players got slower in both emulators, by up to 15% on DM08.
- Groups of 48, 64, 96 and 100. The CPU cost was the same and the wait longer.
- One group per view, with flats after walls. Slower for four players in both emulators.

Of the traversal time on four-player scenes, about 43% goes to emitting columns, mostly short ones, and the rest to clipping and setup. No further traversal change was found that is faster with the same picture.

## Differences from 0.10 in the picture

A run of all 100 maps with 48 pictures each found six maps that differed, apart from the moved three-player board. All of it comes from three causes:

1. 0.10 drew flats before the hardware walls. Where a wall extends over a floor, the wall won. The original draws flats last. MAP15 lost a strip of ledge and MAP22 a wedge of floor.
2. `R_ScaleFromGlobalAngle` used a negative table index when the eye is on a wall's line, and read whatever lay in front of the sine table. MAP27 showed a red line as a result, and one picture of the DM11 replay differs.
3. Merged pairs leave room for more rectangles per view, so fewer columns fall back to the CPU, which rounds slightly differently.

With 1 and 2 applied to 0.10 and the limit of 3 kept in 0.10.1, all 4,800 pictures and game states agree.

## Reproducible images

The two different hashes seen for 0.10 came from the symbol file inside the ROM. It held the folder where the SDK was installed, once through our own files and once through the SDK libraries. Both now use a fixed name. The images measured in `ares/` and `tests/` were made before the second fix. Their code and data are identical to a rebuild. Only the symbol file differs, so their recorded hashes do too.

## Placement

The R4300 caches are direct mapped, and unrelated changes move code and tables onto each other's lines. The same source varied by 1% to 3% between placements. New or enlarged data now sits behind the hot tables (`fd_late_bss` and `fd_stream_bss` in `f64.ld`). Compare several placements before crediting a small change.

## Still open

- No figure here comes from a console. Run `F64-test.z64` on one. If WALLS is small there, the CPU is the limit and traversal is the next target. If it is still several milliseconds, wider rectangles are.
- Concurrent drawing by the CPU and the RDP relies on byte masks in RDRAM writes. The console test compares every picture with the emulators for this reason.
- The inherited 512-entry intersection array in `p_maputl.c` still has no bound.
