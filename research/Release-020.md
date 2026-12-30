# 0.20 engineering record

0.20 answers the controller sooner and keeps heavy fights smoother. No console was available. The [console costs](../tests/console-cost/README.md) make ares charge what memory and the RDP were measured to take on one.

## A kinder test than a real fight

Up to 0.19, live speed was measured with one recorded route. That gave about 51 pictures per second with four players, close to 60 with one, and 22 ms from the pads to the screen with one. That route has few foes and long quiet parts. A match is harder. So a [bot](../tests/fights/README.md) now plays: it hunts the nearest foe and never stops shooting. Against it, 0.19 reaches 47.4 pictures per second with four players and 58.4 with one, and a press needs 24.5 ms with one player.

The game was the same. Only the old numbers looked better than they should.

## Results

The bot in the real game, with console costs: four of them in 16 arenas, and one on 17 campaign maps, 600 game steps each. Means over all maps.

| | Four players 0.19 | Four players 0.20 | One player 0.19 | One player 0.20 |
| --- | ---: | ---: | ---: | ---: |
| Pictures per second | 47.4 | 51.5 | 58.4 | 58.8 |
| Each view new, times per second | 47.4 | 48.7 | 58.4 | 58.8 |
| From the look at the pads to the screen, ms | 34.1 | 28.2 | 24.5 | 18.5 |
| The same, 95% of the pictures within, ms | 44.9 | 40.9 | 36.5 | 29.6 |

The three heaviest arenas, one in the middle and the lightest, 0.19 → 0.20:

| Arena | Pictures per second | Each view | Delay, ms | Half pictures |
| --- | ---: | ---: | ---: | ---: |
| MAP17 | 33.2 → 51.6 | 33.2 → 34.2 | 42.1 → 30.0 | 67% |
| MAP07 | 37.9 → 44.9 | 37.9 → 38.7 | 38.1 → 33.6 | 28% |
| MAP23 | 40.0 → 44.9 | 40.0 → 42.1 | 37.8 → 34.1 | 12% |
| MAP21 | 47.5 → 49.5 | 47.5 → 49.5 | 34.0 → 29.7 | 0% |
| MAP29 | 59.6 → 59.6 | 59.6 → 59.6 | 26.1 → 18.0 | 0% |

Milliseconds per picture in the console test, drawing and the next game step. Both versions play the same steps.

| Milliseconds per picture | 0.19 | 0.20 | |
| --- | ---: | ---: | ---: |
| Four players, console costs | 21.68 | 20.54 | -5.3% |
| One player, console costs | 9.07 | 8.67 | -4.4% |
| Four players, Gopher64 | 22.58 | 21.31 | -5.6% |
| One player, Gopher64 | 9.73 | 9.27 | -4.7% |
| Four players, ares | 24.01 | 22.44 | -6.5% |
| One player, ares | 10.58 | 10.10 | -4.6% |

The [view sweep](../tests/sweep/README.md) draws 5,956 pictures from many places on all 100 maps. With console costs, drawing takes 4.8 instead of 5.1 ms on average with one player and 14.6 instead of 15.0 with four. The slowest picture for one player takes 19.9 instead of 21.5 ms, and for four 39.3 instead of 42.0. On the 100 maps in ares, a picture takes 4.7% less time in the median. The largest change is -11.3%. One map, E1M9, takes 2.9% longer.

The recorded route hardly changes, because its pictures already kept the refreshes that they could. "Costs" is ares with console costs.

| Pictures per second | Costs 0.19 | Costs 0.20 | ares 0.19 | ares 0.20 | Gopher64 0.19 | Gopher64 0.20 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four players, main | 51.0–51.2 | 51.0–51.3 | 49.1–49.8 | 48.9–49.8 | 50.9–51.3 | 50.9–51.0 |
| Four players, second | 51.1–51.4 | 51.2–51.3 | 49.7–50.0 | 49.1–50.0 | 51.3–51.5 | 51.0–51.2 |
| One player, main | 59.4–59.7 | 59.1–59.5 | 59.5–59.7 | 59.2–59.5 | 59.5–59.5 | 59.2–59.7 |
| One player, door | 57.6–59.6 | 57.1–59.6 | 54.9–59.6 | 58.4–59.8 | 57.3–59.7 | 58.8–59.6 |

On that route it takes 28.5 instead of 33.3 ms from the look at the pads to the screen with four players, and 16.6 instead of 21.7 with one.

## When a picture begins

The time from the look at the pads to the screen has two parts: the work itself, and waiting for the next refresh of the television. A game that begins each picture at once waits at the end, with old input. One that waits first has newer input, but if it waits too long it misses the refresh, and that shows.

- **0.19 gave up too early.** It only waited while the longest of the last 32 pictures took less than a refresh. In a fight, one of them nearly always took longer, so it did not wait at all, most of the time.
- **0.20 looks ahead.** It asks whether the next six pictures can all keep their refreshes: each needs the time of the newest one plus the largest jump of late, some have a game step, and the RDP comes after the last. What is left over, less 2.5 ms, is the time that the first can wait. A single long picture no longer matters if the ones after it can catch up.
- Other rules and many settings were tried first on recorded times of such fights.

## Views take turns in heavy fights

With two to four players, some fights take 30 ms and more to draw. Then all views used to become slow together, and every picture needed two or three refreshes.

Now, once drawing takes longer than 28 ms, only the upper or the lower views are drawn for a picture, in turns. The other half stays as it was in the picture before. The RDP copies it. Below 24 ms, everything is drawn for each picture again.

- **Newer input for everyone.** A picture with half of the views is done sooner. In MAP17, the heaviest arena, the delay falls from 42 to 30 ms.
- **No view gets slower.** In each of the 16 arenas, every view is new as often as before or more often. More pictures also mean that something on the screen moves more often.
- Shaking, scores and messages belong to their view and change with it.
- A test image compares the halves with the whole picture. It found one mistake on the way: a camera at rest keeps the lists of its last picture, and one of them came from the wrong place, so a vine vanished.

## Less to do for each picture

Profiles of twelve fixed fights showed where the time goes. 0.20 draws them 7% faster, with the same pictures.

- **One loop through the map.** Doom finds what is in view by walking a tree, with a function that calls itself. Each call had to save and load registers. Now it is a single loop with a short list. The line that splits a room and what lies on both sides of it share a cache line.
- **Things come after the walls.** Monsters and items were worked out in the middle of that walk, which pushed its code out of the cache each time. Now they wait in a list until it is done. Their order is the same.
- **Less work for small walls.** Most pieces of wall in a fight are only a few columns wide. The position of the texture is now worked out only if some of it can be seen, and only the parts of a wall that are in use get a record.
- **The light on walls** gets its depth directly from the walls that are drawn, instead of going through all records later.
- **Compiled for speed.** Three files of the renderer are built with `-O2` now. They were built for size to spare the cache, which no longer helps with the new loop.
- **New places in the cache** for code and data, chosen with the usual scenes and with fights. The earlier choice knew only the scenes.

## A mistake in the light of 0.19

Some of the light depends on how far away the wall behind it is: the flash of your own weapon, the haze of a room, and where the glow of a lamp has to end. 0.19 brought columns of one pixel for one player, but the list of these distances still counted pairs. So the left half of the view was spread over the whole screen, and the light looked at the wrong walls. The difference is small, 0.5 of 255 on average in 24 pictures, but up to 40 where a weapon is fired next to a wall. The list is right now, and a test on a PC compares it with a plain version in 200,000 views. All pictures for two to four players are the same as before.

## Memory

Over all 100 maps with their songs, 546 KB stay free outside the memory of the game on average, 536 KB in 0.19. The smallest amount is 427 KB (Phase 2 MAP30), 418 KB in 0.19.

## Tests

- **Same game.** The states after the 1,152 steps of the console test and the 4,800 steps on all 100 maps are those of 0.19, in ares and in Gopher64. Both emulators show the same pictures in both, and in all 5,956 views of the sweep. All pictures for four players are those of 0.19. No pool of the renderer gets full.
- **Same fights.** Twelve fights of 120 steps look the same in both versions with four players, picture by picture, and end in the same state with one.
- **Half pictures.** A test image draws every picture of the split-screen fights again in two halves, each with the other half from the picture before, with four, three and two players. All 2,160 look like the whole picture. Random play on a PC takes turns half of the time, too.
- **Random play** of 636 games on all 100 maps and 100 checks of start places run without a report under two sanitizers, and so do 1.8 million views from every place where something stands.
- **Light on the RSP.** A test image works out every cell again in plain C on all 100 maps. None of 2.2 million differs.
- **No hole in a picture.** Another one draws the 4,800 pictures of all maps over changing backgrounds and finds no pixel that nothing covers.
- **On a PC**, a software RDP draws 39 million wall pixels, and 209 million pixels of sprites, grates, spectres and shadows. The order in which things wait for the end of the walk is compared with the old one, and the depth for the light with a plain version.
- **Saving, resuming and options** work as before. Sound has no gap in live play, and none while the game saves on a slow chip.

## Still open

- No figure here comes from a console. `F64-test.z64` shows its timings and its picture checks on screen.
- The heaviest arenas are still far from 60 pictures per second with four players. Most of what is left is spread over many small parts.
