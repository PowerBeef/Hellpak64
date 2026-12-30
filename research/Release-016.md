# 0.16 engineering record

0.16 is about even picture times and about faults. The [audit of 0.15](#the-audit) had found game steps and pictures that took many times longer than usual, a gap in the sound with every save on a real save chip, and seven faults in rare situations. No console was available. The [console costs](../tests/console-cost/README.md) make ares charge what memory and the RDP were measured to take on one.

## Results

Milliseconds per picture in the console test. A picture counts its drawing and then the longer of the next game step and what the RDP still has to do.

| | 0.15 | 0.16 | |
| --- | ---: | ---: | ---: |
| Four players, console costs | 26.28 | 24.99 | -4.9% |
| One player, console costs | 11.24 | 10.28 | -8.5% |
| Four players, Gopher64 | 27.41 | 25.72 | -6.2% |
| One player, Gopher64 | 11.82 | 10.40 | -12.0% |
| Four players, ares | 29.29 | 27.45 | -6.3% |
| One player, ares | 13.43 | 12.07 | -10.1% |

The game step alone falls from 1.79 to 1.14 ms with four players and from 4.45 to 3.46 ms with one.

Live play with inputs up to four fields early or late, five runs per scene. "Costs" is ares with console costs. The display shows 60 pictures per second at most.

| Pictures per second | Costs 0.15 | Costs 0.16 | ares 0.15 | ares 0.16 | Gopher64 0.15 | Gopher64 0.16 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four players, main | 44.7–45.3 | 45.4–45.9 | 43.0–43.5 | 44.8–45.2 | 45.0–45.5 | 46.4–46.5 |
| Four players, second | 45.6–45.8 | 46.1–46.7 | 43.5–44.1 | 45.5–45.8 | 45.7–45.8 | 47.0–47.1 |
| One player, main | 58.8–59.2 | 59.8–59.8 | 58.6–59.1 | 59.7–59.8 | 58.9–59.5 | 59.8–59.8 |
| One player, door | 58.9–59.5 | 57.0–59.7 | 57.2–59.1 | 56.6–59.6 | 56.0–59.1 | 58.8–59.8 |

In the slower runs of the door route, the player dies in the large yard of E1M1, the slowest place with one player, and looks at it from the floor. The same view takes 33.5 ms with console costs, 34.7 in 0.15.

On the 100 maps in ares, the time changes by -22.3% (E4M9) to +0.1% (MAP05), and by -8.4% in the middle.

## Game steps

- **Things in a pool.** Monsters, items and missiles lay wherever the memory manager found room, at any multiple of four bytes. Now they stand in blocks of 32, each at the start of a cache line, with the fields that a step needs in the first three lines (`fdthings.c`).
- **Lines of a map** begin with their first corner and their direction. Whether something crosses a line can mostly be told from that one cache line.
- **Shots end at the first wall.** The original looks for everything along the whole range of a shot, sorts it and stops at the first wall. The search now stops a block behind that wall. In 2.2 million shots and aims of random games, the rest of the search found 4.8 million more things and lines, none of them in front of the wall.
- **Noise.** After each shot, the original spreads the noise through the map for monsters to hear. FreeDM has no monsters, so it does not do that any more. In the campaign it is skipped when nothing has changed since the last shot.

The longest step with four players falls from 22.1 to 14.1 ms, with one player from 22.4 to 11.9 ms. The plan wanted every FreeDM step below 8 ms. That is reached in two live matches with 928 steps, where the longest takes 5.7 ms (13.8 in 0.15). It is not reached in the eight steps of the console test in which all four players fire a super shotgun at the same moment: 80 pellets take 10.7 to 14.1 ms. No other step there takes more than 4 ms.

## Textures and sounds without a pause

- **Every wall texture from the cartridge.** [FDW3](../engine/tools/FDW3.md) adds the full size to the two smaller ones. Before, the CPU unpacked patches and put a texture together the first time it was seen close up. The map walk goes on while pages arrive. The first picture of a map in the console test took up to 160 ms and takes up to 111 ms now.
- **No more crowding.** Each page has two sets of four places where it can go. Before, there was one, and a view with five pages for the same four places had to wait for the RDP.
- **Sounds are stored unpacked** ([FDA1](../engine/tools/FDA1.md)) and start when their first few kilobytes are there. Starting a sound took up to 16.4 ms, now at most 0.2 ms.
- **Eight sounds at once** instead of three. Together they are no louder than the three loudest of them. At full volume, the test scenes peak at 92% of what the output can take, 98% in 0.15.

Textures take more than 1 ms in 22 of 1,144 pictures of the console test, up to 3.7 ms where 15 new pages come into view at once. The plan wanted 1 ms at most. The cartridge does not deliver them faster.

## Saving

A save erases a block of 16 KB on the save chip and then writes 128 bytes. On a real chip the erase can take half a second. The game used to wait for it, and the sound stopped once its queue of 70 ms was used up. Now the game goes on and looks once per picture whether the chip is done. `tests/save/gap.py` runs a save in an ares whose chip takes 500 ms: 0.15 is silent for 477 ms, 0.16 not at all. The old checkpoint stays valid until the new one has been written and read back, as before. `tests/save/check.c` cuts the power in every state of the chip.

## Faults

- **Things that are gone.** Monsters can hold on to a target that has been removed. The original reads the freed memory, and so did 0.15 in three of 336 random games. A place in the pool is now only used again when nothing points to it.
- **A tally picture after the tally.** One picture at the end of a tally could read names that had just been freed.
- **The fog of a respawn** appeared at a random place near a third of all start places, because an angle was treated as signed. All 299 are right.
- **Limits.** The lists of crossed lines, of moving walls and of the final boss's targets had no check. The donut special could follow a line without a second side.
- **A switch that turns back** played its sound at a random address. It sounds at the switch now.
- **Halos.** With more than twelve lights in view, the nearest twelve shine. It used to be the farthest.
- **The light of a room** changes within a quarter of a second when you enter it, not at once.

## Memory

Over all 100 maps with their songs, 731 KB stay free outside the memory of the game on average, 268 KB in 0.15. The smallest amount is 612 KB (Phase 2 MAP30), 149 KB in 0.15. The title pictures come from the cartridge a row at a time, a canvas that nothing used is gone, and the clip lists and the game's own memory are smaller. The cartridge grows from 34 to 48 MB of 64.

## Tests

- All 1,152 pictures and game states of the console test agree with 0.15, and so do the 4,800 on all 100 maps. ares and Gopher64 agree in every picture.
- The [game on a PC](../tests/host/README.md) is new. It plays random games on all 100 maps under two sanitizers, with Nightmare, three or four players and level changes. 636 games end without a report. 336 more play and draw exactly as in 0.15, apart from the fog of a respawn.
- The [view sweep](../tests/sweep/README.md) is new too: 5,956 pictures from many places on all maps. No pool of the renderer gets full. The list of commands for the RDP does in 19 pictures with four players, which then wait a moment.
- `tests/all.sh` runs everything that needs no console.

## The audit

The audit read all engine code of 0.15, ran it under sanitizers, recorded views on all maps and tried out ideas for speed. Its plan goes on: 0.17 draws straight into the output picture with 16-bit colors and all 240 lines, instead of an indexed picture of 200 lines that is copied afterwards. 0.18 lets the RSP build the triangles of walls, which the CPU does now. 0.16 frees the memory that 0.17 needs.

## Still open

- No figure here comes from a console. `F64-test.z64` shows its timings and its picture checks on screen.
- The large yard of Phase 1 E1M1 is still the slowest place with one player, and walking the map still takes most of the time with four.
