# Changes

## 0.20

- **Your buttons show sooner.** With one player, a press reaches the screen after 18.5 ms on average instead of 24.5. With four, it takes 28 ms instead of 34. The game now looks six pictures ahead to decide how late it can still read the controllers.
- **Smoother heavy fights.** With two to four players, the upper and lower views take turns when a fight gets too much for one picture. In matches between four bots the game shows 51.5 pictures per second instead of 47.4, and each view is as fresh as before or fresher.
- **Less work for the same picture.** Drawing a fight takes 7% less time.
- **Light in the right place.** Muzzle flashes and the haze of a room depend on how far the walls are. With one player, 0.19 looked at the wrong part of the screen for that. The difference is small, and easiest to see when you fire next to a wall.
- **Honest numbers.** Up to 0.19, speed was measured on a quiet route. Now bots fight on many maps for it. All numbers here come from that, with the timing that others measured on real consoles.

The same input leads to the same state after every step as in 0.19. Pictures for four players are the same, pixel by pixel.

## 0.19.3

- **The hint for a dead player is back.** From the second split-screen match on, "A RESPAWN" was only a black box.

## 0.19.2

- **New name, new logo.** Up to 0.19 the game was called F64 Nightshift. Older documents keep that name.
- **Tidier menus.** The "Enhanced" labels are gone from the title screen and the menus. There has long been only one graphics mode.

## 0.19

- **Fire you can see through.** Shots, explosions, bullet puffs and the fog of a teleport mix with what is behind them. Their hot parts stay solid and glow.
- **Shadows and light on the floor.** Monsters, players and items stand on a soft shadow. Shots, torches and lamps throw their color on the floor under them. Neither ever reaches over an edge of the floor.
- **Shots light the walls.** Rockets, plasma and fireballs color the walls that they fly past, as muzzle flashes already did.
- **Finer edges with one player.** Walls, floors and sprites have 320 steps across the screen instead of 160. A view with very many walls goes back to 160, to stay fast.
- **No more grid in dark rooms.** The fine pattern that hides color steps can hardly be seen now, even close up.
- **What it costs.** With console costs, a picture for four players takes 2% longer, still about 51 per second. One player gets close to 60, as before, but the picture answers the pads after 22 ms instead of 19 in the test route.

The same input leads to the same state after every step as in 0.18. The menus, the map and the status bar look the same.

## Before

Every version has a detailed record of what changed, why, and how it was tested: [0.20](research/Release-020.md), [0.19](research/Release-019.md), [0.18](research/Release-018.md), [0.17](research/Release-017.md), [0.16](research/Release-016.md), [0.15](research/Release-015.md), [0.14](research/Release-014.md), [0.13](research/Release-013.md), [0.12](research/Release-012.md), [0.11](research/Release-011.md), [0.10.1](research/Release-0101.md) and [0.9](research/Release-09.md).
