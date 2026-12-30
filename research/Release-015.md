# 0.15 engineering record

0.15 draws monsters, items, effects, weapons and grates with the RDP, at twice the horizontal resolution. The light over the picture moves from the CPU to the RSP. The CPU no longer touches a pixel in normal play and never waits for one. The game plays exactly as before. No console was available. The [console costs](../tests/console-cost/README.md) make ares charge what memory and the RDP were measured to take on one.

## Results

Milliseconds per picture in the console test. In play the RDP finishes a picture while the game takes its next step. So this counts drawing and the longer of the two, for both versions. The tables of earlier releases added everything up.

| | 0.14 | 0.15 | |
| --- | ---: | ---: | ---: |
| Four players, console costs | 29.15 | 26.28 | -9.8% |
| One player, console costs | 14.54 | 11.24 | -22.7% |
| Four players, Gopher64 | 30.61 | 27.41 | -10.4% |
| One player, Gopher64 | 15.29 | 11.82 | -22.7% |
| Four players, ares | 32.35 | 29.29 | -9.5% |
| One player, ares | 16.60 | 13.43 | -19.1% |

Live play with inputs up to four fields early or late, five runs per scene. "Costs" is ares with console costs.

| Pictures per second | Costs 0.14 | Costs 0.15 | ares 0.14 | ares 0.15 | Gopher64 0.14 | Gopher64 0.15 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four players, main | 40.3–40.9 | 44.7–45.3 | 39.0–39.3 | 43.0–43.5 | 40.2–40.5 | 45.0–45.5 |
| Four players, second | 40.8–41.1 | 45.6–45.8 | 39.2–39.3 | 43.5–44.1 | 40.3–40.8 | 45.7–45.8 |
| One player, main | 54.9–56.2 | 58.8–59.2 | 54.0–57.0 | 58.6–59.1 | 55.5–57.6 | 58.9–59.5 |
| One player, door | 54.8–58.7 | 58.9–59.5 | 53.7–58.3 | 57.2–59.1 | 54.7–58.6 | 56.0–59.1 |

On the 100 maps in ares, every map is faster, by 3% to 44% and 13% in the middle. Maps with many grates in view gain most (Phase 1 E2M5: 19.8 to 11.0 ms).

## Where the time went

With console costs, milliseconds per picture:

| | Four players | One player |
| --- | ---: | ---: |
| Drawing by the CPU in 0.14, without waiting | 26.2 | 8.2 |
| Waiting for walls and floors, to draw sprites on top | 0.1 | 1.6 |
| Drawing by the CPU in 0.15 | 23.3 | 6.2 |
| Waiting in 0.15 | 0.0 | 0.0 |

Leaving out sprites altogether saved 2.1 ms with four players and 1.35 ms with one, so that was the most to win from them alone. The rest comes from what became possible then: the canvas belongs to the RDP from the first wall to the finished picture. The CPU no longer waits for it, no longer writes it back from its cache or drops it from there once per view, and reads nothing from it.

## Sprites

`fdsprite.c` turns a sprite into textured rectangles. Only a sprite whose columns are cut off at different rows by nearer walls needs more than a few.

- **Full width.** Doom's low detail mode draws one color for every two pixels, and the CPU had time for no more. Now every pixel of the 320 columns shows its own texel. A sprite also sits at its exact place instead of jumping by whole column pairs.
- **Three sizes.** `sprites.fds` holds 1,304 pictures at full, half and quarter size, 7.3 MB. Like walls, sprites that are far away show averages. See [FDS1](../engine/tools/FDS1.md). Pictures come straight from the cartridge into free memory and stay there until something else needs the room.
- **Player colors** replace 16 entries of the palette in texture memory.
- **Spectres and invisible players** are made of the picture behind them, which the RDP cannot read in this format. The CPU still draws them. It waits for the RDP, draws and hands the canvas back.
- When memory runs short, the RDP finishes what it has, and all pictures that only waited for it are given back. A build that does this 2,159 times in the console test draws the same pictures.

## Grates

Grates, bars and vines go through the same code as walls, with exact edges and with holes in their texture. The wall bank has a second set of pages for them ([FDW2](../engine/tools/FDW2.md)). When a thin bar is averaged, it either disappears or closes the gap next to it. So the smaller sizes keep as many solid texels as the original has, and a fixed pattern spreads them. From far away a fence looks as dense as from near.

## Light on the RSP

`rsp_light.S` works out the light over the picture: glow around bright colors, haze, muzzle flashes and their light on walls, hits and pickups. Every cell of 10 × 12 pixels takes four texels of the canvas, which the CPU used to read. The program needs about 0.3 ms, while the RDP copies the canvas to the output. The CPU describes the room and the moment in 0.2 ms with four players. It took 1.6 ms for the whole job before.

## A camera that stands still

The copy of the world behind a camera that does not move is now made and restored by the RDP. The CPU used to keep track of what the sprites had covered. That is gone.

## Two mistakes that the tests found

- Commands are written with an instruction that claims a whole cache line without reading it. The first version of the crosshair took half a line, and what followed erased one of its four pixels now and then. Pictures differed from run to run until that was found. Every group now fills whole lines.
- A steep grate could reach one row past its view, into the status bar. Each view now has its own clipping rectangle in the RDP.

## Tests

- All 1,152 game states of the console test agree with 0.14, and so do the 4,800 of the 100 maps. All pictures agree between ares and Gopher64.
- `engine/tools/checksprite.py` is new. It runs random sprites, grates, crosshairs and copies through the code of the cartridge, draws the commands with a software RDP and compares 210 million pixels with a plain calculation. Pictures arrive as late as they can and have to leave memory all the time.
- `engine/tools/checkspritebank.py` compares every picture in all three sizes with the original data. `checkwallbank.py` now covers grates.
- `-DFD_CHECK_LIGHT` works out the light again in plain C. No difference in 2.2 million cells on all 100 maps.
- `-DFD_CHECK_FLOORS` found no difference in 14.7 million pixels.
- The campaign (saving, resuming, dying, options kept on the cartridge), all menus, one to four players, a missing pad, a console without Expansion Pak, PAL timing and sound without gaps were all tested again on the final cartridge.
- Functions and variables have new positions in the CPU's caches (`engine/layout`). With the old ones, drawing with four players took 4 ms longer.

## Memory

Over all 100 maps with their songs, the free memory outside the zone falls from 297 to 274 KB on average. The smallest amount falls from 175 to 153 KB (Phase 2 MAP30). The cartridge grows from 26.5 to 34 MB.

## Still open

- No figure here comes from a console. `F64-test.z64` shows its timings and its picture checks on screen.
- The busiest place found so far is the large yard of Phase 1 E1M1, with its many monsters. One player gets 26 to 30 pictures per second there. With console costs, drawing takes 32 ms from the same spot, 37 ms in 0.14. Walking the map takes 17 of the 32, and 4 go into finding out which walls hide each monster.
- With four players, walking the map takes most of the time now: 17 of 23.3 ms of drawing with console costs. That is the next candidate, also for the yard above.
- The inherited 512-entry intersection array in `p_maputl.c` still has no bound.
