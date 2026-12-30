# Hellpak 64

![Hellpak 64](docs/logo.png)

An unofficial Nintendo 64 shooter for one to four players, built with [Freedoom](https://freedoom.github.io/) data. Version 0.19.2, an alpha.

| | |
| --- | --- |
| ![The title screen](docs/title.png) | ![A campaign map](docs/campaign.png) |
| ![Three players on one screen](docs/three-players.png) | ![Four players on one screen](docs/four-players.png) |

- **100 maps on one cartridge.** The 36 maps of Phase 1, the 32 of Phase 2 and the 32 FreeDM arenas.
- **One to four players.** The campaigns are for one player. Deathmatch is for two, three or four on one screen.
- **Made for the real hardware.** It runs in 16-bit color at 320×240 with smooth light, glow, shadows and see-through fire. It needs an Expansion Pak (8 MiB).
- **Two emulators.** [ares](https://ares-emu.net/) and [Gopher64](https://github.com/gopher64/gopher64) are accurate enough to run it. Others are not supported.

This is an unofficial homebrew project. It is not made, approved or endorsed by the Freedoom project, id Software or Nintendo.

## Start

Open **Hellpak64-0.19.2.z64** in ares, Gopher64 or on a console with an Expansion Pak. Set up a controller in port 1 and assign a separate controller to each additional port in order.

Saves from 0.8 on work. The first save converts one made before 0.10.1, and those older versions cannot read it afterwards, so keep a copy of the save file if you might go back. Emulators name the save file after the ROM. To go on with a save from *F64 Nightshift*, give a copy of it the new name.

## Play

- **Three players** — Highlight FreeDM and press **C-Up**. The first three players get equal viewports with color strips. The fourth quadrant shows the map, time, scores and lead or tie. If the match waits for a pad, check ports 1 through 3.
- **Custom match** — Highlight FreeDM and press **A**. Choose a map, use left or right on Players to select 2P, 3P or 4P, and choose a frag limit. Press **Start** to launch.
- **Campaign** — Choose Phase 1 or Phase 2. Press **Start** to resume your last checkpoint, or to start a new game if you have none. Press **A** for setup. A checkpoint restores the map start and inventory. Each Phase 1 episode keeps its own.
- **In play** — Move and turn with the stick. Use **Z** to fire, **A** to interact or respawn, C-left and C-right to strafe, C-up and C-down for weapons, **B** for the strafe modifier, **R** to run or walk and **Start** to pause.
- **Options** — Sound, music, brightness, auto run and safe area, in setup and in the pause menu. They are saved on the cartridge. Use safe area if your TV cuts off the edges.

## Changes in 0.19.2

- **The game has a new name and a title logo of its own.** Up to 0.19 it was called F64 Nightshift.
- **Tidier menus.** The "Enhanced" labels are gone from the title screen and the menus. There has long been only one graphics mode.

Nothing else changed. The figures below were measured with 0.19, and older documents keep the old name.

## Changes since 0.18

- **Fire you can see through.** Shots, explosions, bullet puffs and the fog of a teleport mix with what is behind them. Their hot parts stay solid and glow.
- **Shadows and light on the floor.** Monsters, players and items stand on a soft shadow. Shots, torches and lamps throw their color on the floor under them. Neither ever reaches over an edge of the floor.
- **Shots light the walls.** Rockets, plasma and fireballs color the walls that they fly past, as muzzle flashes already did.
- **Finer edges with one player.** Walls, floors and sprites have 320 steps across the screen instead of 160. A view with very many walls goes back to 160, to stay fast.
- **No more grid in dark rooms.** The fine pattern that hides color steps can hardly be seen now, even close up.
- **What it costs.** With console costs, a picture for four players takes 2% longer, still about 51 per second. One player gets close to 60, as before, but the picture answers the pads after 22 ms instead of 19 in the test route.

The same input leads to the same state after every step as in 0.18. The menus, the map and the status bar look the same.

## Measured

Eight fixed scenes, one game step per picture, mean milliseconds. Lower is better. Both versions play the same 1,152 steps. This is the time from one picture to the next in play. It is drawing and the game step, because the graphics chip works ahead.

| | Console costs 0.18 → 0.19 | ares 0.18 → 0.19 | Gopher64 0.18 → 0.19 |
| --- | ---: | ---: | ---: |
| Four players (FreeDM MAP01, 08, 11, 18) | 21.30 → 21.68 | 23.72 → 24.01 | 22.23 → 22.58 |
| One player (E1M1, E3M9, Phase 2 MAP11, 26) | 9.17 → 9.07 | 10.62 → 10.58 | 9.72 → 9.73 |

"Console costs" is ares with the [memory and graphics timing](tests/console-cost/README.md) that others measured on a console. All three are models. Nothing here was measured on a console. The console test image (built as `F64-test.z64`) shows its timings on screen, on a console too. See the [console test](tests/console/README.md).

Live play with inputs up to four fields early or late. "Costs" means console costs.

| Pictures per second | Costs 0.18 | Costs 0.19 | ares 0.18 | ares 0.19 | Gopher64 0.18 | Gopher64 0.19 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four players, main | 51.1–51.3 | 51.0–51.2 | 49.2–49.5 | 49.1–49.8 | 50.9–51.2 | 50.9–51.3 |
| Four players, second | 51.3–51.5 | 51.1–51.4 | 49.5–49.7 | 49.7–50.0 | 51.2–51.3 | 51.3–51.5 |
| One player, main | 59.4–59.5 | 59.4–59.7 | 59.5–59.7 | 59.5–59.7 | 59.5–59.7 | 59.5–59.5 |
| One player, door | 59.3–59.7 | 57.6–59.6 | 57.9–59.7 | 54.9–59.6 | 57.4–59.6 | 57.3–59.7 |

The ROM occupies 50,282,496 bytes. Its SHA-256 is `1ef178ee4eb71beba367083983838e333294208faa5ef452c48a393851ada1e2`.

## Build and test

Read [BUILD.md](BUILD.md) for dependencies. Run `bash build.sh` to build from the prepared data or `bash build.sh --from-wads` to regenerate it from the supplied Freedoom archives. `bash verify.sh` checks the archives, host tests and captured results.

See the [release record](research/Release-019.md), [test instructions](tests/README.md), [ares setup](ares/README.md) and [Gopher64 setup](gopher64/README.md). Physical N64 behavior, complete playthroughs and every multiplayer combination remain unverified.

## License

The engine comes from the Linux Doom source and is under the [GNU General Public License version 2](LICENSE). Maps, pictures, sounds and music come from Freedoom and FreeDM 0.13.0 under the [3-clause BSD license](licenses/COPYING.txt), with [credits](licenses/CREDITS.txt) and [music credits](licenses/CREDITS-MUSIC.txt). The fonts use the Open Font License. [NOTICE.md](NOTICE.md) has all sources.

If you pass on the ROM, pass on these notices too, and offer the source code with it.
