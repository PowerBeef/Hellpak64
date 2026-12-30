# Nightshift 0.10.1 compared with 0.10 in ares v148

Both builds use Enhanced for all 15 matching controller schedules and 11,320 active video fields. These results cover one full suite per build. Separate trial sets should be evaluated independently.

0.10 ROM SHA-256 `0e0659f07ff98dad73b797ddee60aec45c81343b1a476219412a73f90c56d43f`

0.10.1 ROM SHA-256 `6a57d6a3aad771a2b33d50574b55b5a2a3341e719c452a10907460ed3410d90b`

## Movement throughput

| Scene and fields | 0.10 FPS | 0.10.1 FPS | Change | 0.10 low | 0.10.1 low | 0.10 ticks/s | 0.10.1 ticks/s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| solo-rdp 846–1246 | 29.61 | 29.31 | -1.01% | 24.43 | 23.93 | 34.85 | 35.00 |
| four-rdp 1010–1410 | 21.50 | 21.35 | -0.69% | 13.46 | 12.84 | 35.00 | 35.00 |
| door 150–810 | 31.27 | 27.55 | -11.88% | 20.94 | 18.44 | 35.08 | 34.99 |
| phase2 168–314 | 33.60 | 33.60 | -0.00% | 32.90 | 33.40 | 35.24 | 34.83 |
| duel 295–565 | 26.37 | 26.59 | +0.84% | 21.44 | 21.69 | 35.01 | 35.01 |
| trio 390–590 | 30.51 | 30.21 | -0.98% | 26.92 | 26.42 | 35.00 | 35.00 |
| quad 410–810 | 23.14 | 23.41 | +1.13% | 14.96 | 14.96 | 35.15 | 35.00 |
| phase2-rdp 500–700 | 34.10 | 34.40 | +0.88% | 33.40 | 33.90 | 35.00 | 35.00 |
| duel-rdp 380–650 | 25.59 | 25.59 | +0.00% | 20.94 | 21.19 | 35.01 | 35.01 |
| trio-rdp 580–830 | 31.27 | 31.43 | +0.51% | 26.59 | 27.09 | 34.94 | 34.94 |

## Stationary throughput

| Scene and fields | 0.10 FPS | 0.10.1 FPS | Change | 0.10 low | 0.10.1 low | 0.10 ticks/s | 0.10.1 ticks/s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| solo-rdp 150–360 | 35.04 | 35.04 | +0.00% | 34.40 | 34.40 | 35.04 | 35.04 |
| solo-rdp 605–815 | 35.04 | 35.04 | +0.00% | 34.40 | 34.40 | 35.04 | 35.04 |
| four-rdp 380–570 | 34.79 | 34.79 | +0.00% | 34.40 | 34.40 | 34.95 | 34.95 |
| four-rdp 804–994 | 35.03 | 34.71 | -0.90% | 34.52 | 34.02 | 34.95 | 34.95 |

FPS counts started player views divided by active players and elapsed emulated seconds. A low is the minimum overlapping 120-field rate. Earlier stationary windows precede the pause. Later stationary windows follow it. Identical controller events can still cause different routes during combat.

## Time between full-frame submissions

| Scene and fields | Intervals 0.10 / 0.10.1 | 0.10 median | 0.10.1 median | 0.10 p95 | 0.10.1 p95 | 0.10 max | 0.10.1 max |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| solo-rdp 150–360 | 122 / 122 | 33.38 | 33.42 | 50.17 | 50.17 | 66.92 | 66.85 |
| solo-rdp 605–815 | 122 / 122 | 16.75 | 33.38 | 50.17 | 50.17 | 66.85 | 66.85 |
| solo-rdp 846–1246 | 198 / 195 | 33.44 | 33.44 | 50.17 | 50.17 | 100.33 | 100.29 |
| four-rdp 380–570 | 109 / 109 | 33.42 | 33.42 | 33.48 | 33.48 | 50.17 | 66.85 |
| four-rdp 804–994 | 110 / 109 | 33.42 | 33.42 | 33.48 | 33.48 | 50.17 | 66.85 |
| four-rdp 1010–1410 | 142 / 141 | 50.10 | 50.12 | 83.58 | 83.60 | 100.29 | 117.02 |
| door 150–810 | 343 / 303 | 33.42 | 33.44 | 50.17 | 66.85 | 83.60 | 100.29 |
| phase2 168–314 | 82 / 82 | 33.42 | 33.42 | 33.48 | 33.48 | 66.85 | 50.17 |
| duel 295–565 | 117 / 118 | 33.44 | 33.44 | 50.17 | 66.85 | 83.54 | 66.85 |
| trio 390–590 | 101 / 100 | 33.44 | 33.42 | 50.17 | 50.17 | 66.85 | 66.85 |
| quad 410–810 | 153 / 155 | 33.46 | 33.46 | 83.58 | 83.54 | 100.29 | 83.60 |
| phase2-rdp 500–700 | 114 / 115 | 33.42 | 33.42 | 33.48 | 33.48 | 50.17 | 33.48 |
| duel-rdp 380–650 | 114 / 114 | 33.44 | 33.44 | 66.85 | 66.81 | 66.85 | 66.85 |
| trio-rdp 580–830 | 130 / 131 | 33.42 | 33.44 | 50.17 | 50.17 | 66.88 | 66.85 |

Milliseconds between observed handoffs for a whole frame, sampled once per video field. Resolution is about 16.7 ms. Percentiles use nearest rank over complete intervals. See cadence.csv for counts of fields with multiple submissions, whose adjacent intervals are excluded. These figures do not measure display latency.

## Intervals with a slower measurement

| Scene and fields | FPS difference | Low FPS difference | P95 difference (ms) |
| --- | ---: | ---: | ---: |
| solo-rdp 846–1246 | -0.2991 | -0.4988 | +0.000 |
| four-rdp 380–570 | +0.0000 | -0.0007 | +0.000 |
| four-rdp 804–994 | -0.3148 | -0.4989 | +0.000 |
| four-rdp 1010–1410 | -0.1494 | -0.6229 | +0.021 |
| door 150–810 | -3.7164 | -2.4923 | +16.687 |
| phase2 168–314 | -0.0006 | +0.4978 | +0.000 |
| duel 295–565 | +0.2218 | +0.2497 | +16.687 |
| trio 390–590 | -0.2993 | -0.4988 | +0.000 |

Differences show 0.10.1 minus 0.10. This table includes every lower average rate, lower 120-field low or longer p95, even when another metric improved. Tiny shifts below one field can reflect sampling. Check route divergence and repeated trials before assigning a cause.

## CPU time on the moving routes

| Scene | Cameras | BSP | Planes | Sprites and masks | Wall joins | Overlay |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| solo-rdp | 19.385 / 17.811 | 7.745 / 7.004 | 4.695 / 4.177 | 2.652 / 2.347 | 0.007 / 0.006 | 2.142 / 2.181 |
| four-rdp | 38.009 / 37.979 | 16.668 / 17.165 | 7.555 / 7.434 | 3.353 / 3.343 | 0.017 / 0.026 | 1.931 / 1.979 |
| door | 18.192 / 22.487 | 7.631 / 9.035 | 5.075 / 6.118 | 1.860 / 2.810 | 0.007 / 0.013 | 2.007 / 2.184 |
| phase2 | 19.248 / 19.002 | 9.131 / 8.881 | 6.399 / 6.603 | 0.768 / 0.832 | 0.009 / 0.011 | 1.648 / 1.637 |
| duel | 29.290 / 28.926 | 15.760 / 16.614 | 6.611 / 6.591 | 2.054 / 2.158 | 0.019 / 0.019 | 1.793 / 1.845 |
| trio | 22.650 / 22.598 | 10.547 / 10.810 | 5.057 / 5.107 | 1.905 / 1.969 | 0.010 / 0.020 | 1.522 / 1.561 |
| quad | 35.472 / 35.359 | 16.879 / 17.317 | 7.626 / 7.597 | 3.394 / 3.534 | 0.021 / 0.031 | 1.942 / 1.987 |
| phase2-rdp | 13.359 / 13.018 | 6.023 / 5.777 | 4.093 / 4.051 | 1.234 / 1.279 | 0.007 / 0.008 | 1.569 / 1.591 |
| duel-rdp | 30.569 / 29.914 | 16.536 / 17.367 | 6.523 / 6.519 | 1.690 / 1.802 | 0.017 / 0.019 | 1.826 / 1.869 |
| trio-rdp | 22.900 / 22.984 | 10.899 / 11.337 | 4.976 / 5.041 | 1.759 / 1.824 | 0.009 / 0.018 | 1.515 / 1.565 |

Each cell shows 0.10 / 0.10.1 in milliseconds per game frame, normalized across all cameras. The emulated Count register advances at 46,875 ticks per millisecond. Elapsed phases include preemption. Camera time already includes BSP, plane, mask and wall join work. The raw deltas and additional phases are in timing-comparison.csv.

## Wall submission and synchronization

| Scene | Uploads / view | Rects / view | Wall waits | Handoff waits | RDP wall share (%) |
| --- | ---: | ---: | ---: | ---: | ---: |
| solo-rdp | 33.40 / 32.18 | 240.72 / 129.15 | 0 / 0 | 0 / 0 | 95.62 / 94.98 |
| four-rdp | 7.91 / 14.47 | 80.63 / 55.48 | 0 / 0 | 0 / 0 | 84.42 / 84.27 |
| door | 38.78 / 48.54 | 295.32 / 166.24 | 0 / 0 | 0 / 0 | 95.56 / 90.36 |
| phase2 | 69.73 / 76.60 | 384.38 / 231.62 | 0 / 0 | 0 / 0 | 92.29 / 92.00 |
| duel | 18.19 / 44.83 | 284.29 / 182.95 | 0 / 0 | 0 / 0 | 81.37 / 81.38 |
| trio | 6.62 / 12.55 | 60.33 / 45.38 | 0 / 0 | 0 / 0 | 82.60 / 82.60 |
| quad | 7.99 / 15.08 | 81.75 / 57.96 | 0 / 0 | 0 / 0 | 84.45 / 85.03 |
| phase2-rdp | 44.47 / 48.86 | 249.26 / 157.36 | 0 / 0 | 0 / 0 | 93.54 / 93.62 |
| duel-rdp | 18.30 / 44.50 | 282.57 / 180.84 | 0 / 0 | 0 / 0 | 79.63 / 79.33 |
| trio-rdp | 6.51 / 12.49 | 73.18 / 53.58 | 0 / 0 | 0 / 0 | 86.56 / 86.49 |

Cells show 0.10 / 0.10. A pending join counts one request to wait. The elapsed times above show its cost with any interrupt time included. The wall share covers instrumented opaque wall pixels. See rdp-counters.csv for all counters, including effects and cache activity.

## Scene reuse in 0.10.1

| Scene and fields | Views | Hits | Stored | Rejected | Store failures | Reuse ms/frame | Store ms/frame |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| solo-rdp 150–360 | 123 | 104 | 18 | 19 | 0 | 2.153 | 0.738 |
| solo-rdp 605–815 | 123 | 105 | 18 | 18 | 0 | 2.183 | 0.741 |
| solo-rdp 846–1246 | 196 | 52 | 16 | 15 | 0 | 0.251 | 0.327 |
| four-rdp 380–570 | 442 | 426 | 16 | 16 | 0 | 4.682 | 0.315 |
| four-rdp 804–994 | 441 | 432 | 8 | 8 | 0 | 4.752 | 0.159 |
| four-rdp 1010–1410 | 571 | 236 | 25 | 19 | 0 | 1.484 | 0.222 |
| door 150–810 | 304 | 37 | 15 | 14 | 0 | 0.126 | 0.197 |
| phase2 168–314 | 82 | 0 | 14 | 13 | 0 | 0.024 | 0.797 |
| duel 295–565 | 240 | 76 | 3 | 1 | 0 | 0.719 | 0.067 |
| trio 390–590 | 303 | 155 | 8 | 6 | 0 | 1.653 | 0.153 |
| quad 410–810 | 626 | 246 | 30 | 23 | 0 | 1.423 | 0.254 |
| phase2-rdp 500–700 | 115 | 33 | 10 | 8 | 0 | 0.255 | 0.377 |
| duel-rdp 380–650 | 231 | 75 | 5 | 1 | 0 | 0.657 | 0.118 |
| trio-rdp 580–830 | 394 | 167 | 7 | 4 | 0 | 1.341 | 0.091 |

A hit restores prepared world data for one camera. The reuse timer includes eligibility checks, including those that miss. Stores include copying the world data after a redraw. Counts may differ by one near sample boundaries. A movement script can include stationary moments.

## Route differences

| Scene | Largest tick gap | Peak position gap | End position gap | End yaw gap (°) | P1 health | P1 bullets |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| solo-rdp | 3 | 853.29 | 12.59 | 0.0 | 89 / 103 | 46 / 41 |
| four-rdp | 4 | – | – | – | 100 / 100 | 49 / 49 |
| door | 3 | 1233.09 | 247.31 | 0.0 | 40 / 1 | 40 / 49 |
| phase2 | 2 | 34.64 | 16.75 | 0.0 | 100 / 100 | 46 / 46 |
| duel | 2 | – | – | – | 100 / 100 | 49 / 49 |
| trio | 2 | – | – | – | 100 / 100 | 49 / 49 |
| quad | 3 | – | – | – | 100 / 100 | 49 / 49 |
| phase2-rdp | 2 | 37.16 | 0.0 | 0.0 | 100 / 100 | 45 / 45 |
| duel-rdp | 2 | – | – | – | 100 / 100 | 49 / 49 |
| trio-rdp | 2 | – | – | – | 100 / 100 | 49 / 49 |

Distances use map units at the same video fields. A split-screen sample can point to any active camera, so those coordinates are omitted. Player-one inventory columns show 0.10 / 0.10.1 at the last field. All movement windows require a movement or turn command on each active port.

## Captured image differences

| View | Output | 0.10 tick | 0.10.1 tick | Pixels changed | World changed | World mean error | Max channel error | Shared CRCs |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| solo | 700 | 269 | 270 | 0 | 0 | 0.0 | 0 | 30 |
| four | 900 | 272 | 271 | 156768 | 104822 | 9.012 | 240 | 0 |

Native 640 × 480 captures have 307,200 RGB pixels. The world mask excludes margins, HUD, weapons and crosshairs. A nonzero channel error on the 0–255 scale can reflect lighting, animation or a different simulation tick. The error only measures image differences.

## Audio

| Build | Windows | Full scale samples | Exact silence ≥5 ms | Longest zero run (ms) | Total ≥5 ms (ms) |
| --- | ---: | ---: | ---: | ---: | ---: |
| 0.10 | 14 | 0 | 6 | 31.292 | 183.125 |
| 0.10.1 | 14 | 0 | 6 | 31.292 | 183.125 |

A silent sample requires exact zeros in both channels. Silence can be intentional. The data alone cannot diagnose a mixer underrun. The two audio.csv files retain every window separately.

## Gameplay, saves and compatibility

### 0.10

- PASS  Phase 1 • pickups, two kills and first doorway
- PASS  Phase 2 • automap on and off, pause and resume
- PASS  FreeDM • 2 players in motion
- PASS  FreeDM • 3 players in motion
- PASS  FreeDM • 4 players in motion
- PASS  FlashRAM • saved and verified first 128-byte page
- PASS  Cold restart • continued MAP01 with 46 rounds
- PASS  4 MiB • gameplay blocked, inspect warning screenshot
- PASS  Missing controller • two-player simulation paused
- NOTE  PAL first output at field 3, 389 outputs for 390 fields. Original startup check (at least 387 outputs) PASS.
- PASS  PAL • boot, move and fire
- PASS  solo-rdp • pause, hardware wall draws, simulation and firing by every player
- PASS  four-rdp • pause, hardware wall draws, simulation and firing by every player
- PASS  duel-rdp • pause, hardware wall draws, simulation and firing by every player
- PASS  trio-rdp • pause, hardware wall draws, simulation and firing by every player
- PASS  Phase 2 • hardware walls, zoom without weapon change, firing and resume

### 0.10.1

- PASS  Phase 1 • pickups, two kills and first doorway
- PASS  Phase 2 • automap on and off, pause and resume
- PASS  FreeDM • 2 players in motion
- PASS  FreeDM • 3 players in motion
- PASS  FreeDM • 4 players in motion
- PASS  FlashRAM • saved and verified first 128-byte page
- PASS  Cold restart • continued MAP01 with 46 rounds
- PASS  4 MiB • gameplay blocked, inspect warning screenshot
- PASS  Missing controller • two-player simulation paused
- NOTE  PAL first output at field 3, 389 outputs for 390 fields. Original startup check (at least 387 outputs) PASS.
- PASS  PAL • boot, move and fire
- PASS  solo-rdp • pause, hardware wall draws, simulation and firing by every player
- PASS  four-rdp • pause, hardware wall draws, simulation and firing by every player
- PASS  duel-rdp • pause, hardware wall draws, simulation and firing by every player
- PASS  trio-rdp • pause, hardware wall draws, simulation and firing by every player
- PASS  Phase 2 • hardware walls, zoom without weapon change, firing and resume

Both builds capture completed attack commands and all four ammunition pools per active player. A weapon change with attack commands and no observed ammunition decrease confirms the commands alone. Hardware performance and full campaign completion remain unverified.
