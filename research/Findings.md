# Can Nightshift predict its next frame?

## Decision for the next build

Keep the 0.8 renderer as the reference. The most promising performance experiment is to **predict which wall data to prepare, then let the current camera decide visibility**. The most promising visual experiment is to **give luminous surfaces a small emission mask and stop the glow at a nearer solid edge**. These can be tested independently in the one Enhanced mode. No new preset, lower resolution or dropped simulation tick is needed.

The first priority is still a locked Phase 1 doorway replay. The existing input script ended at zero health in 0.8 and 40 in 0.7, with a 462-unit position difference. The regular solo route slowed by 2.05% too. Fix the replay path before optimizing for that scene. Record commands at game ticks, freeze the seed, compare pose, sector, actor and inventory checks, and measure the first frame that diverges. Preserve both branches as separate stress tests. Test code layout and filtered sampling independently with the same inputs.

## Why these three engines fit together

| Source studied | Idea to bring across | What the Nightshift experiment found |
| --- | --- | --- |
| [DOOM-FX](https://github.com/RandalLinden/DOOM-FX/tree/90af514994d6434b7ba6e74ca9109dad81639a28/source) | Stage segment work ahead of order-dependent wall drawing. Preserve early occlusion. | No individual leaf in the 100 maps reaches the first measured RSP win at 64 segments. Bigger groups waste work. |
| [Quake GBA](https://github.com/HendrixString/Quake-Gameboy-Advance/tree/679e988ffb40cf29b46c0f339953afc42b4ef354) | Reuse visibility hints, constrain lighting by direction and add a second material channel. | A directional mask kept the same lighting results while excluding 79.07% of synthetic crossing tests. The measured overlay phase grew on MAP01. |
| [Hollowmere](https://github.com/PowerBeef/hollowmere/tree/3f374c531137d556fed8383cbee5734c8b80539d) | Use conservative coverage tests, block summaries and checks for missing pixels. | A static occlusion mask caught 4.82% of visited segments. Sprite group summaries matched all replay pixels but raised the cost of their own pass. |

I studied source snapshots and tested original adaptations in Nightshift. I did not run the SNES or GBA titles. The appendix identifies source locations and distinguishes the upstream algorithms from the N64 proposals.

## 1. Predict a small amount of work

I instrumented the traversal in a separate N64 ROM. For each player, three bitsets mark which segments reached the line loop, passed projection into classification, or reached the wall drawer. A split wall counts once in a view even if drawn in multiple intervals. The observer matched the sampled simulation values and the SHA-256 of all 9,216,000 indexed pixels of the 144-tick 0.8 replay.

Of 377,216 possible segment and camera pairs during the 112 combat ticks, 53,086 reached the line loop, 23,445 reached classification and 19,077 reached wall storage. A Hollowmere-inspired test covered 39 distinct camera cells. It flagged 69,607 pairs before traversal, 2,561 at the line loop, 723 at classification and zero at wall storage. The existing traversal had already eliminated most of the apparent opportunity. One map cannot establish a universally safe rejection rule.

**The useful result is temporal overlap.** I estimated how well a previous list of segment IDs predicts the next visit for the same camera. At one tick of separation, a bitset of individual IDs predicted 49,801 of 53,086 visits. It predicted another 2,730 that went unused and missed 3,285. Precision is the share of guesses that helped. Coverage is the share of actual visits predicted.

| Earlier observation | Selection rule | Precision | Coverage |
|---|---|---:|---:|
| 1 tick | Individual IDs | 94.80% | 93.81% |
| 3 ticks | Individual IDs | 86.49% | 83.70% |
| 6 ticks | Individual IDs | 75.27% | 70.06% |
| 1 tick | Every group of 64 with any prior hit | 37.11% | 98.13% |
| 1 tick | Groups with at least 48 of 64 prior hits | 85.73% | 30.49% |
| 3 ticks | Groups with at least 48 of 64 prior hits | 82.44% | 28.63% |

These are offline counts from one stepped fight. Actual release frames can span multiple ticks. A MAP01 mask of 842 bits fits in 106 packed bytes per camera or 108 bytes rounded to words. A pair of word-aligned masks for four players would occupy 864 bytes. The largest level needs 11,330 bits per mask. Cap the budget per level and measure pressure on the data cache.

I also evaluated groups following the actual BSP tree. A cap of 256 segments makes 94.94% of all shipped segments eligible in the static map scan. On MAP01 even a schedule that knows which groups will be touched uses only 53,086 of 178,272 padded lanes, or 29.78%. Only 366 of 1,075 touched groups contributed 64 or more unique visits. The best size for standalone vector math can therefore be a poor fit for drawing the scene.

**Next experiment.** Start with a CPU-only comparison. Mark the per-eye segment IDs as each leaf is reached. Walk last time’s dense groups in the background only when there is spare time. Try staging one compact range of integer endpoints or material IDs. Use current translation, current angle, current door heights and current draw order for every result. Keep the exact CPU fallback on missing, late or stale hints. Discard history at level, camera and discontinuous position changes. Steering, teleporting or reversing must only affect efficiency. Never reject a segment from an old bit or a rounded RSP plane result.

Measure total time including the mark writes, cache pollution, DMA and sound activity. Try disabling the predictor on sparse or rapidly changing views. Require exact CI8 and game-state checks, no gaps in opaque coverage and better release cadence on more than one map. A hit rate by itself cannot establish a win.

## 2. Avoid easy mistakes in the timing data

Three additional diagnostic builds ran the same 144 ticks in ares v148. Each matched the 0.8 indexed image stream, player and world checks and counters for lighting. The table measures the 112 combat draws. Times are milliseconds for all four cameras. Each configuration ran once. Whole-frame timing includes the wait at the end of the diagnostic draw.

| Prototype | Work being targeted | Target mean | Draw and wait mean | Draw and wait p95 |
|---|---|---:|---:|---:|
| 0.8 control | Sprites and masks | 3.968 | 55.731 | 81.334 |
| Groups of 4 | Sprites and masks | 4.203 | 55.237 | 84.714 |
| Groups of 8 | Sprites and masks | 4.123 | 55.297 | 81.936 |
| 0.8 control | Overlay | 2.122 | 55.731 | 81.334 |
| Directional barriers | Overlay | 2.164 | 55.340 | 84.473 |

For the groups of eight, the masked pass grew by 0.155 ms while the unrelated BSP phase fell by 0.502 ms. Similar shifts occurred in every variant. The builds changed code placement and interrupt timing. Their lower whole-frame means do not demonstrate a faster sprite or lighting algorithm. All three had a higher p95 and stay outside the tested release.

The Quake-inspired host test checked every proposed exclusion against the exact crossing calculation and reproduced 937,571 light gains at 35,128 positions. A byte per edge stores all eight directions using 768 bytes for four shooters. The game still walks the list. The replay had just 31 muzzle events, 374 successful light transfers and 43 blocked ones. The prototype paid to build masks even for flashes with little work. Reserve a second trial for dense receivers with repeated rays, then measure mask construction during the simulation tick as well as the overlay.

## 3. Give light a material identity

Try two animated luminous wall materials. Pack a two-bit emission strength per 4 × 4 texel square, only 128 extra bytes per 64 × 128 texture. Resolve the current animation and wall phase before reading the mask. Use Nightshift’s existing visible wall intervals. Capture tagged materials even in the absence of a muzzle flash. Preserve this information when restoring a cached scene. This can distinguish a glowing panel from an equally bright painted surface.

Use Hollowmere’s treatment of nearby edges to limit blur at a doorjamb. Keep the center sample, and reduce the neighbor tap when a closer opaque wall interrupts the emitting surface. Handle grates, skylines and unknown depth separately. Check the final video output using a slow sweep past a door, liquid, sign and grate. Measure light leakage onto the dark side, brightness on the emitter, frame-to-frame jumps, empty-scene cost and four-player boundaries.

Before accepting any occlusion shortcut, draw a frozen scene from cold caches over two different initial fills. Compare only the required opaque rectangle before sprites, fuzz, glow and HUD. Check retained backgrounds separately. This detects holes even if both comparison builds happened to leave the same old pixels behind.

## Order for 0.9

1. Lock the Phase 1 route and add the two-fill coverage check. Keep the existing state-matched four-player fight and the original release routes.
2. Test per-camera work prediction on the CPU with explicit overhead counters. Compare with a conservative bounding-box rejection test using Doom’s exact angle conventions. Keep them separate until each has a measured benefit.
3. Prototype the two luminous materials and depth-aware glow. Require a visible improvement at door edges without a cadence regression.
4. Revisit the RSP only after measuring useful work at the actual dispatch point. Defer unconditional sprite summaries and unconditional flash masks. Retain the single Enhanced presentation.
