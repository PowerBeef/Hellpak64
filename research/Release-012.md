# 0.12 engineering record

0.12 carries out the first four steps of the rendering study that followed 0.11: motion between game steps, floors on the RDP, an earlier release of the canvas and a video filter. The walls follow in 0.13. As before, no console was available. The new [console costs](../tests/console-cost/README.md) make ares charge what memory and the RDP were measured to take on one.

## Results

Milliseconds per picture in the console test, with the game step, drawing and presentation added together. 0.11 was built again so that both versions count all sound.

| | 0.11 | 0.12 | |
| --- | ---: | ---: | ---: |
| Four players, console costs | 49.91 | 41.18 | -17.5% |
| One player, console costs | 29.01 | 22.09 | -23.9% |
| Four players, Gopher64 | 52.24 | 44.10 | -15.6% |
| One player, Gopher64 | 29.70 | 23.17 | -22.0% |
| Four players, ares | 51.64 | 44.40 | -14.0% |
| One player, ares | 23.70 | 20.47 | -13.6% |

Live play with inputs up to four fields early or late, five runs per scene. "Costs" is ares with console costs.

| Pictures per second | Costs 0.11 | Costs 0.12 | ares 0.11 | ares 0.12 | Gopher64 0.11 | Gopher64 0.12 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four players, main | 24.5–24.7 | 31.1–31.5 | 23.6–23.9 | 29.3–29.9 | 24.2–24.5 | 30.3–30.8 |
| Four players, second | 26.1–26.4 | 32.9 | 25.1–25.3 | 31.2–31.4 | 25.6–25.7 | 32.4–32.8 |
| One player, main | 31.7–33.4 | 46.7–48.3 | 31.0–32.9 | 47.4–51.1 | 31.3–31.9 | 48.3–51.2 |
| One player, door | 30.9–34.5 | 46.2–55.0 | 30.0–32.3 | 43.8–56.7 | 29.6–33.4 | 45.4–49.2 |

The study set three marks before the work began. All are met.

| Mark | Result |
| --- | --- |
| One player at 39 pictures per second or more in each bench | Main scene: 46.7–48.3 with console costs, 47.4–51.1 in ares, 48.3–51.2 in Gopher64. Door scene: 43.8 at the lowest |
| Drawing four views takes at least 4 ms less with console costs | 42.5 to 37.3 ms |
| Less than 0.1% of all pixels change visibly (by more than 24 of 255 levels) | 0.07% in 48 pictures, video filter and sky included |

## Motion

The game still advances 35 times per second and plays exactly as before. All 1,152 states of the console test and all 4,800 of the 100 maps equal 0.11.

- **Between two steps** (`fdmotion.c`). Things, moving floors and ceilings, the eye and the weapon are drawn on their way from the previous step to the current one. Only what moved in the last step carries an old position, so a map full of resting things costs nothing. Teleports and respawns are never blended.
- **Turning** (`fdinput.c`). The stick is read 60 times per second. The view shows what it has turned since the last step at once, and the next step then turns by exactly that amount. Aim and picture cannot disagree. Turning speed is unchanged.
- **The right moment** (`fdpace.c`). A picture appears at a refresh of the display, some time after its drawing began. The game predicts that refresh from the previous picture and draws the moment that belongs to it. Turning lags by a constant time for the same reason. With console costs, movement was off by more than a third in 51% of the pictures of 0.11 and is in 20% now. The rest are pictures that miss their refresh.

Menus, the automap and the console test show whole steps. `-DFD_BETWEEN` makes the console test draw three more moments ahead of each picture. All of its game states stay the same.

## Floors and ceilings

The CPU used to find the spans of every floor and to look up each pixel. Now it sends whole planes, 20 bytes each. A program for the RSP (`rsp_floors.S`) reads the outline of the plane, cuts it into rows, places the texture on eight rows at a time and writes one RDP triangle per row, one line high. The RDP draws them into the same 8-bit canvas as the walls. Colors stay entries of the game palette, so sprites, lights and the palette effects work as before.

- **Textures** (`tools/FDM3.md`). Texture memory holds a 64 x 64 texture only with 4 bits per texel, so each floor has 16 colors of its own. Half of the 238 textures stay within 0.11 of 255 levels per channel on average, 95% within 2.6. The distance levels were made from the original colors again.
- **Light.** 16 small palettes stay in texture memory. The same light table as before picks one for each row.
- **Liquids** ripple as before, now in packed form. While the camera stands still, whole planes are kept and sent again. The old cache of drawn rows is gone.
- **Sky.** It goes to the RDP like a wall. Each pixel has its own texture column, twice as many as before.

The formula for the texture position no longer goes through a table of 8,192 angles, so distant floors sit slightly more exactly.

`-DFD_CHECK_FLOORS` builds a version that draws every floor again in plain C and compares it with the canvas. In 9,408 views on all 100 maps that were 887,371 rows and 41.0 million pixels without a single difference. ares and Gopher64 agree on all 1,152 pictures of the console test.

With console costs, the CPU spends 1.2 ms on the floors and 1.4 ms on the sky of four views. The stage that drew both took 9.3 ms. The RDP is busy 13.8 instead of 11.6 ms per picture and the RSP does the rest.

## Waiting less

- The next view may start as soon as the RDP has read the canvas, not when light and overlays are finished.
- Sound is mixed while the CPU would wait for the RDP anyway. The queue always keeps one full block of 23 ms, or it is filled at once.
- `engine/layout` was chosen again for the new code. It was worth 0.4 ms with four players.

## Picture

The RDP stores light with 5 bits per channel and hides the steps with a dot pattern. The video output now averages that pattern away, which brings back most of the shades. It softens fine wall textures a little. The console costs do not include the additional memory reads of this filter.

## Memory

The smallest amount of free memory over all 100 maps is 224 KB (Phase 2 MAP30). It was 136 KB in 0.11.

## Tried and dropped

- **Finding the spans of floors on the CPU** and sending only their triangles. It gained 2.4 ms per four-player picture with console costs. With the RSP and the sky it became 5.4 ms.

## Still open

- No figure here comes from a console. `F64-test.z64` shows its timings and its picture checks on screen.
- The map walk with its walls takes 23.5 of the 41 ms with four players. Larger pieces of wall and sky per RDP command are the next step.
- About one picture in five misses the refresh that it was drawn for.
- The inherited 512-entry intersection array in `p_maputl.c` still has no bound.
