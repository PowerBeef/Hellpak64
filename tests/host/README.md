# The game on a PC

`build.sh` turns the game into a 32-bit PC program that plays by itself: random moves, shots, weapon changes, doors and switches, with a player that takes aim now and then. It runs the code of the cartridge from the game rules to the commands for the RDP. Only what talks to the console directly is replaced (`stubs.c`), and the RDP draws nothing. In split screens, the upper and the lower views take turns half of the time.

```sh
CHECKED=1 bash tests/host/build.sh /tmp/checked       # needs gcc -m32 with its sanitizers
PADS_DM="4 3" bash tests/host/play.sh /tmp/checked /tmp/play.txt "4 3 2" 2
python3 tests/host/faults.py /tmp/play.txt
```

Divisions by zero, results that are no number and results that are too large end the program, because they end the game on a console too.

With `CHECKED=1`, AddressSanitizer and UndefinedBehaviorSanitizer watch every access. The game's own memory manager is replaced by one that they can follow (`zone_checked.c`), and that throws away what may be thrown away much more often than the game would. A map thing that was removed counts as freed memory until its place is used again.

| Setting | Effect |
| --- | --- |
| `play.sh PROGRAM OUT "SKILLS" SEEDS STEPS` | Skill 4 is Nightmare. One line for each game in OUT |
| `PADS_DM="4 3 2"` | Numbers of players on the FreeDM maps |
| `EXIT=300` | Leaves the map every 300 steps, by the secret exit now and then, through the tally and the story |
| `VIEWS=48` | Plays nothing, but looks around from every place where something stands and from the middle of its square: 16 compass views and 48 at random. With all maps, 1.8 million views in a few minutes |
| `STARTS=1` | Only checks that the fog of a respawn is 20 units in front of all start places |
| `KEEP=folder` | Keeps the reports of the sanitizers |

Without `CHECKED`, the program is quick, and each line also counts wall pieces, sprites and floors. That shows whether two versions play and draw alike:

```sh
bash tests/host/build.sh /tmp/new && bash tests/host/build.sh /tmp/old ../older/engine
```
