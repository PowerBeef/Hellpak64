# 0.11 engineering record

The target from here on is real hardware, with ares and Gopher64 as the two test benches. No console was available, so every figure below comes from those emulators.

## Where the time went

A cycle profile of 0.10.1 (ares, charging every cycle to the instruction that caused it) gave 55.0 ms per four-player picture inside the drawing code:

| Kind | 0.10.1 | 0.11 |
| --- | ---: | ---: |
| Executing instructions | 24.2 ms | 23.2 ms |
| Waiting for data cache lines | 25.6 ms | 21.1 ms |
| Waiting for instruction cache lines | 5.2 ms | 3.7 ms |
| Together | 55.0 ms | 48.0 ms |

More than half of the time went to waiting for memory. A simulation of both caches showed that almost a third of that wait came from busy code and variables that evicted each other, not from a lack of room.

## Speed

| Change | Four players | Notes |
| --- | ---: | --- |
| Diagnostic counters only in `BENCH=1`, one setup per wall instead of eight arguments per column, floor and wall addresses without tables | -1.2 ms | `fdwall.c`, `r_segs.c`, `r_plane.c` |
| Cache lines that are about to be overwritten are claimed, not fetched | included above | `FD_CLAIM` in `fdcache.h`. Used for floor spans, wall lists, texture rows and new planes |
| Short wall pieces read textures that are already prepared for the RDP, planes aligned to cache lines, idle sound ramps skipped | -1.6 ms | The last one is `sdk/patches/mixer-idle-ramps.patch` |
| Positions for 211 functions and 118 groups of variables | -3.8 ms | `engine/layout`, `engine/tools/layout`. This includes the cost of the new effects |

The placement is the largest single step. `engine/tools/layout` records the memory accesses of 40 pictures, simulates both caches and searches for positions with fewer collisions. In the simulation the wait for instructions fell from 4.8 to 2.5 ms per picture and the wait for data from 17.8 to 14.6 ms. The rest of the script's padding is filled with functions and variables that are rarely used.

Because the search used the console test's own scenes, it was checked on others:

- Eight maps that were not part of it (DM03, DM05, DM14, DM22, E2M3, E4M2, Phase 2 MAP07 and MAP19) got 11.0% to 11.7% faster with four players and 5.9% to 9.3% with one.
- All 100 maps, 48 pictures each: every map is faster, by 1.6% to 15.4%, median 10.7%. FreeDM with four players went from 39.5 to 34.5 ms and the campaigns with one from 22.7 to 20.6 ms.

These figures include the cost of the new effects.

## Pictures

With the moving liquids switched off (`-DFD_NO_RIPPLE`), all 1,152 pictures of the console test and all 4,800 of the 100 maps are identical to 0.10.1 on the indexed canvas, and so is the state of the game. With them on, 239 of the 1,152 differ, all in views that show a liquid. The other effects run on the RDP after the canvas is finished.

- **Halos** (`fdhalo.c`). Projectiles, explosions, torches, lamps, teleport fog and a few artifacts. The CPU keeps a 12-byte record for each source that it has just drawn, and counts how many of five columns show it between nearer walls, which takes about 0.01 ms. The RDP blends a soft disc in the source's color. Colors are averages over the bright texels of the Freedoom sprites.
- **Moving liquids** (`fdripple.c`). Water, slime, nukage, blood and lava bend along two crossing waves. Copying eight texels at a time keeps a 64 x 64 texture at about 0.3 ms, and all cameras share it. While the camera stands still, the rest of the view comes from the stored picture and only the liquid is drawn again.
- **Smooth light.** Colored light is calculated with 8 bits per channel and stored with 5. The rounding showed as bands and as green or purple tints on gray walls. The RDP now spreads it with an ordered pattern.
- **Even rows.** 200 rows are shown on 240 lines. Every fifth row used to be twice as tall. The RDP now looks up the palette and then blends the two nearest rows.

The picture goes out in strips of textured rectangles. The SDK's own filtered blit uses triangles, which took 27 KB more memory and 0.4 to 0.5 ms more per picture.

## Tried and dropped

- **Shadows on the floor below monsters and items.** They were blended over the finished view, so they also darkened feet and the player's weapon. Doing it properly needs a pass between floors and sprites.
- **Drawing floors with the RSP.** The 64 x 64 textures fill its data memory, and sprites need finished floors, so the order of all views would have to change. Not attempted.

## Fixed on the way

- The stop screen, which names the version and the reason when the game cannot go on, never appeared with a map loaded. Its text screen found no memory, the RDP could still be attached to the canvas, and the text was lost in a blocked output stream. All three are handled now. `N64_EXTRA_CFLAGS="-DFD_SHOTS=12 -DFD_GALLERY=4"` with `TEST=1` provokes a stop in the middle of drawing walls.

## Memory

With a map loaded, the smallest amount of free memory over all 100 maps is 136 KB (Phase 2 MAP30). It was 205 KB in 0.10.1.

## Still open

- No figure here comes from a console. `F64-test.z64` shows its timings on screen.
- The largest costs left in four-player views are floor spans (6.8 ms), wall columns (4.1 ms), wall setup (3.0 ms) and short wall pieces (2.6 ms).
- The inherited 512-entry intersection array in `p_maputl.c` still has no bound.
