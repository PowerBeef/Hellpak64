# Fights

The [console test](../console/README.md) replays fixed scenes, and [ranges/](../ranges) plays one recorded route. Both are kinder than a real match. Here a bot plays (`engine/src/fdbot.inc`). It turns to the nearest foe, keeps shooting, dodges, and walks on when it sees nobody.

```sh
source sdk/env.sh
python3 tests/fights/run.py fights /tmp/fights          # twelve fixed fights
python3 tests/fights/run.py live /tmp/arenas 4          # four bots in all 32 arenas
python3 tests/fights/run.py live /tmp/campaign 1 3      # one bot on every third campaign map
```

Set `ARES` to a copy of the ares folder with the [console costs](../console-cost/README.md) and `CAL=1` to count those. Without them the times say little.

- **`fights`** draws one picture for every game step. The same fights happen in every version, picture by picture, so two versions can be compared: `run.py report OLD/run.log NEW/run.log`. It counts pictures and game states that differ.
- **`turns`** draws every picture of the split-screen fights three times: whole, then only its upper and only its lower views. All three have to look the same.
- **`live`** plays in the real game loop with all of its timing, 600 game steps on each map. It reports the pictures in a second, how often each view is new, and the delay: the time from the look at the pads to the refresh of the television that shows the picture. How a fight goes depends on the speed, so two versions do not play the same one. Compare means, not single maps.

`-DFD_FIGHTS=2` puts the scenes of the console test before the fights. New places for code and data are chosen with that image, see [layout](../../engine/tools/layout/README.md).

## Results

`fights.csv`, `arenas.csv` and `campaign.csv` hold what `run.py` measured for 0.19 and 0.20 with console costs. The bot was added to a copy of 0.19 for that. `check.py` works out the means that the [front page](../../README.md) and the [record of 0.20](../../research/Release-020.md) name.
