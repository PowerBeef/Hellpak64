# 0.10 engineering record

## Why this combination shipped

The main four-player movement window in ares v148 gained 5.89% in average view throughput and 13.68% in its slowest 120-field rate. The slowest five percent of submission intervals began at about 84 ms instead of 100 ms. The longest fell from 117.04 to 100.29 ms. Three seven-field waits disappeared. Median spacing remained about 50 ms. The second route gained 5.99% in average throughput with a nearly unchanged 84 ms p95. Both routes still have visible hitches.

- The first firefight used to pull several decoded resources into memory at once. For three or four players, p_setup.c now loads up to 96 KiB of selected sound effects and weapon or puff frames during level setup. It skips resident entries and uses reclaimable cache storage. This trades some startup work for fewer surprise loads during play.
- For aim and hitscan attacks, p_map.c and p_maputl.c skip the shooter and objects that cannot be shot before inserting intersections. Each pellet checks the current targets again. Line order, special triggers and the general path remain intact. The two hot translation units also use inline fixed-point multiplication. The inherited 512-entry intersection array still lacks a hard bound at insertion. Extremely dense custom geometry or actor piles could exceed it. The captured tests did not expose an overflow.
- r_plane.c keeps 16 tagged ray entries for the current view. It reuses the scale and trigonometric inputs while preserving the original rounding order. Generation rollover clears the tags. Moving views avoid unnecessary strip work. The 16.16 multiply uses the signed product and combines the high and low halves. Applying the multiply more broadly hurt the replay tail.
- Of 19,090 clipped wall ranges in the diagnostic fight, 6,874 were one or two rays wide. The renderer now skips division by one for a two-ray range and copies up to eight clipping entries inline. The same camera count and visual settings apply throughout.
- In three-player FreeDM, the bottom right panel caches scores and time. Score or map changes refresh the board. Clock updates only require a small area once per second. The player colors also appear on the view strips. The fourth slot stays inactive.

## Separating throughput from pacing

The [full report](../ares/RESULTS.md) compares 15 matched schedules and 11,320 fields per build. Timing uses emulated time, with one observation per video field. Counted views start before submission. The p95 is nearest rank over complete gaps between observed handoffs. A single field is about 16.7 ms. This method cannot resolve sub-field spacing or measure display latency.

The archived 0.9 suite and a fresh 0.9 run agree on throughput, timing, audio metrics and cadence. The new primary four-player trace and two further 0.10 runs agree on game and timing counters, including during recording. The comparison excludes the asynchronous output counter and CRC from this repeat check. The screenshot verifier checks those separately. These deterministic repeats test reproducibility. Their spread cannot estimate the range across maps.

A fixed schedule lets combat paths diverge as the builds sample inputs at different simulation steps. In the separate four-camera MAP01 replay the same 144 game steps produced identical recorded state checks and an identical 9,216,000-byte indexed stream. Timing below covers the final 112 combat steps. The sum adds the measured simulation and split draw including its wait on each step before ranking. Sound and scheduling outside those sections are excluded.

| Combat time in ms | 0.9 mean | 0.10 mean | 0.9 p95 | 0.10 p95 | 0.9 max | 0.10 max |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Simulation | 3.036 | 2.740 | 11.404 | 11.032 | 30.876 | 23.715 |
| Draw and wait | 55.174 | 55.353 | 82.190 | 81.715 | 93.401 | 93.149 |
| Sum | 58.210 | 58.093 | 89.334 | 87.252 | 119.997 | 115.702 |

The controlled gain is much smaller than the moving-route gain. The worst simulation step improved by 23.2%, while the average draw took 0.18 ms longer. A solo gap rose from 83.60 to 100.33 ms. The Phase 2 and secondary duel routes each had one longer maximum by about a field as well. The solo, Phase 2 and secondary duel p95s were steady or better. No claim of a locked frame rate is warranted.

## Trials and next target

The [wall](bsp10-complete/README.md) and [plane](planes10-study/README.md) studies isolate renderer changes against 0.9. In the integrated trials, hot combined the match changes, resource preload and shot path. p added the plane changes, bp also added the narrow wall path. cd combined the narrow wall path with local end-of-range accumulators. cdp added planes to cd. m tested a broader multiplication change. ray was an earlier shot-path trial. visplay and live identify the 0.9 and 0.10 diagnostic replays. The final release used bp with the menu cleanup. Its own traces determine every release figure.

cdp peaked at 21.65 FPS in the main script, slightly above the chosen build. However, its controlled draw p95 was 84.28 ms versus 81.72 ms for the release and 82.19 ms for 0.9. The simpler combination performed better at the stated priority. A single scripted match cannot isolate the contribution of each patch.

The lens09 and lens10 diagnostic builds recorded each camera separately before final menu cleanup. Their instrumentation adds overhead. Camera two spent 8.41 of its 14.82 ms in wall traversal and drawing on this route. The four players submitted the same command and upload counts as in the instrumented baseline. The next useful test is to split wall traversal time from projection and raster work on a second fixed fight. Measure the slowest steps there before changing scene visibility.

## Evidence index

- pace.csv and gaps.csv contain the movement summaries and individual gaps. players.csv summarizes the camera counters. runs/ contains additional capture summaries and primary four-player state traces.
- F64-Nightshift-References.sqlite preserves 12 sources, 44 concepts, 122 source anchors and the historical tables. The tables ending in _10 hold these results. The notes table contains the release identity, map comparison and this record.
- Run `python3 -B research/pacing.py` and `python3 -B research/results.py` from the source root to cross-check the files. Run `python3 -B research/report.py /tmp/Nightshift.html` to regenerate the viewer.
- Release-09.md and the older engineering notes describe earlier packages. Paths in those records refer to the corresponding release.
