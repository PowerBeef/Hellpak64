# 0.19 engineering record

0.18 made pictures faster. 0.19 spends a part of that on how they look: fire and smoke can be seen through, monsters and items throw a soft shadow, shots and flames light the floor and the walls around them, and a single player gets twice as many columns. That is step 4 of the plan that followed the [audit of 0.15](Release-016.md#the-audit). No console was available. The [console costs](../tests/console-cost/README.md) make ares charge what memory and the RDP were measured to take on one.

## Results

Milliseconds per picture in the console test, as they follow each other in play: drawing and the next game step. The RDP works ahead.

| | 0.18 | 0.19 | |
| --- | ---: | ---: | ---: |
| Four players, console costs | 21.30 | 21.68 | +1.8% |
| One player, console costs | 9.17 | 9.07 | -1.0% |
| Four players, Gopher64 | 22.23 | 22.58 | +1.6% |
| One player, Gopher64 | 9.72 | 9.73 | +0.0% |
| Four players, ares | 23.72 | 24.01 | +1.2% |
| One player, ares | 10.62 | 10.58 | -0.4% |

The plan allowed the new looks to raise a picture to about 22.5 ms with four players and 10 ms with one. Both stay below that.

Live play with inputs up to four fields early or late, five runs per scene. "Costs" is ares with console costs. The display shows 60 pictures per second at most.

| Pictures per second | Costs 0.18 | Costs 0.19 | ares 0.18 | ares 0.19 | Gopher64 0.18 | Gopher64 0.19 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four players, main | 51.1–51.3 | 51.0–51.2 | 49.2–49.5 | 49.1–49.8 | 50.9–51.2 | 50.9–51.3 |
| Four players, second | 51.3–51.5 | 51.1–51.4 | 49.5–49.7 | 49.7–50.0 | 51.2–51.3 | 51.3–51.5 |
| One player, main | 59.4–59.5 | 59.4–59.7 | 59.5–59.7 | 59.5–59.7 | 59.5–59.7 | 59.5–59.5 |
| One player, door | 59.3–59.7 | 57.6–59.6 | 57.9–59.7 | 54.9–59.6 | 57.4–59.6 | 57.3–59.7 |

From the look at the pads to the screen it takes 33.3 ms with four players, as in 0.18, and 21.7 instead of 18.8 with one. The game begins a picture as late as it can while the CPU needed less than 14.7 ms for each of the last pictures. In the test route, 0.19 has a few more that take longer, so it waits less often.

The route through a door in E1M1 falls to between 35 and 50 pictures per second at its end if the player dies there and looks over the yard. That happens in some runs of both versions.

The [view sweep](../tests/sweep/README.md) draws 5,956 pictures from many places on all 100 maps. With console costs, drawing takes 5.1 ms on average with one player, as in 0.18, and 15.0 instead of 14.5 with four. The slowest picture for one player takes 21.5 instead of 23.3 ms, and for four 42.0 instead of 42.1. The RDP is done within 10.0 ms for one player and 11.3 for four in 99% of these views, and within 13.6 in all of them. The plan asked for 14.

The published console measurements of narrow triangles disagree, see [the record of 0.18](Release-018.md#results). With the other set of numbers the RDP takes 8.88 instead of 8.66 ms with four players and 5.93 instead of 5.80 with one, and a picture 21.69 and 9.07 ms.

## See-through fire and smoke

- **Three kinds.** Shots, explosions and the fog of a teleport are fire. Bullet puffs are smoke. Everything else stays solid. A table with one entry for each sprite says which frames belong to it and how much of the background they hide (`thin` in `r_things.c`).
- **The hot part stays solid.** Fire with one transparency for all of its pixels looks pale. So the RDP draws it twice: first the darker colors, mixed with what is behind them, then the bright ones at full strength, which also glow. Two palettes tell them apart, so no new pictures were needed.
- **Mixing with 16 bits.** The picture has 32 steps for red, green and blue. The ordered pattern of 0.18 also rounds what is mixed, so a cloud has no steps of its own.
- **Two patterns in a row cancel out.** The light over the finished picture used the same pattern again, and both together could be seen as a grid. Now the RDP draws the light on an image that begins one line higher. The pattern then falls on the other pixels and is nearly the opposite of the first. Its strength in test pictures falls from 1.9–3.2 to 0.24–0.45 of 255.

## Shadows and light on the floor

- **Soft discs** (`fdground.c`). After the floors and before the first sprite, the RDP mixes a round spot with the floor under each thing: a dark one under monsters, players, barrels, pillars and items, a colored one under shots, torches and lamps. A shadow gets weaker with the height of its thing over the floor. Corpses, spectres and whatever hangs from the ceiling have none.
- **Never over an edge.** A disc only shows where the floor of its thing does. The renderer knows these places column by column already, from the list of floors that it has just drawn. So no disc reaches onto a wall, over a step or over something nearer.
- **Cameras at rest** keep the rows of their floors with the picture, because the world is not drawn again.

## Light from shots on walls

The RSP already threw the light of up to four muzzle flashes on the walls. Now it takes six shots in flight as well (`fdfx.c`). Each has the color of its picture.

- **What it costs.** The plan allowed 0.3 ms. In the console test it takes 0.06 ms of a picture on average with four players, and nothing that can be measured with one. The goal is met on average, not everywhere: a picture for four players in which a shot lights a wall takes 0.5 ms longer, and one in which all four fire volleys without pause 0.85 ms. That is up to a quarter of a millisecond for each view.
- **What was saved.** The first version took samples of every wall in view, also for a light behind the camera, divided three times for each lit cell, and asked every line around a light whether it stands in the way. Now a view looks for the lights that can reach something in it, and samples only the walls near those. One light alone keeps its color without a division. And a line has to lie in the right direction and close enough before it is asked. A plain version on a PC gives the same light in 200,000 views, and no picture changed.
- **Cameras at rest** gain, too. A shot behind them no longer makes them draw their view again.

## Columns of one pixel

Doom's low detail draws every column twice, and up to 0.18 this version did the same with the edges of walls, floors and sprites. With one player, a column is now one pixel wide, so an edge that runs across the screen has 320 steps instead of 160. Two to four players keep the pairs.

- The width of a column is a setting of the view. The programs on the RSP know both.
- **Not in the heaviest views.** The plan allowed 1.2 ms in the slowest 1% of the views. Columns of one pixel took 2.3 ms there, and 0.7 ms on average. So a view goes back to pairs when its last picture had more than 110 pieces of wall, and returns below 95. That is the case in about 4% of the views in the sweep. In the slowest 1% it leaves 0.1 ms. The number of walls decides, not the time, so the same game shows the same pictures in every emulator.
- The clipping of walls went through its columns with too many values in memory instead of registers. The new loops need a quarter fewer instructions for each column. They also help split screens.

## Less to do

- **Floors lie closer together.** The rows with the first and last lines of a floor used to be as long as the widest view, in split screens too. Now they have the length of the view, so four views need a quarter of the cache for them. Their records moved apart from the rows and take one cache line each.
- **Sprites ask only the walls near them.** With at least twelve sprites and 24 pieces of wall in view, lists for overlapping parts of the screen say which walls can cover them. The yard of E1M1, one of the slowest places for one player, takes 21.1 ms at most, 22.2 in 0.18. The plan asked for less than 26.
- **The status bar stays.** Doom draws all numbers of the status bar for every picture. Now it draws those that changed. That saves 0.65 ms for each picture with one player, about as much as the finer columns cost.

## Two old holes

The search for pixels that nothing draws now also went through the places of the view sweep, and found two more kinds. Both are in Doom itself.

- Where a floor touches its ceiling, the line between them can lie exactly on a line of the picture. Neither of the two drew that line. Now the ceiling does.
- A few sectors have the sky over and under them. Both shared one record, and in a column with both, the upper one was lost. They have a record each now. That also closed the opening in E2M2, which was known since 0.12 and hidden behind a see-through wall.

## Tried and left out

- **Texture filtering.** The plan had it as an option. The RDP can smooth textures, but then it needs the texels next to a page as well. A page of a wall fills its half of the texture memory exactly, and the palette fills the other half. Without the extra column, every sixteenth texel of a wall would show a seam. Pages of fifteen columns would fit, but they would make every wall slower for everybody. Filtering only the floors would look odd next to sharp walls.
- **Fire with one transparency** for the whole picture, see above.

## Memory

Over all 100 maps with their songs, 536 KB stay free outside the memory of the game on average, 593 KB in 0.18. The smallest amount is 418 KB (Phase 2 MAP30), 475 KB in 0.18. The rows of the floors for 320 columns, the records for shadows and the lines around shots take the difference. The plan asks for at least 400 KB there.

## Tests

- **Same game.** The states after the 1,152 steps of the console test and the 4,800 steps on all 100 maps are those of 0.18, in ares and in Gopher64. Both emulators show the same pictures in both, and in all 5,956 views of the sweep. No pool of the renderer gets full.
- **Random play** of 636 games on all 100 maps and 100 checks of start places run without a report under two sanitizers, and so do 1.8 million views from every place where something stands.
- **Walls, floors and light on the RSP.** Test images that work everything out again in plain C find no difference on all 100 maps: 52 million words of walls, 171 million pixels of floors and 5.5 million cells of light. That was before the last small fixes, which did not touch the programs of the RSP. The light ran again on the final version, with 2.2 million cells.
- **No hole in a picture.** A test image fills every picture with a color that nothing uses and looks for what is left. The 4,800 pictures on all 100 maps have none any more. The view sweep finds some in two rooms without textures in Phase 2 MAP11 and MAP15, which a player cannot reach and which look the same in 0.18.
- **On a PC**, a software RDP draws 39 million wall pixels in columns of one and of two pixels, and 209 million pixels of sprites, grates, spectres and shadows, six million of them see-through. No shadow leaves the floor of its thing. The light of shots is compared with a plain version in 200,000 views.
- **Pictures at rest.** Cameras that stand still show the same 1,152 pictures with and without their kept views. The kept ones were used 543 times.
- Sound has no gap in live play, and none while the game saves on a slow chip.

## Still open

- No figure here comes from a console. `F64-test.z64` shows its timings and its picture checks on screen.
- The RDP now reads the picture back where it mixes something. The cost model charges for it, but mixing in a 16-bit image was only measured with a few shapes.
