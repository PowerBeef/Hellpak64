# How fast it runs

All figures here come from accurate emulators, not from a real console. "Console costs" is ares with the [memory and graphics timing](../tests/console-cost/README.md) that others measured on one.

## In a fight

A [bot](../tests/fights/README.md) plays the real game: four of them in 16 of the 32 arenas, and one on 17 of the 68 campaign maps. It hunts the nearest foe and never stops shooting. These are means over all maps, with console costs.

| | Four players 0.19 | Four players 0.20 | One player 0.19 | One player 0.20 |
| --- | ---: | ---: | ---: | ---: |
| Pictures per second | 47.4 | 51.5 | 58.4 | 58.8 |
| Each view new, times per second | 47.4 | 48.7 | 58.4 | 58.8 |
| From the look at the pads to the screen, ms | 34.1 | 28.2 | 24.5 | 18.5 |
| The same, 95% of the pictures within, ms | 44.9 | 40.9 | 36.5 | 29.6 |

A television shows 60 pictures per second at most. When a fight gets too much for one picture, the upper and the lower views take turns. Then the picture changes more often than each view.

The three heaviest arenas, one in the middle and the lightest, 0.19 → 0.20:

| Arena | Pictures per second | Each view | Delay, ms | Half pictures |
| --- | ---: | ---: | ---: | ---: |
| MAP17 | 33.2 → 51.6 | 33.2 → 34.2 | 42.1 → 30.0 | 67% |
| MAP07 | 37.9 → 44.9 | 37.9 → 38.7 | 38.1 → 33.6 | 28% |
| MAP23 | 40.0 → 44.9 | 40.0 → 42.1 | 37.8 → 34.1 | 12% |
| MAP21 | 47.5 → 49.5 | 47.5 → 49.5 | 34.0 → 29.7 | 0% |
| MAP29 | 59.6 → 59.6 | 59.6 → 59.6 | 26.1 → 18.0 | 0% |

Up to 0.19, this page had results from a recorded route instead, which is kinder than a real match. They are [below](#on-the-recorded-route).

## The same pictures in both versions

Eight fixed scenes, one game step per picture. Both versions play the same 1,152 steps. This is drawing and the game step, because the graphics chip works ahead. Lower is better.

| Milliseconds per picture | 0.19 | 0.20 | |
| --- | ---: | ---: | ---: |
| Four players, console costs | 21.68 | 20.54 | -5.3% |
| One player, console costs | 9.07 | 8.67 | -4.4% |
| Four players, Gopher64 | 22.58 | 21.31 | -5.6% |
| One player, Gopher64 | 9.73 | 9.27 | -4.7% |
| Four players, ares | 24.01 | 22.44 | -6.5% |
| One player, ares | 10.58 | 10.10 | -4.6% |

Twelve fixed fights, console costs: drawing a picture takes 20.4 ms on average, 22.0 in 0.19.

The console test image (built as `F64-test.z64`) shows its timings on screen, on a console too. See the [console test](../tests/console/README.md).

## On the recorded route

Live play with recorded input, up to four fields early or late. "Costs" means console costs.

| Pictures per second | Costs 0.19 | Costs 0.20 | ares 0.19 | ares 0.20 | Gopher64 0.19 | Gopher64 0.20 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four players, main | 51.0–51.2 | 51.0–51.3 | 49.1–49.8 | 48.9–49.8 | 50.9–51.3 | 50.9–51.0 |
| Four players, second | 51.1–51.4 | 51.2–51.3 | 49.7–50.0 | 49.1–50.0 | 51.3–51.5 | 51.0–51.2 |
| One player, main | 59.4–59.7 | 59.1–59.5 | 59.5–59.7 | 59.2–59.5 | 59.5–59.5 | 59.2–59.7 |
| One player, door | 57.6–59.6 | 57.1–59.6 | 54.9–59.6 | 58.4–59.8 | 57.3–59.7 | 58.8–59.6 |
