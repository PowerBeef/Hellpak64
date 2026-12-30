# All maps

```sh
source sdk/env.sh
python3 tests/sweep/run.py maps /tmp/maps       # 48 game steps on each of the 100 maps
python3 tests/sweep/run.py views /tmp/views     # up to 64 pictures of each map from many places
```

Both build their own test image (`-DFD_ALL_MAPS` and `-DFD_SWEEP`), run it in ares and print a summary. Add `gopher64` to use that instead. An assertion, an exception or a map that is missing counts as a failure.

`views` puts the cameras where the things of a map stand and looks into four directions. Each view is drawn twice. The first picture finds only the textures of the view before in memory, as after a teleport. The second has all of its own. The figures leave out the wait for a free output image. The run also reports how full the pools of the renderer get.

Set `ARES` to a copy of the ares folder with the [console costs](../console-cost/README.md) and `CAL=1` to count those.

## Results

`0.20-maps.csv` and `0.20-maps-gopher64.csv` hold every step of `maps` in both emulators: time, picture and game state. `0.20-views.csv` holds every view with console costs. `check.py` checks that the emulators agree and that no pool of the renderer gets full.

`compare.py` compares two versions from the logs of `maps`. `../console/maps-0.20.csv` came from it.
