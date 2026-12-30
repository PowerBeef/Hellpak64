# 0.17 engineering record

Up to 0.16 the RDP drew the world into an indexed picture of 320 x 200, and a second pass looked up the colors and stretched it to 240 lines. 0.17 has no second pass. The RDP draws the world straight into the output, with 16 bits per pixel and in all 240 lines. That is step 2 of the plan that followed the [audit of 0.15](Release-016.md#the-audit). No console was available. The [console costs](../tests/console-cost/README.md) make ares charge what memory and the RDP were measured to take on one.

## Results

Milliseconds per picture in the console test, as they follow each other in play. In 0.16 a picture counts its drawing and then the longer of the next game step and what the RDP still has to do. In 0.17 the RDP works ahead, so it is drawing and game step.

| | 0.16 | 0.17 | |
| --- | ---: | ---: | ---: |
| Four players, console costs | 24.99 | 23.86 | -4.5% |
| One player, console costs | 10.28 | 9.62 | -6.4% |
| Four players, Gopher64 | 25.72 | 25.15 | -2.2% |
| One player, Gopher64 | 10.40 | 10.29 | -1.0% |
| Four players, ares | 27.45 | 27.04 | -1.5% |
| One player, ares | 12.07 | 11.21 | -7.1% |

With console costs the RDP is busy for 9.34 instead of 10.93 ms per picture with four players, and 6.00 instead of 7.49 with one, although it draws a fifth more lines.

Live play with inputs up to four fields early or late, five runs per scene. "Costs" is ares with console costs. The display shows 60 pictures per second at most.

| Pictures per second | Costs 0.16 | Costs 0.17 | ares 0.16 | ares 0.17 | Gopher64 0.16 | Gopher64 0.17 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four players, main | 45.4–45.9 | 48.5–48.6 | 44.8–45.2 | 45.8–46.1 | 46.4–46.5 | 47.7–48.0 |
| Four players, second | 46.1–46.7 | 48.8–49.2 | 45.5–45.8 | 46.1–46.5 | 47.0–47.1 | 48.0–48.3 |
| One player, main | 59.8–59.8 | 59.5–59.7 | 59.7–59.8 | 59.4–59.7 | 59.8–59.8 | 59.5–59.7 |
| One player, door | 57.0–59.7 | 59.4–59.7 | 56.6–59.6 | 55.8–59.4 | 58.8–59.8 | 56.9–59.6 |

The slowest two seconds of the main scene with four players, when all of them move, reach 33.4 pictures per second with console costs, 31.5 in 0.16.

In some runs of the door route, the player dies in the large yard of E1M1 and looks at it from the floor. That is the slowest place with one player.

On the 100 maps in ares, the time changes by -32.6% (E3M7) to +1.3% (MAP04), and by -13.5% in the middle.

## One picture instead of two

- **Three output buffers.** One is on the screen, one can wait for its refresh, and the third is being drawn. The CPU begins the next picture while the RDP still finishes the last one, light and scores included. Before, it had to wait until the second pass had read the indexed picture. The old canvas of 320 x 200 stays for the menus, the map, the end screens, the status bar and the three-player board (`i_video.c`).
- **Everything counts in lines.** The views are 202 lines high with one player and 106 in split screens. Walls, floors, sprites and their clipping work with whole lines of the output, and a row of the original art is 1.2 lines high. An edge that used to be blended over two lines is sharp now, and a step in the distance is seen at its real height.
- **Precision of walls.** The RDP drops the lowest bits of the step that goes one line down a texture. The scale of each piece is a power of two times 0.6, so that this step stays an exact power of two. The wider scale costs a bit of depth in some pieces, which the check with a software RDP found and the final version takes back.
- **Palettes.** Each of the 33 light levels has a palette with the colors of the output, brightness included. Another brightness in the options makes them again.
- **Coordinates over the edge.** Rectangles are cut at the first line. A negative line would turn into another command for the RDP.

## What used the indexed picture

- **Glow.** The RSP looks at four pixels of each cell to find colors that glow. It used to see palette numbers. Now it recognizes the 51 colors themselves: each is multiplied with a number that sends no two of them to the same place in a table of 128. The numbers for the five brightness steps are known beforehand. `tools/checkglow.py` looks up all 256 colors.
- **Hits, pickups and the radiation suit** tinted the palette with one player. The tint lies in the light over the view now and costs nothing extra. Its color agrees with 0.16 within 6 of 255.
- **Spectres.** The CPU used to draw them from the indexed picture and had to wait for the RDP before and after. Now the RDP does it alone: it draws the shape into a small mask, reads what is behind it, and draws that again a line higher or lower and darker. The pattern changes with every game step. The picture behind a spectre shows through more clearly than before.
- **Cameras that stand still** keep their view in 16 bits as well. It shares its memory with the background of the end screens.

## Begin as late as possible

A third buffer can make a game answer later: pictures queue up. So each picture is planned. Pictures with a game step take longer than those between two steps, so there is an estimate for each kind. If the CPU has time to spare in every refresh, a picture begins only when it has to, and looks at the pads then (`fdpace.c`).

`tests/ranges/lag.py` measures from the look at the pads to the refresh that shows the picture, in live play with console costs:

| | 0.16 | 0.17 |
| --- | ---: | ---: |
| One player | 32.4 ms | 24.2 ms |
| Four players | 35.9 ms | 34.1 ms |

- **When a picture is done** follows from the newest times: the CPU part of the picture just before, and what the RDP needed after the last one of its kind. Of 1,620 pictures with four players, 104 appear at another refresh than the one they were drawn for. It was 255 with the first version of the plan, which used only finished pictures.
- **How late it may begin** follows from the longest of the last 32 pictures and 2 ms to spare.
- **One slow picture is an exception** with one player. The plan ignores it, instead of skipping a refresh for the next picture too.

The price is a refresh without a new picture now and then: five in the 33 seconds of the main scene with one player, where 0.16 had none. That happens when a new place takes more than 20 ms once. A version with 1 ms to spare answers after 17 ms, but skips two refreshes every second.

## Memory

Over all 100 maps with their songs, 560 KB stay free outside the memory of the game on average, 731 KB in 0.16. The smallest amount is 442 KB (Phase 2 MAP30), 612 KB in 0.16. The third output buffer takes 150 KB.

## Tests

- All 1,152 game states of the console test agree with 0.16, and so do the 4,800 on all 100 maps. All pictures are new. ares and Gopher64 agree in every one of them.
- **Pixels.** `engine/tools/checkwall.py` and `checksprite.py` draw the commands for the RDP with a software RDP on a PC, in lines and 16-bit colors now: 38 million wall pixels, 219 million sprite pixels and 1,471 spectres match what they should be.
- **Self checks.** `-DFD_CHECK_LIGHT` and `-DFD_CHECK_FLOORS` compare the RSP with plain C while the game runs. On all 100 maps, 2.2 million light cells and 49 million floor pixels agree.
- **Gaps.** A version that fills the picture with a marker color before drawing finds one opening on all 100 maps, in E2M2, as in earlier versions. A see-through wall covers it before the picture is shown.
- **Standing cameras.** All 1,152 pictures are the same without the kept views.
- The [view sweep](../tests/sweep/README.md) of 5,956 pictures on all maps takes 9 to 10% less time to draw than in 0.16: 5.6 ms on average with one player and 16.2 with four. No pool of the renderer gets full. The list of commands for the RDP does in 29 pictures, which then wait a moment.
- The [game on a PC](../tests/host/README.md) plays 636 random games on all 100 maps under two sanitizers without a report.
- Sound has no gap in live play, and none while the game saves on a slow chip.

## Still open

- No figure here comes from a console. `F64-test.z64` shows its timings and its picture checks on screen.
- 0.18 lets the RSP build the triangles of walls, which the CPU does now, and makes the light smoother.
- With four players, walking the map still takes most of the time.
