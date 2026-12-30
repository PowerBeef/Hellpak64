# How fast it runs

All figures here come from accurate emulators, not from a real console. They were measured with 0.19. Later versions draw the same pictures in the same time.

## Measured

Eight fixed scenes, one game step per picture, mean milliseconds. Lower is better. Both versions play the same 1,152 steps. This is the time from one picture to the next in play. It is drawing and the game step, because the graphics chip works ahead.

| | Console costs 0.18 → 0.19 | ares 0.18 → 0.19 | Gopher64 0.18 → 0.19 |
| --- | ---: | ---: | ---: |
| Four players (FreeDM MAP01, 08, 11, 18) | 21.30 → 21.68 | 23.72 → 24.01 | 22.23 → 22.58 |
| One player (E1M1, E3M9, Phase 2 MAP11, 26) | 9.17 → 9.07 | 10.62 → 10.58 | 9.72 → 9.73 |

"Console costs" is ares with the [memory and graphics timing](../tests/console-cost/README.md) that others measured on a console. All three are models. Nothing here was measured on a console. The console test image (built as `F64-test.z64`) shows its timings on screen, on a console too. See the [console test](../tests/console/README.md).

Live play with inputs up to four fields early or late. "Costs" means console costs.

| Pictures per second | Costs 0.18 | Costs 0.19 | ares 0.18 | ares 0.19 | Gopher64 0.18 | Gopher64 0.19 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four players, main | 51.1–51.3 | 51.0–51.2 | 49.2–49.5 | 49.1–49.8 | 50.9–51.2 | 50.9–51.3 |
| Four players, second | 51.3–51.5 | 51.1–51.4 | 49.5–49.7 | 49.7–50.0 | 51.2–51.3 | 51.3–51.5 |
| One player, main | 59.4–59.5 | 59.4–59.7 | 59.5–59.7 | 59.5–59.7 | 59.5–59.7 | 59.5–59.5 |
| One player, door | 59.3–59.7 | 57.6–59.6 | 57.9–59.7 | 54.9–59.6 | 57.4–59.6 | 57.3–59.7 |
