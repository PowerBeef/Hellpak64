# Nightshift • What the Sega 32X can teach the Nintendo 64

**D32XR engineering review · 26 December 2026 · Baseline F64 Nightshift 0.8**

**Recommendation.** Keep the 28-byte map nodes as the leading memory experiment. Keep byte-aligned monster sight data as the leading cartridge experiment. Validate pacing before merging either. The most promising visual follow-up is a second lighting table for animated signs and panels. All tests used copies of the project. Nightshift 0.8 remains unchanged.

| Practical question | Finding | Confidence |
|---|---|---|
| Can the cartridge shrink without discarding level data? | 22,904,832 → 22,544,384 bytes, a saving of **352 KiB**. | Built and launched two experimental N64 images. |
| Can the renderer get useful RAM back? | Free or purgeable zone space increased on 100/100 map starts. The median increase was **21,218 bytes** and the peak was **125,400 bytes**. | Measured with both changes present. |
| Did we gain speed? | The combined four-player draw averaged 55.911 ms versus 55.731 ms. Its p95 rose by 2.954 ms. | One synchronized emulator pass per build. No speed win established. |
| Are the images intact? | Three variants each matched the 0.8 image checksums on 3,700 sampled frames. Seven four-player recordings shared the same indexed image digest. | Two diagnostic methods, each with a different scope. |
| What else could fit? | An offline test removed **135,008 bytes** from the filtered flat bank. LZ4 alone captured 112,736 of those bytes. | Exact round trip on the host. Excluded from the ROM figures. |

## 1. The surprising compression result

[DOOM 32X Resurrection](https://github.com/viciious/d32xr/tree/1616013d49e90e232e7336cfa42f4a10baad0732) saves memory by folding the square sector sight table into a triangle. A set bit tells the monster AI that a more expensive line-of-sight test can be skipped. This table has no authority to hide a wall, room or sprite from the renderer.

The [loader](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/p_setup.c#L665-L768) assumes symmetry and limits its allocation to [10,240 bytes](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/doomdef.h#L778). For a missing byte the [lookup](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/p_sight.c#L353-L423) lets the [full geometric test](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/p_sight.c#L637-L642) proceed. On the N64 we can afford to retain all the answers. I moved the symmetry check to the cartridge builder and tested seven representations on Phase 1, Phase 2 and FreeDM 0.13.0.

| Layout across 100 maps | Uncompressed bytes | Bytes in Nightshift packets |
|---|---:|---:|
| Shipped square tables | 1,641,776 | 606,176 |
| D32XR-style upper triangle, uncapped | **822,690** | 352,480 |
| Lower triangle, tight | 822,690 | 349,936 |
| Upper triangle, first entry of each row at bit zero | 835,208 | 365,632 |
| Upper triangle, absolute column bit position preserved | 847,104 | 244,208 |
| Lower triangle of 8 × 8 tiles | 847,480 | 350,272 |
| Lower triangle, fresh byte for each row | 835,208 | **240,736** |

**The extra padding paid for itself.** The last layout spends 12,518 more raw bytes than the tight lower triangle but saves 109,200 bytes after packing. Simply starting each row at bit zero made the upper triangle larger. The two best layouts share a more specific property. The same sector column always occupies the same bit position within a byte. Similar neighborhoods can then appear as repeated byte strings. This is the design rule worth trying on future visibility masks and light masks. It saves 111,744 bytes here compared with the uncapped D32XR-style representation.

All **13,133,712 directed sector pairs** passed exact reconstruction. Every matrix was symmetric with zero unused trailing bits. The aligned layout beat the shipped format on every map and beat the tight upper triangle on 91, tied on five and lost on four. These packet totals include headers and alignment. The packer also checked for deduplication conflicts. The rebuilt game bank fell from 20,560,960 to 20,195,520 bytes. Final image rounding and the code changes left 360,448 bytes of net savings.

### Direct lookup without a row directory

Let `hi` be the larger sector number and `lo` the smaller. Row `hi` includes its diagonal and occupies `1 + (hi >> 3)` bytes. Each complete group of eight rows adds eight equal lengths.

```text
u      = hi >> 3
offset = (4*u + (hi & 7)) * (u + 1) + (lo >> 3)
mask   = 1 << (lo & 7)
```

The prototype keeps the square representation for asymmetry, nonzero padding or no size benefit. It accepts the exact expected length of the two layouts for these specific inputs. A production bank should give the encoding an explicit version and tag, validate the dimensions and lengths before any lookup and test malformed and asymmetric fixtures. Rebuild the dependent render index and flat header whenever the bank changes. Keep save and resource identity independent of on-cartridge encoding.

**Where to look.** Nightshift `engine/tools/fdpack.py`, `p_setup.c` at level load and `p_sight.c` in `P_CheckSight`. The research kit includes `reject.py`, `reject.csv` and the isolated builder `sight.py`.

## 2. Compact the map tree without changing a coordinate

D32XR stores [a 16-byte node and six-byte segment](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_local.h#L124-L152). Its [builder](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/p_setup.c#L319-L449) can encode each child bounding box relative to its parent, with four bits per edge. The [traversal](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_phase1.c#L523-L568) reconstructs those edges. Quantizing an edge would introduce another boundary case where Nightshift decides which side of a wall is visible.

The N64 version already receives signed 16-bit coordinates in the map. I kept all twelve exact values and the two child IDs, then converted a value to 16.16 fixed point only when needed. The 36-byte control shrank just the bounds. The 28-byte version shrank the partitions too. The input audit round-tripped all **96,900 nodes** from the three games. Only the current map occupies this memory.

An important dependency is in `p_sight.c`. It treats the first four fields of a node as a fixed-point partition through a pointer cast. I replaced both casts with an explicit temporary partition. The renderer and point-side tests restore the original fixed-point units before use. The build asserts the structure size. See `probe.py` and the original `r_defs.h`, `p_setup.c`, `r_bsp.c`, `r_main.c` and `p_sight.c` in `engine/vendor/doom/linuxdoom-1.10`.

| Map | Node bytes saved | Sight bytes saved | Combined payload reduction | Observed gain in free or purgeable zone bytes |
|---|---:|---:|---:|---:|
| Phase 1 E1M1 | 16,344 | 1,979 | 18,323 | 18,324 |
| Phase 1 E4M7 | 65,616 | 59,902 | 125,518 | **125,400** |
| Phase 2 MAP28 | **94,176** | 21,388 | 115,564 | 115,624 |

The allocator counter includes purgeable blocks and allocation effects. Its minimum across the first samples rose from 2,313,300 to 2,428,924 bytes. The gain on individual maps ranged from 2,192 to 125,400. Use the **minimum** when budgeting a guaranteed allocation across levels. A larger per-level scratch area should have a fallback and be returned at map change. These numbers do not justify permanently reserving another 120 KiB for every level.

## 3. What happened in ares

### Four players in FreeDM MAP01

The 8 MiB diagnostic in ares v148 drew one four-player image per game tick. Each build ran 32 turning ticks and 112 combat ticks. The fresh stock diagnostic matched the archived 0.8 ROM and ELF hashes. Each row below is a single run, with elapsed time measured by the emulated console across all four views during combat.

| Build | Mean draw + wait, ms | p95, ms | Mean of relevant stage, ms |
|---|---:|---:|---|
| 0.8 | 55.731 | 81.334 | BSP 25.935 · planes 12.506 · masked 3.968 |
| 36-byte nodes | 55.899 | 85.084 | BSP 25.657 |
| 28-byte nodes | **55.460** | **81.192** | BSP 25.790 |
| Exact span-start cache | 55.694 | 83.982 | Planes 12.276 |
| Skip closed columns | 55.639 | 84.492 | Masked 3.969 |
| Aligned sight data | 56.143 | 81.820 | BSP 26.013 |
| 28-byte nodes + aligned sight data | 55.911 | 84.288 | BSP 25.829 · masked 4.300 |

Each stream of **9,216,000 indexed pixels** had the same SHA-256, including the score strips. The tracked player state, world hashes, randomness and sampled lighting counters agreed with 0.8 at every step. This capture precedes final palette conversion, scaling and bloom. The measurements include the end-of-draw wait. Production can run several simulation ticks per draw and overlap some work. Converting these numbers to gameplay FPS would be misleading.

The combined mean rose 0.32% and p95 rose 3.63%. Its masked stage grew despite neither change directly targeting that code. Layout, stalls and interrupts may contribute. A useful next measurement is to alternate repeated builds with matched function placement and fresh starts, report individual run means and p95, and repeat a production movement route. Require reproducible pacing before enabling the changes together.

### Why the first solo run gave a different ending

I ran the existing 960-field Phase 1 E1M1 script on both uninstrumented experimental images and compared the results to the archived 0.8 run. Stock and sight-only each finished at 512 ticks with two kills and zero health. The combined build finished at 513 ticks with three kills and seven health. At **game tick 31**, 0.8 already had forward movement and the combined build was stationary. The same video-field schedule had delivered different gameplay input.

For a controlled test I built a separate E1M1 diagnostic using a fixed command schedule modeled on that route. It drives one player through 512 ticks and renders at 144 predetermined boundaries. It folds the player state, sector and entity hashes, random indices and cumulative sight counters into a rolling 32-bit value each tick. The original and combined builds agreed at all 144 observations, including the cumulative value `cdba7157`. Both recorded **1,116 early sight rejections, 739 detailed checks, two kills and zero final health**.

That result supports the gameplay logic on this route. The new test is a controlled reconstruction, with some command boundaries chosen explicitly where the field log skipped a tick. The free-running outcome stays in the record as a pacing warning. Use both clocks in future comparisons. Fixed game ticks test logic and equivalent drawing work. Fixed video fields test the experience on a running console.

### All 100 maps

The broad pass ran on **ParaLLEl N64**, separately from the ares diagnostics. I compared each of the node-only, sight-only and combined builds directly to the archived **0.8 Enhanced** traces, with the same emulator core digest. Each passed 500 start and movement endpoint samples, 1,000 stationary samples and 2,200 route samples. The indexed and video checksums matched across **11,100 comparisons**. The available world and masked-layer checksums, pose, clipping windows, other tracked fields and filter audits matched too. Only the zone memory counter was allowed to differ. The bundled scripts explicitly select the 0.8 candidate traces because the original sweep also reports differences against the earlier 0.7 reference.

These are finite emulated samples. No physical console test or complete campaign playthrough was performed.

## 4. Texture storage and graphics

### Pack the cold copy and keep the hot path simple

D32XR supports [packed four-bit walls](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_main.c#L539-L554), a [specialized drawing path](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_phase6.c#L392-L410) and [cache expansion](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_phase9.c#L196-L246). Nightshift already has a suitable split between cartridge pages and working data. The first target is the two lower-resolution levels used for distant floors and ceilings.

| Offline flat bank | Bytes including index, directory where needed and padding | Saved |
|---|---:|---:|
| 0.8 FDM1 | 305,424 | 0 |
| One 16-color palette per eligible page | 234,624 | 70,800 |
| Allow separate palettes per level | 221,760 | 83,664 |
| LZ4 or raw per page | **192,688** | **112,736** |
| Best of the above, including LZ4 on palette data | 170,416 | 135,008 |

All 238 pages round-tripped to the original **304,640 palette indices** with each scheme. A single 16-color palette covers 115 pages. The 32 × 32 and 16 × 16 levels separately qualify on 124 and 190 pages. I would first benchmark simple independent LZ4 blocks. The extra palette complexity earns 22,272 more bytes. Keep the 32 expanded slots of 1,280 bytes in `engine/src/fdindex.c`, with bounds checks for compressed lengths, offsets and output size. Account for decoder code, scratch space and integrity metadata in a real build.

Walls have a different tradeoff. Of 242,679 logical direct columns, 132,257 fit a local 16-color palette. Only 3,878 of 14,823 complete direct pages of 16 columns qualify together. These counts include repeated references across games and exclude composite columns. They measure opportunity, not unique ROM bytes. Reconstruct the existing 8-bit indices before the RDP's 256-entry lighting lookup. Switching the hardware palette for every small group could squander the benefit.

### Give luminous surfaces a distinct response to darkness

D32XR provides [two colormap families](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_data.c#L981-L1006) and selectors for [flats](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_phase7.c#L466-L471) and [sprites](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_phase8.c#L288-L294). The following emissive treatment is a Nightshift proposal.

1. Tag two animated signs or light panels and compare them to a painted surface sharing the same bright color. Resolve the current animation frame and wall offset first.
2. Generate a second lighting lookup that keeps selected source indices luminous as the room darkens. Apply it to a whole tagged material only when those indices are unique to the emitter. Otherwise use the 0.8 proposal of a two-bit strength per 4 × 4 texel area, or split the art into spans. A 64 × 128 mask costs 128 bytes per frame.
3. Retain the visible emitter intervals in the cached scene. Clip the soft glow against nearer opaque edges and the player's viewport. Respect invulnerability and fixed palette overrides. Avoid reordering masked layers. A full duplicate of the existing 33 × 256 × 2-byte wall table would cost 16,896 bytes and exceed the smallest memory gain. Start with a small subset of light levels or generate tables on demand.
4. Check a slow pan across a closing door, grate, sign and bright painted control. Measure light on the wrong side of the door, changes across animation frames, palette loads and p95 in four-player mode. Keep one Enhanced renderer. No new graphics setting is needed.

## 5. Performance ideas worth testing next

**Use one light lookup for constant runs.** D32XR [compares lighting at both endpoints](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_phase6.c#L523-L552) and removes the gradient when it cannot matter. In `r_segs.c` use the actual first and last stepped scales for a visible opaque interval. If all intermediate scales are monotonic with no wrap, the same clamped light index at each end proves that one table applies to the whole interval. Calculate the endpoint in wider arithmetic. Fall back on negative scales, wrapping, near-plane trouble or changes to lighting state. Count qualifying columns first. Check thin slivers and decreasing scales, then compare the cost of the branch against the saved work.

**Make predictions pay rent.** The previous Nightshift study found that individual segment IDs from the previous tick predicted 93.81% of visits on MAP01. [D32XR nominates missing textures](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_phase9.c#L23-L124) and [ages cached entries](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_cache.c#L102-L169). Its code supports multiple mip levels, with a [default of one](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_local.h#L154-L155). Combine those ideas by translating per-view predictions to a shared list of needed wall pages. Count misses and rank the candidates by expected waiting time avoided. Admit at most one unpinned page across all cameras when there is slack. Never use a prediction to suppress a draw. The test fight needed only four new flat pages in 112 combat ticks. Look for cold wall misses at doors, rapid turns and split-screen respawns before spending time on a prefetcher.

**Separate preparation from ownership.** The 32X [starts preparation around traversal](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_main.c#L1325-L1367), [publishes new work](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_phase1.c#L259-L277), and [claims ready items](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_phase6.c#L459-L483) across two SH-2 processors. Nightshift can borrow the readiness distinction. The CPU owns clipping and the order of visible intervals. Only fully specified, immutable page work may be queued. Attach a view generation and a page pin, cancel stale hints, and keep an immediate CPU fallback. Protect the existing RSP mixer in `engine/src/i_sound.c`. The N64 already overlaps wall submission with sprite sorting and lighting. Measure the remaining wall join, audio health and command cost before adding any RSP work.

**Reject only with geometric proof.** [D32XR projects endpoints](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_phase1.c#L398-L483) and starts a divide while further tests run. A conservative CPU frustum test could precede expensive exact angle work in `r_bsp.c`. Include a margin for rounding and projection conventions. Keep the exact path for ambiguous cases. The existing `tests/rsp/results/boundary.json` already records a sign disagreement near a plane. Require zero lost visible segments on boundary cases and routes, then compare the entire traversal.

### Ideas to defer

- **Pre-multiplied floor rays.** [D32XR precomputes per-column factors](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_main.c#L805-L818) and [groups plane spans](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/r_phase7.c#L321-L365). A host probe at 448 recorded camera poses tested 1,792,000 hypothetical span starts. Changing the multiplication order changed 3,805 texture addresses. Truncating two more low bits as well changed 15,106. These are synthetic addresses, not counted screen defects. Caching the last starting column while keeping the exact arithmetic did reproduce the pixels, but p95 rose by 2.648 ms.
- **More tests per sprite column.** Inspired by [the covered-column assembly path](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/sh2_sprite.s#L108-L131), I checked the clip opening before texture lookup and division while maintaining stepping and consumed-column markers. The masked pass stayed essentially flat. Reserve further work for dense crowd scenes with measured rejection counts.
- **Directly importing the 32X layout or code.** The upstream [provenance note](https://github.com/viciious/d32xr/blob/1616013d49e90e232e7336cfa42f4a10baad0732/README.md#L101-L109) distinguishes code with different terms. The kit contains original Nightshift experiments and source references. No D32XR code, ROM or assets are bundled.

## 6. Revised engineering order

1. **Keep the controlled E1M1 route** beside the original field-driven route. Add the earlier two-background coverage check before changing visibility. Use both controlled replays and the 100-map checks as regression tests.
2. **Evaluate 28-byte nodes alone in production conditions.** Measure cold map starts, worst free space, continuous solo movement and split-screen cadence. If the hardware budget is tight, this is the candidate with the clearest RAM benefit.
3. **Finish the versioned sight format separately.** Add malformed-input tests, asymmetric matrices and fine-grained timing in monster-heavy fights. Keep the two changes separate until the combined p95 increase is understood. Preserve a raw path for custom maps.
4. **Test constant-light runs and the two luminous materials independently.** Track saved CPU work, palette loads, final image quality and view boundaries. Use the existing Enhanced mode.
5. **Spend complexity only after measuring stalls.** Test simple flat compression against cold transitions. Try page prediction on traces with meaningful misses. Revisit RSP scheduling last.

### Evidence and reproduction

The accompanying **F64-Nightshift-D32XR-Research.zip** includes the updated SQLite reference database, 35 new source anchors, seven replay logs with state tables and hashes, the campaign diagnostics, the three map sweeps, offline probes and rebuild instructions. It requires the existing **F64-Nightshift-0.8-Source.zip** for verification and recreation. The database preserves prior research. All D32XR links are pinned to commit `1616013d49e90e232e7336cfa42f4a10baad0732`. This was a source review of the 32X project and an experimental evaluation on Nightshift. The 32X game itself was not benchmarked.
