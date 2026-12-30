# Console test

`F64-test.z64` plays eight fixed scenes with one game step per picture and shows the timings on screen. It needs no input and takes about two minutes. It works on a console, in ares and in Gopher64. It never touches the two save sectors. Its save-chip timing uses a spare sector at 32 KiB.

```sh
source sdk/env.sh
make -C engine TEST=1
python3 tests/console/run.py engine/F64-test.z64 engine/build-test/F64-test.elf ares /tmp/console-ares
python3 tests/console/run.py engine/F64-test.z64 engine/build-test/F64-test.elf gopher64 /tmp/console-gopher64
python3 tests/console/check.py
```

## Reading the screen

| Column | Meaning |
| --- | --- |
| GAME | Milliseconds for one game step, with its sound |
| DRAW | Milliseconds until the CPU has described all views to the RDP |
| RDP | What the RDP still does after that, until the picture is complete |
| ALL | GAME and DRAW. In play, the RDP finishes a picture while the CPU works on the next |
| P95 | 95th percentile of ALL |
| PICTURE | Pictures that match the emulators, out of 144 |

SAVE WRITE is the time to erase and write one 16 KiB sector, five times. CLK, PIPE and TMEM are RDP counters for the first scene. PIPE and TMEM are only meaningful on a console.

PICTURE is the check to look at first. The RDP draws one view while the CPU works on another, the RSP writes the commands for walls and floors and makes the light from finished pixels, and spectres are made of pixels that have just been drawn. Emulators cannot prove that a real console tolerates this in every case. 144/144 in each row does.

## Results

| Files | Content |
| --- | --- |
| `0.20-ares.csv`, `0.20-gopher64.csv` | This version, one run each |
| `0.19-*.csv`, `0.18-*.csv`, `0.17-*.csv`, `0.16-*.csv`, `0.15-*.csv`, `0.14-*.csv`, `0.13-*.csv`, `0.12-*.csv` | Earlier versions, one run each |
| `maps-0.20.csv` | All 100 maps with 48 pictures each in ares, compared with 0.19. All 4,800 game states agree. [sweep/](../sweep/README.md) repeats this. |
| `0.11-all-sound-*.csv` | 0.11 with the timing of later tests, which count the sound that is mixed between two pictures |
| `0.11-*.csv`, `0.10.1-*.csv`, `0.10-*.csv`, `maps-0.19.csv`, `maps-0.18.csv`, `maps-0.17.csv`, `maps-0.16.csv`, `maps-0.15.csv`, `maps-0.14.csv`, `maps-0.13.csv`, `maps-0.12.csv`, `maps-0.11.csv`, `maps.csv` | Earlier versions. `0.11-plain-liquids-ares.csv` was built with `-DFD_NO_RIPPLE` and equals 0.10.1. |

The files list game step, drawing, waiting for the RDP within it, and the time that the RDP needs after it. Up to `maps-0.14.csv` the time of a picture is the sum of all. In `maps-0.15.csv` and `maps-0.16.csv` it is the drawing and the longer of game step and RDP, which overlapped in play. From 0.17 on it is game step and drawing, because the RDP can finish a picture while the CPU already works on the next.

The pictures of 0.20 are those of 0.19 with four players. With one, 450 of 576 differ slightly, because muzzle flashes and the haze of a room depend on the distance of the walls, and 0.19 mixed up the columns there. In 24 pictures that were compared pixel by pixel, the mean difference is 0.5 of 255.

The pictures of 0.19 differ from 0.18 with one player, whose columns are one pixel wide now instead of two, and wherever a fire, a shot, a puff of smoke, a shadow or a lamp is in view. The slow versions below agree with plain C again, for both widths of a column, and `checksprite.py` knows see-through sprites and the discs on the floor.

The pictures of 0.18 differ from 0.17 because every brightness is new: it changes from pixel to pixel instead of in 32 steps, with an ordered pattern. `-DFD_CHECK_WALLS` builds a slow version that works out every wall command of the RSP again in plain C. In 18 million words on all 100 maps there was no difference. The software RDPs know the new brightness too.

The pictures of 0.17 differ from all before. They have 240 lines instead of 200 that were stretched, and 16 bits per pixel from the start. The check reads the views as they are on the screen since then, with their light. The software RDPs of `engine/tools/checkwall.py` and `checksprite.py` draw 240 lines too, and `checksprite.py` also checks spectres. In the slow versions below, every pixel of every floor and every cell of the light agreed with plain C on all 100 maps.

All pictures of 0.16 are the same as in 0.15.

The pictures of 0.15 differ from 0.14 wherever a monster, an item, an effect, a weapon or a grate is in view, because those have twice as many columns now. `engine/tools/checksprite.py` checks their pixels with a software RDP. `N64_EXTRA_CFLAGS=-DFD_CHECK_LIGHT` builds a slow version that works out the light over each picture again in plain C and reports every cell that differs from what the RSP made. There were none in 2.2 million cells on all 100 maps.

All 1,152 pictures of 0.14 are the same as in 0.13. Those of 0.13 differ from 0.12 at single columns and rows of walls, because their geometry is exact now, and where walls are far away, because those show an average of their texture. The picture check leaves out the twelve rows that the status strips of split views cover.

`N64_EXTRA_CFLAGS=-DFD_CHECK_GAPS` builds a slow version that draws every view over different backgrounds and reports pixels that nothing covers in the debug log.

The pictures of 0.12 differ from 0.11 wherever a floor, a ceiling or the sky is in view, because floors now have 16 colors each and the sky more columns. `N64_EXTRA_CFLAGS=-DFD_CHECK_FLOORS` builds a slow version that draws every floor again in plain C and reports each pixel that differs in the debug log. There were none in 41 million pixels on all 100 maps in 0.12. `check_floors.sh` repeats this for the console test.

In play, pictures also show moments between two game steps. `N64_EXTRA_CFLAGS=-DFD_BETWEEN` draws three such moments ahead of every tested picture. All 1,152 game states stay the same, and so do 1,130 pictures. In the others a few pixels differ, typically one or two at the edge of a wall in front of the sky, because the sky begins where it ended in the picture before.

Two intended changes made 0.10.1 differ from 0.10:

- Floors and ceilings are drawn after walls, as in the original game. 0.10 drew them first, and on some maps walls then covered a part of the floor. Phase 2 MAP15 and MAP22 show it clearly.
- `R_ScaleFromGlobalAngle` no longer reads in front of the sine table when the eye is exactly on a wall's line. The result used to depend on the memory layout. Phase 2 MAP27 shows a stray red line.

## Comparing two versions

Busy functions and variables have fixed positions in the CPU's caches since 0.11 (`engine/layout`), so an unrelated edit no longer moves them. `make TEST=1 SHIFT_TEXT=4096` or `SHIFT_DATA=512` still moves everything else. Compare several placements before crediting a change of 1% or less.
