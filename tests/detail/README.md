# Floor detail at a distance

A patterned floor can shimmer as the camera moves. Sampling a smaller picture that already averages each group of texels can calm the motion. This offline test asks how accurately two extra levels represent the average color under one pixel. It uses the first palette in the supplied Phase 1 WAD. The cartridge selects both extra levels by itself. Since 0.12 all three levels have 16 colors per texture, see [FDM3](../../engine/tools/FDM3.md). The figures on this page belong to the study with the full palette.

## Method

Run `python3 -B tests/detail/detail.py --verify` with NumPy installed. Add `--export /tmp/tiles.json` to reproduce the palette and eight most frequently referenced floor patterns for separate offline experiments. Frequency counts sectors, irrespective of screen area or time in view.

The test reads the 177 distinct 64 × 64 floor patterns referenced in Phase 1. Each 2 × 2 or 4 × 4 block is averaged in palette RGB, without gamma correction. The closest existing palette entry by squared RGB distance is selected. The resulting 32 × 32 and 16 × 16 maps need 1,280 extra bytes per pattern before compression. Storing both for every tested flat would add 226,560 bytes. No new palettes are needed.

For every source position with wraparound, the ideal is a centered box average. Edge weights are one half along each axis, so a four-texel footprint has five taps with weights 0.5, 1, 1, 1, 0.5. The test compares that result with the single source sample and with the nearest sample in the smaller aligned grid. It also measures absolute channel change after one horizontal texel of motion. The figures below give equal weight to each pattern. Lower error means closer to the chosen reference. Lower temporal change can also mean reduced contrast.

| Footprint | Mean error, single → reduced | Mean change, single → reduced | Lower error | Ties | Higher error |
| --- | ---: | ---: | ---: | ---: | ---: |
| 2 × 2 | 5.948 → 5.045 | 9.710 → 5.027 | 122 | 1 | 54 |
| 4 × 4 | 8.642 → 5.697 | 9.710 → 2.373 | 166 | 1 | 10 |

All measurements use 0–255 channels. The offline test covers one phase and a fixed sampling footprint. Some patterns lose contrast. The 0.8 guide compares output from two runs with and without distance filtering. The control is a test compile.

## What runs on the console

`engine/tools/fdmip.py` builds one page per texture from the original flats, with 64 × 64, 32 × 32 and 16 × 16 texels and 16 palette entries. [FDM3](../../engine/tools/FDM3.md) describes the file.

The RSP picks the level for each row of a floor from the distance of the row and the projection width. It uses 64 × 64 near the camera, 32 × 32 from 1.5 texels per output pixel, and 16 × 16 from 3. Walls and sprites are unaffected. Abrupt thresholds can still cause visible bands on individual materials.

## Independent verification

Run the commands below at the package root. The first script reads the WADs and checks every texel of the bank with its own palette search. The second runs the game's reader and rejects damaged banks. In the game, `-DFD_CHECK_FLOORS` compares every drawn floor with plain C, see the [console test](../console/README.md).

```sh
python3 -B tests/detail/verify_bank.py
python3 -B engine/tools/checkmip.py
```
