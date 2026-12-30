# Nightshift 0.9 engineering decisions

The [D32XR study](F64-Nightshift-D32XR-Study.md) describes the investigation before this release. References in that historical study to its experiment kit concern the separate research archive. This report records what entered the game and what remains experimental.

## Memory, visibility and the cartridge

- **Keep 28-byte map nodes.** Restoring signed map units at the point of use replaces the previous 52-byte expanded record. The nodes-only test in pairs/nodes-pair measured 28.57 solo and 20.15 four-player movement FPS. Its 11.59 FPS four-player low warrants caution. Both first game ticks occurred at the same fields as 0.8 (83 and 286). The final first wall batch counter appeared one field later in each case (95 and 292). These timestamps include the launcher and initial draw.
- **Keep SG01 sight storage.** The packet carries a version and flags. The packer checks dimensions, symmetry, diagonal and padding before folding the square matrix. Directed data can stay square. The [decoder checks](../engine/tools/FDP1.md) cover bounds and checksums. The supplied levels saved 365,440 bank bytes. All 13,133,712 directed lookups across all 100 maps matched the original data. The 512-tick E1M1 replay included 1,116 early sight rejections and 739 detailed tests.
- **Measure available level memory directly.** Across the [100 first views](../tests/maps/zone.csv), the combined changes increased free or purgeable map-zone space by 2,192 to 125,400 bytes, median 21,218. The largest gain was E4M7. This metric describes the zone allocator. Static BSS grew by 8,204 bytes. Keep the 8 MiB requirement.
- **Keep FDM2.** A page is either one LZ4 block or literal data, with aligned offsets and decoded checksums. The [distance detail bank](../engine/tools/FDM2.md) fell from 305,424 to 193,632 bytes with 220 compressed and 18 literal pages. The directory costs 2,048 resident bytes. The 32-slot decoded cache stays unchanged. All 304,640 palette indices matched a separate derivation. Code, layout and final padding affect how much of the bank savings reaches the finished cartridge.

## Light and scene compositing

SFALL1–4 and FIREBLU1–2 select eight extra lookup rows. Only the appropriate color ramps hold brightness. The renderer records visible emitter regions separately for each player, keeps them with reusable scenes, and clips spill at nearer surfaces. Other walls continue using normal shading. The coarse mask can approximate an edge. Moving grates, closing doors and overlapping effects still deserve playtesting.

The [camera suite](../tests/material/README.md) uses controlled ares scenes. Eight views changed. Two fixed-palette controls remained exact. In camera 4 the green source region rose from a mean green value of 64.2 to 120.8. In camera 8 the blue source rose from 92.5 to 169.8. All three sampled neighboring regions and HUD strips remained unchanged. The regions are recorded in [g9roi.csv](../tests/material/g9roi.csv). The separate whole-map sweep exposed only 13 changed samples, all in E2M3. Most fixed start angles never see these surfaces.

## Equal-work comparison

This [instrumented four-player run](../tests/replay/timings.csv) holds the inputs and simulation steps constant. All variants matched the 9,216,000-byte indexed stream. The combined camera draw and wait excludes simulation. Times in milliseconds cover 112 combat steps after 32 turns. Each row is one capture.

| Test | Mean | 95th percentile | Interpretation |
| --- | ---: | ---: | --- |
| 0.8 · fresh08 | 55.731 | 81.334 | Baseline |
| Nodes and SG01 · sgplay | 54.734 | 80.898 | Retain for memory and storage |
| Same plus constant-light runs · lightplay | 54.958 | 82.105 | Omit the special case |
| Nodes, SG01 and FDM2 · lzplay | 55.243 | 83.071 | Storage benefit, check long frames |
| Complete 0.9 · visplay | 55.174 | 82.190 | Mean fell 1.00%, p95 rose 1.05% |
| 0.9 plus wall prediction · hint | 55.769 | 84.346 | Omit speculative staging |

The emission trial has its own camera suite because this fight does not exercise the new materials. Executable layout also changes between tests. Small deltas should be repeated before assigning a cause. The prediction probe staged a row without I/O or eviction. Only two of 15 predictions helped on 1,401 demands. Its counters add overhead. This does not settle the value of a future page predictor at cold transitions.

The [RSP dispatch test](../tests/dispatch/README.md) batched 811 jobs from four cameras. A shared fence cut the isolated classifier cost by 60.2%. Unshifted classification would incorrectly reject a segment at tick 87. Backing the eye up eight map units avoided that witness on this route but yielded only 1,903 candidate skips in 53,086 visits. CPU visibility remains authoritative. The RSP trial used a synthetic audio workload and has no measured end-to-end FPS gain.

## Reading the ares numbers

[Movement and frame pacing](../ares/RESULTS.md) use the same controller event fields in both releases. Two replayed 0.9 movement windows in pairs/repeat9 reproduced the suite averages. The provisional build in pairs/pre-pair predates material lighting. Do not use its four-player average as the final result. The door route ended with different health and camera angles, so its apparent gain is excluded from performance claims. Output 320 on that route lacked a matching checksum. Both optional images at that position were excluded, leaving output 576 and both 960-field traces. The comparison is based on emulation.

Next, trace the slowest four-player window at fields 1058–1178. Capture wall uploads, flat decodes, masked-sprite time and RDP wait by viewport on the same locked steps, then compare against the other four-player route. Require better tail time and preserved images before enabling any new fast path.

## Evidence and history

F64-Nightshift-References.sqlite preserves 12 sources, 44 concepts and 122 evidence anchors. The tables ending in _09 contain the suite, cadence, timed replay, map memory, camera measurements, dispatch and paired trials. Run `python3 -B research/results.py` from the package root to verify them against the recorded CSVs. The notes table contains the decisions and two machine-readable summaries. Prototype scripts light.py and predict.py are historical experiments for disposable engine copies.

Earlier studies cover [DOOM-FX](DOOM-FX.md), [Quake GBA](Quake-GBA.md), [Hollowmere](Hollowmere.md), [Half-Life and Halo](Renderer-review-07.md) and the [0.8 findings](Findings.md). Paths in these documents refer to the corresponding historical source packages.
