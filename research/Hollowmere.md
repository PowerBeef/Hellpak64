# Hollowmere on GBA • What transfers to F64 Nightshift

I reviewed [PowerBeef/hollowmere at 3f374c53](https://github.com/PowerBeef/hollowmere/tree/3f374c531137d556fed8383cbee5734c8b80539d). The references below point to that snapshot. The experiments use the supplied FreeDM MAP01 data and Nightshift 0.8 traces. I did not run the GBA game or transplant its code. The proposed N64 changes are unshipped.

**First experiment**. Use Hollowmere’s block tests to skip groups of wall records during sprite clipping. It is a small, exact test with a known memory ceiling. Separately, a spatial mask looks tempting on this map. Its raw coverage overstates its value because Nightshift already prunes much of the geometry.

## 1. Skip work without changing the image

[Hollowmere’s wall pass](https://github.com/PowerBeef/hollowmere/blob/3f374c531137d556fed8383cbee5734c8b80539d/engine/src/render.iwram.c#L374-L394) stores nearest and farthest wall depth and the nearest lintel depth per eight columns. [Object rejection](https://github.com/PowerBeef/hollowmere/blob/3f374c531137d556fed8383cbee5734c8b80539d/engine/src/objects.c#L60-L83) tests whether any part can show. [Vertical faces](https://github.com/PowerBeef/hollowmere/blob/3f374c531137d556fed8383cbee5734c8b80539d/engine/src/objects.iwram.c#L214-L234) also use the opposite result. A face clear of every wall and lintel can bypass two tests. The valuable idea is proving when a detailed test has only one possible outcome.

Nightshift’s `r_things.c` lines 935–1030 walk all draw segments backwards per sprite. An intervening grate can require drawing even when it does not clip the sprite. The light grid in `fdvisibility.h` omits such openings and is unsafe for this job.

- Group eight consecutive **draw records** in their original order. Store the union of their horizontal bounds as two 16-bit integers and the maximum of both endpoint scales as a 32-bit integer. Any masked wall forces the scale sentinel INT32_MAX. The 640-record cap in `r_defs.h` line 55 requires at most 80 summaries, 640 bytes in one scratch buffer shared sequentially by the cameras.
- A group outside the sprite’s horizontal bounds is irrelevant. If its maximum scale is strictly smaller than the sprite’s, every member is behind it and incapable of a required masked draw. Otherwise run the current exact reverse walk. Handle a partial group and equal scales conservatively. Leave the final masked pass unchanged.
- Build once after geometry preparation or a retained scene restore (`fdscene.c` lines 158–166). For very few sprites the construction cost can exceed the savings. Compare a plain scan, groups of four and groups of eight across sprite counts. Record group hits, candidate checks and total masked time including preparation.

The 112 combat samples in `tests/replay/timing.csv` average **3.97 ms** in the entire masked phase, with a 95th percentile of 7.62 ms. Only part of that phase is eligible. Test bars, stacked sprites, partially hidden pickups and retained views. Require identical indexed images and unchanged game state in synchronized replay. Use release builds in ares to check for net speedup.

## 2. Measure the visibility mask *after* the BSP

[Hollowmere’s compiler](https://github.com/PowerBeef/hollowmere/blob/3f374c531137d556fed8383cbee5734c8b80539d/engine/tools/visibility.py#L9-L45) checks complete camera cells against padded static prop bounds. A continuous band of masonry has to cover the entire intervening ray bundle. It deduplicates identical lists. [The runtime](https://github.com/PowerBeef/hollowmere/blob/3f374c531137d556fed8383cbee5734c8b80539d/engine/src/objects.c#L37-L47) can fall back to all props and [adds dynamic props separately](https://github.com/PowerBeef/hollowmere/blob/3f374c531137d556fed8383cbee5734c8b80539d/engine/src/objects.c#L96-L104).

**Host probe**. Run `python3 -B research/hollow-probe.py` from the source archive root. This original Python test checks full segments instead of props. It expands each 128-unit camera cell by two map units, shortens each candidate blocker by two at either end, and checks the rays from all four cell corners to both ends of a target segment. With the eye and target strictly on opposite sides, the crossing height is bounded by those extreme rays. Integer cross-products avoid division. Only a single axis-aligned, one-sided line with no special can qualify as the barrier. This is a conservative geometric screen in continuous space. Doom’s angle rounding, clipped columns and malformed geometry still need separate tests.

| FreeDM MAP01, combat ticks 33–144 | Count |
|---|---:|
| Camera observations, four per tick | 448 |
| Distinct visited cells | 39 |
| Qualifying barriers | 261 |
| Segments per observation | 842 |
| Separated pairs across all observations | 69,607 / 377,216 (18.45%) |
| Distinct masks | 39 |
| Packed cost for those cells only, excluding index | 4,134 bytes |

This is the fraction across **every segment on the map**, including walls behind the camera and whole branches that the BSP skips. The 39 masks are all different. The test yields no deduplication within this sample. The script returns one byte per segment for ease of inspection. Actual candidate bits would take 106 bytes per cell. The table does not estimate map-wide storage or rendering time.

The decisive second measurement is the intersection with actual `R_AddLine` visits, measured separately. Index by the camera’s signed 16.16 XY shifted down 23 bits and the original zero-based SEGS ordinal. Count which flagged visits reach `R_StoreWallRange` in the reference. Any such case needs investigation before a live rejection. Discard the lookup if too few visited segments qualify. Keep `R_VisitSector`, sprite discovery, portal reclassification, line discovery for the automap and the recorded-projection path intact (`r_bsp.c` lines 671–738 and 787–822). Unknown cells and unverified levels always use ordinary traversal.

## 3. Reduce halo bleed at depth breaks

[Hollowmere’s near-edge rule](https://github.com/PowerBeef/hollowmere/blob/3f374c531137d556fed8383cbee5734c8b80539d/engine/src/lighting.c#L35-L44) avoids sampling an adjacent room when one pixel of a row pair peeks past the wall. Its [wall quad](https://github.com/PowerBeef/hollowmere/blob/3f374c531137d556fed8383cbee5734c8b80539d/engine/src/rasm.s#L1315-L1348) checks surface identity before grouping columns. [Two pairs remain the fallback](https://github.com/PowerBeef/hollowmere/blob/3f374c531137d556fed8383cbee5734c8b80539d/engine/src/render.iwram.c#L442-L450).

Nightshift’s horizontal glow filter in `fdfx.c` lines 245–316 already has a coarse wall scale per sample column. It mixes neighboring energy before consulting that depth. Try suppressing only the neighbor tap when the nearer opaque surface clearly interrupts a bright background. Precompute adjacent depth differences once per column. Preserve the central tap and avoid brightening either side when a tap is removed. A zero depth can be sky or an opening, so evaluate those cases separately. The physical muzzle ray tests stay intact.

Use a moving bright-liquid edge, a dark jamb against a lit hallway and a masked grate seen from both sides. Compare the final video images and brightness across the same edge during a slow pan. Reject visible seams, temporal popping, viewport leakage or an expensive pass. Indexed image comparisons alone will miss this effect because it occurs after the game canvas is drawn.

## 4. Borrow the scheduling logic for one Enhanced mode

[Hollowmere’s controller](https://github.com/PowerBeef/hollowmere/blob/3f374c531137d556fed8383cbee5734c8b80539d/engine/src/runtime.c#L163-L213) reacts quickly to overload, waits for sustained headroom to recover and remembers a failed upgrade at a particular camera pose. Its [light-table builder](https://github.com/PowerBeef/hollowmere/blob/3f374c531137d556fed8383cbee5734c8b80539d/engine/src/lighting.c#L151-L202) can prepare one angular slice at a time while a completed table remains available.

Apply this only to **optional preparation**. For example, prepare the next animated flat page during spare time, cancel on map changes and keep the exact requested page on a miss. Avoid trigger thresholds copied from the GBA or a lower-resolution mode. In the 0.8 replay, `fd_rdp_flat_loads` rises from 6 at tick 32 to 10 at tick 144. Four loads over the whole fight make that particular prefetch a low priority. First look for repeated page stalls in campaign maps. Measure the extra traffic and FIFO evictions against misses eliminated.

## 5. Catch a missing pixel even when the old image looks plausible

[Hollowmere’s sweep](https://github.com/PowerBeef/hollowmere/blob/3f374c531137d556fed8383cbee5734c8b80539d/engine/tools/sweep.py#L40-L58) draws the same frozen view over two different initial colors. [Its camera grid](https://github.com/PowerBeef/hollowmere/blob/3f374c531137d556fed8383cbee5734c8b80539d/engine/tools/sweep.py#L82-L95) staggers headings near corners. This is especially useful before taking visibility shortcuts.

In Nightshift, freeze the same pose, animation and random state in two independent cold runs. Invalidate projection and retained scene caches. After all relevant fences and immediately before opaque drawing, fill only the required world viewport with different indexed values. Compare that rectangle after wall and plane completion and before sprites, fuzz, glow or HUD. A difference identifies background dependence. Test retained views separately by poisoning only the rows the restore contract requires. Surround neighboring views with unchanged guards. This complements identical-image comparisons because the baseline itself may leave holes in the same places.
