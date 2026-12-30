# Console costs in ares

ares draws with the RDP in no time at all and charges one price for every data cache miss. A real console does neither. The patch in this folder makes ares charge what the hardware was measured to take, so that a change that moves work from the CPU to the RDP can be judged without a console.

The figures were measured on an NTSC console by the author of [playtendo](https://github.com/dacolera/playtendo) (commit 85627ed, BSD-3-Clause, see `playtendo/LICENSE`) with small test programs. Full-screen fill rates agree with [RDP-Timing-Tests](https://github.com/Thar0/RDP-Timing-Tests). Only the files in `playtendo/` come from there. `rdp_timing.*` has shorter include lines and no save-state function.

| Cost | Value |
| --- | --- |
| Data cache miss, writeback of a changed line | 35 and 14 CPU cycles |
| Instruction cache miss | 45 |
| Uncached read, uncached write | 32 more, and 17 behind a one-entry buffer |
| Any of these while the RDP is drawing | 1 to 28 more, depending on the megabyte and on what the RDP does |
| RDP command word, primitive, row | 2.7, 11 and about 14 RDP cycles, plus about one per pixel |
| Texture load | 15 cycles plus 0.43 per byte |

The end-of-picture interrupt, the busy flags and the waits of the CPU follow from these. The RSP runs with the timing of ares. The video output is not charged for its memory reads.

## Check

`python3 -B check.py -v` adds up the model for the command lists of the published RDP test and compares them with the console. It needs no emulator. For everything that this game draws besides triangles, rectangles of texture included, the median error is 1.2% and the largest 5.5%. Triangles of a single row, which floors use, are charged 15% more than the console took.

Upright triangles, which walls use since 0.13, need care. Up to 0.16 they were drawn into an 8-bit image, where the model is 5% below to 8% above the console. Since 0.17 they go into the output with 16 bits. There the model corrects its row times by what the slanted triangles of whole games cost, and it charges narrow upright ones 41% less than this test took, wide ones 19% more. Without that correction it is 9% below to 8% above. The published figures keep the correction. `FIT` in `check.py` shows which line of `rdp_timing.cpp` to change for the other way, and [the 0.18 record](../../research/Release-018.md) has both.

## Use

```sh
# In a copy of the ares folder, after bootstrap.sh
patch -d ares -p1 < engine/tools/layout/ares-trace.patch
patch -d ares -p1 < tests/console-cost/console-cost.patch
cp tests/console-cost/playtendo/rdp_timing.* ares/ares/n64/cal/
touch ares/ares/n64/n64.cpp && make
```

`CAL=1` switches the costs on and `CALCOUNT=1` only counts. The recompiler is off with `CAL=1`, so a run takes about five times as long. At every end of a picture the emulator prints a line that starts with `RDPC`.

```sh
ROM=F64-test.z64 WATCH=gametic.sym PADS=4 SERIAL=1 CAL=1 ./runner F64-test.z64 out 9500 0 2> out/run.log
python3 tests/console-cost/report.py out/run.log
CAL=1 python3 range.py Hellpak64-0.19.2.z64 F64.elf live
python3 tests/ranges/pace.py live
```

`tests/ranges/lag.py` measures the time from the pads to the screen in the same scenes. It needs an image built with `N64_EXTRA_CFLAGS=-DFD_LAG`. `lag.csv` has its results.

`0.11.csv` to `0.19.csv` hold the steps of the console test as `report.py` prints them. The live scenes are in `tests/ranges/*-costs.csv` and `pace.csv`.
