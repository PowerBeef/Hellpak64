# 0.18 engineering record

Walls are the largest part of a picture. Up to 0.17 the CPU worked out every triangle of them, while the RSP, the second processor of the console, had little to do. In 0.18 the CPU only says which part of which wall shows, and the RSP makes the triangles. They now carry a brightness at each corner, so the light changes from pixel to pixel instead of in 32 steps. That is step 3 of the plan that followed the [audit of 0.15](Release-016.md#the-audit). No console was available. The [console costs](../tests/console-cost/README.md) make ares charge what memory and the RDP were measured to take on one.

## Results

Milliseconds per picture in the console test, as they follow each other in play: drawing and the next game step. The RDP works ahead.

| | 0.17 | 0.18 | |
| --- | ---: | ---: | ---: |
| Four players, console costs | 23.86 | 21.30 | -10.8% |
| One player, console costs | 9.62 | 9.17 | -4.7% |
| Four players, Gopher64 | 25.15 | 22.23 | -11.6% |
| One player, Gopher64 | 10.29 | 9.72 | -5.5% |
| Four players, ares | 27.04 | 23.72 | -12.3% |
| One player, ares | 11.21 | 10.62 | -5.3% |

With console costs the CPU draws a four-player picture in 20.15 instead of 22.71 ms, and one for a single player in 5.58 instead of 6.03. The plan asked for 2.5 ms with four players, and for pictures of about 22 and 9.4 ms. The RDP is busy for 8.54 instead of 9.34 ms, and for 5.75 instead of 6.00 with one player. One reason is that it no longer loads a palette of 256 colors for every step of light.

Live play with inputs up to four fields early or late, five runs per scene. "Costs" is ares with console costs. The display shows 60 pictures per second at most.

| Pictures per second | Costs 0.17 | Costs 0.18 | ares 0.17 | ares 0.18 | Gopher64 0.17 | Gopher64 0.18 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four players, main | 48.5–48.6 | 51.1–51.3 | 45.8–46.1 | 49.2–49.5 | 47.7–48.0 | 50.9–51.2 |
| Four players, second | 48.8–49.2 | 51.3–51.5 | 46.1–46.5 | 49.5–49.7 | 48.0–48.3 | 51.2–51.3 |
| One player, main | 59.5–59.7 | 59.4–59.5 | 59.4–59.7 | 59.5–59.7 | 59.5–59.7 | 59.5–59.7 |
| One player, door | 59.4–59.7 | 59.3–59.7 | 55.8–59.4 | 57.9–59.7 | 56.9–59.6 | 57.4–59.6 |

The slowest two seconds of the main scene with four players, when all of them move, reach 38.6 pictures per second with console costs, 33.4 in 0.17. From the pads to the screen it takes 18.8 ms with one player and 33.4 with four, 24.2 and 34.1 in 0.17.

The [view sweep](../tests/sweep/README.md) draws 5,956 pictures from many places on all 100 maps. With console costs they take 11% less time to draw: 5.0 instead of 5.6 ms on average with one player and 14.5 instead of 16.2 with four. The slowest one takes 42 instead of 51 ms.

**How sure is the time of the RDP?** Since 0.17, walls are triangles in a 16-bit image. For those, the published console measurements disagree: whole games gave shorter times for narrow triangles than a test with upright ones, which look more like walls. The figures above use the first, as in 0.17. With the second, the RDP takes 8.76 and 5.89 ms, and a picture 21.32 and 9.17 ms. So it hardly matters, because the CPU is the slower of the two.

## Walls on the RSP

- **A sheet and its ranges.** The CPU writes one sheet of 80 bytes for a wall: where it lies in the view, how its texture runs along it, and how bright it is. After it comes a range of 16 bytes for each stretch of columns that shows, with the pages of texture it needs. A range takes 32 bytes if it needs more than four pages (`fdwall_layout.h`).
- **Two parts of one line,** above and below an opening, share a sheet. So does everything that lies on the same wall behind a pillar or a grate. The first version had a record of its own for each stretch and saved 1.5 ms with four players. Sheets and the changes below brought it to 2.6 ms.
- **The program** (`rsp_walls.S`) loads the pages, finds the edges and writes at most two triangles for each page. It keeps the exact edges of 0.13: an edge follows its wall line for every pixel, or the line of the view where something nearer cuts it off.
- **Grates and the sky** go through the same program. The CPU has no triangle code left.
- **Order.** Walls, floors, sprites and light share one list for the RSP now, so nothing waits for the walls in the middle of a view.

## Less to do for the CPU

- **Corners.** The ends of a wall are projected once, when the BSP walk tests whether it is in view, and used again to draw it. `R_CheckBBox` works without a division.
- **Map data.** A wall piece holds its two ends and its length itself. The fields of a sector that drawing reads lie in one cache line. All blocks of Doom's memory manager begin with a cache line.
- **Steps only.** Lines without a texture in view, such as steps in a floor, have a short loop of their own for the clipping.
- **No light tables.** Doom's tables for the light of walls and floors are gone. They were read once for each stretch or line.
- **Placement.** The functions and variables have new positions in the CPU's caches.

## Light from pixel to pixel

- **Brightness.** The curve of Doom's light levels by distance is two straight lines in the scale of the wall (`fdtone.c`). A wall range is split where it bends. The RDP multiplies the full color of each texture pixel with the brightness between the corners. Floors get one brightness for each line, sprites one for each monster or item, as before.
- **Ordered pattern.** The output has 32 steps for red, green and blue. A fixed pattern of 4 x 4 pixels turns the bits below them into a mixture of two neighboring steps. In dark areas it can be seen from close up in an emulator. The video chip of the console smooths it.
- **Colors stay.** Doom picks a dark color from the 256 of its palette. There are few dark ones, so pink turned brown and dark green turned blue. Now a color keeps its hue. This is the one thing that looks different on purpose: some dark places in 0.17 were more yellow or blue.
- **Options.** The five brightness steps in the options follow the same curves as before, on average.
- **Invulnerability** uses inverted palettes, and the light goggles use full brightness.
- **Glow.** The RSP used to recognize 51 bright palette colors in the picture. Mixed colors cannot be recognized, so the lowest bit of a pixel now says that it shines. It comes with the texture, for the bright ends of nine ramps in the palette. How much it shines follows from its own brightness. On average this differs from the old table by less than 1 of 7 steps.

## Tried and left out

- **Edges that follow the nearer wall.** Where a nearer wall cuts off a farther one at a slant, the farther one is split into short stretches. The plan was to remember the line that cuts and to follow it. A count over all 1,152 steps shows that this would merge 11% of the stretches with four players. That would save about 0.17 ms, and keeping track of the line for every column costs the CPU about 0.1 ms. The gain is too small for the extra code. Smoothing of edges by the video chip would need the same information, so the idea may come back with it.
- **One record for each stretch** instead of sheets, see above.
- **A color table for the glow** with entries for mixed colors would be too large for the memory of the RSP.

## Memory

Over all 100 maps with their songs, 593 KB stay free outside the memory of the game on average, 560 KB in 0.17. The smallest amount is 475 KB (Phase 2 MAP30), 442 KB in 0.17.

## Tests

- All 1,152 game states of the console test agree with 0.17, and so do the 4,800 on all 100 maps. All pictures are new. ares and Gopher64 agree in every one of them.
- **Triangles.** `fdwall_model.inc` does in C what the program on the RSP does. `-DFD_CHECK_WALLS` compares every word that the RSP writes while the game runs. On all 100 maps, 18 million words from 499,000 records agree. So do 50 million words in the places of the view sweep, on 99 maps. The version that checks has too little memory for the sweep on Phase 2 MAP30.
- **Pixels.** `engine/tools/checkwall.py` draws those triangles with a software RDP on a PC and compares each pixel with the exact picture: 39 million wall pixels match, and their brightness differs by 0.00 of 255 on average. `checksprite.py` does it for 231 million pixels of sprites and grates and for 1,426 spectres.
- **Floors and light.** On all 100 maps, 49 million floor pixels and 2.2 million light cells from the RSP agree with plain C, and 171 and 5.5 million in the places of the view sweep.
- **Gaps.** A version that fills the picture with a marker color before drawing finds the same single opening as in 0.17, in E2M2. A see-through wall covers it before the picture is shown.
- **Standing cameras.** All 1,152 pictures are the same without the kept views.
- **Views.** The view sweep shows the same picture in ares and in Gopher64 in all 5,956 views. No pool of the renderer gets full, and the list of commands for the RDP no longer does either.
- **A fault that the sweep found.** The first complete version divided by zero when a player looked exactly at right angles at a very wide wall, and the game stopped. The console test, the 4,800 steps on all maps and the random games had not come across it. Such a wall needs a second sheet, and working out where that one begins no longer divides. 0.17 does not have the fault.
- **Views on a PC.** The [game on a PC](../tests/host/README.md) can now look around from every place where something stands, and it stops at a division by zero like the console does. 1.8 million views on all 100 maps run without a report. The version with the fault fails on eight maps.
- **Random play** of 636 games on all 100 maps and 100 checks of start places run without a report under two sanitizers.
- Sound has no gap in live play, and none while the game saves on a slow chip.

## Still open

- No figure here comes from a console. `F64-test.z64` shows its timings and its picture checks on screen.
- The RSP does more than before. Its speed is the one that ares gives it, and no console measurement checks that part of the model.
- 0.19 spends some of the time that was saved: translucent projectiles and explosions, soft shadows under monsters and items, and light from projectiles on walls.
