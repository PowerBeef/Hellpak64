# 0.13 engineering record

0.13 carries out the next step of the rendering study that followed 0.11: walls and sky in pieces as large as texture memory allows. The game plays exactly as before. No console was available. The [console costs](../tests/console-cost/README.md) make ares charge what memory and the RDP were measured to take on one.

## Results

Milliseconds per picture in the console test, with the game step, drawing and presentation added together.

| | 0.12 | 0.13 | |
| --- | ---: | ---: | ---: |
| Four players, console costs | 41.18 | 31.87 | -22.6% |
| One player, console costs | 22.09 | 18.68 | -15.4% |
| Four players, Gopher64 | 44.10 | 33.59 | -23.8% |
| One player, Gopher64 | 23.17 | 19.54 | -15.6% |
| Four players, ares | 44.40 | 34.41 | -22.5% |
| One player, ares | 20.47 | 18.83 | -8.0% |

Live play with inputs up to four fields early or late, five runs per scene. "Costs" is ares with console costs.

| Pictures per second | Costs 0.12 | Costs 0.13 | ares 0.12 | ares 0.13 | Gopher64 0.12 | Gopher64 0.13 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four players, main | 31.1–31.5 | 36.3–37.1 | 29.3–29.9 | 34.2–34.7 | 30.3–30.8 | 35.8–36.3 |
| Four players, second | 32.9 | 38.8–39.3 | 31.2–31.4 | 36.5–36.6 | 32.4–32.8 | 38.0–38.4 |
| One player, main | 46.7–48.3 | 51.9–52.9 | 47.4–51.1 | 51.2–54.4 | 48.3–51.2 | 52.4–55.6 |
| One player, door | 46.2–55.0 | 52.5–56.2 | 43.8–56.7 | 49.2–57.9 | 45.4–49.2 | 49.8–58.5 |

The study set two marks for this step. Both are met.

| Mark | Result |
| --- | --- |
| Drawing one view takes 3 ms less with console costs | 14.77 to 11.57 ms |
| No gaps on all 100 maps | None in 4,800 steps on 100 maps that 0.12 does not have too |

On the 100 maps in ares, four-player pictures take 16 to 29% less time. One-player maps range from 21% less to 2% more. Seven of them take slightly longer, by 0.3 ms at most.

## Walls

0.12 drew a wall as many narrow rectangles, and the CPU drew the shortest ones itself. Now one piece covers everything with the same light and the same texture page, in perspective. With four players the RDP receives 724 instead of 986 primitives per picture, floors included, and is busy 10.4 instead of 13.8 ms. With one player it is 7.1 instead of 11.4 ms. The CPU no longer draws into the canvas while the RDP does.

- **Exact lines** (`r_segs.c`, `r_bsp.c`, `fdview.h`). The map walk and the walls share one view space in floating point. Scale and texture column follow from the line of a wall and no longer from tables of 8,192 angles. Walls next to each other meet in the same column because they share the numbers of their corner.
- **Edges.** Doom's clipping stays exact and still works per column pair. Where a wall borders on open space, whatever fills that space is drawn later and is exact again, so most pieces can be plain upright shapes that reach over their edge. That needs one triangle instead of two. Edges in front of the sky are the exception, because the sky is there first. They follow the wall for every pixel or are at most one row off.
- **Distance levels** (`tools/FDW1.md`). `walls.fdw` holds every wall texture at half and at quarter size, 5 MB in the cartridge. One page then covers 64 or 256 columns instead of 16, and a distant wall shows an average instead of whichever texel a pixel hits. That ends most of the sparkle. It also takes some grain out of walls in the middle distance.
- **Pages.** 128 pages stay in memory instead of 64. The larger ones come straight from the cartridge without help from the CPU.

## Sky

The sky is drawn before the walls, down to where it ended in the previous picture and a little further. That takes 8 or 9 pieces for a view of four players and 16 or 17 for a full screen. Whatever it does not reach is added at the end from the same pieces, so a seam cannot appear.

## Two views at a time

With several players, the CPU walks the map for the next view while the RSP and the RDP finish the previous one. Sprites of a view follow once its walls and floors are done. Walls, clip rows, sprites, floors and commands of the two views have separate halves of each pool. The largest use on all 100 maps is 210 of 320 walls, 1,435 of 20,480 clip rows, 67 of 144 sprites and 104 of 160 floors. Waiting for the RDP falls from 5.1 to 0.1 ms per four-player picture.

## Picture

In 72 pictures of the console test, 0.18% of all pixels differ from 0.12 by more than 24 of 255 levels. Nearly all are single columns or rows at the border of two texels, and distant walls. Built with `-DFD_WALLS_SHARP`, which leaves the distance levels out, it is 0.16%.

## Tests

- `tools/checkwall.py` is new. Random walls go through the map walk, the clipping and the command builder. A small RDP in software draws the commands, as late as the hardware could, with two views at a time. All 32.5 million wall pixels show the right texel. It found two faults before release: a steep edge that began above the screen spoiled a neighboring field of its command, and walls cut blocks out of the sky behind an opening.
- `tools/checkbsp.py` now puts 272,878 closed rings of walls around the eye. Every column is covered exactly once.
- `tools/checkwallbank.py` rebuilds `walls.fdw` and compares 160,828 page requests with the original textures.
- `-DFD_CHECK_GAPS` draws every view over different backgrounds and reports pixels that nothing covers. It reports a large opening on E2M2 in 0.12 and 0.13 alike. A see-through wall covers that before the picture is shown.
- `-DFD_CHECK_FLOORS` found no difference in 14.7 million pixels.
- All 1,152 pictures of the console test agree between ares and Gopher64, and all 1,152 game states and the 4,800 of the 100 maps agree with 0.12.
- The model behind the console costs was compared with the console measurements of upright triangles, which walls now use. The median error is 4.4%, the largest 7.8%.

## Memory

The smallest amount of free memory over all 100 maps is 211 KB (Phase 2 MAP30). It was 224 KB in 0.12. The larger page memory is paid for by smaller floor records.

## Still open

- No figure here comes from a console. `F64-test.z64` shows its timings and its picture checks on screen.
- About one picture in five still misses the refresh that it was drawn for. With four players it is slightly more than in 0.12, because more pictures now stay for a single refresh.
- With console costs, mixing sound takes about 2.7 ms per picture. That and drawing sprites on the RDP are the next candidates.
- The inherited 512-entry intersection array in `p_maputl.c` still has no bound.
