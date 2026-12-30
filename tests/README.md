# Verifying 0.19.3

Run commands from the source root on Linux. Use a fresh extraction, the dependencies in [BUILD.md](../BUILD.md) and a C compiler with AddressSanitizer and UndefinedBehaviorSanitizer. Keep Python assertions enabled.

The evidence was recorded with 0.19, which differs from 0.19.3 only in its name, its title screen and menus, and one line of the split screen. It is in [console/](console/README.md), [sweep/](sweep/README.md), [console-cost/](console-cost/README.md) and [ranges/](ranges). [sound/](sound/README.md) is from 0.14, whose mixer is unchanged. [save/](save/check.c), [triggers/](triggers/check.c) and [campaign/](campaign/check.py) are run again for each release. The ares [baseline and reference](../ares/README.md) were captured with 0.10 and 0.10.1. The replay, map and three-player captures below were made with 0.9 and 0.10 and are kept as they were. `verify.sh` checks that they are intact. Their recorded source digests belong to the 0.10 package.

`bash verify.sh` runs the host tests and recalculates the published comparisons from captured evidence. It needs neither the N64 toolchain nor an emulator. GitHub runs it after [every change](../release/README.md). Use `bash host.sh` for the host subset. `bash tests/all.sh NEW_FOLDER` runs everything that can be repeated without a console, including both emulators and [random play and 1.8 million views on a PC](host/README.md), in a few hours. The tests include all 110 songs mixed against an exact calculation if the SDK is installed, 39 million wall pixels and 209 million pixels of sprites, grates and shadows drawn by a software RDP, every monster, item, weapon and sound in the banks against the supplied game data, 272,878 rings of walls, the checkpoint format with a power cut in every state of the save chip, 77 scoreboard cases, 410,880 clip copies, 1,024 seven-shot comparisons, a 20-pellet retargeting fixture, impact specials, filter checks, decoding the supplied IWADs and sight data.

## Capture the cartridge in ares

See the [ares guide](../ares/README.md) for the emulator build and live benchmark. Use the release ROM with its matching ELF. The instrumented diagnostic hashes in replay/ identify different binaries.

To repeat the two extra three-player checks, first build the frontend and release. The packaged symbol list matches the bit-identical release. Regenerate the symbol list from the corresponding ELF for a changed image. Use a new output directory and unset any environment overrides for video region, saves and memory.

```sh
export ROM="$PWD/Hellpak64-0.19.3.z64" WATCH="$PWD/ares/f64.sym"
export LP_NUM_THREADS=1
d=$(mktemp -d)
PADS=3 bash ares/play.sh "$d/quick3" 425 25 1:40-58:UP 1:85-106:CU 1:250-320:FWD+Z 2:235-310:CR+Z 3:265-345:SL+Z
PADS=2 bash ares/play.sh "$d/missing3" 265 50 1:40-58:UP 1:85-106:CU 1:175-195:START
python3 -B tests/trio/trio10_ares.py "$d/quick3" "$d/missing3"
```

The original three-player run additionally used RECORD=1 to capture footage. The scripts count attack commands and separately check sampled ammo decreases. One held attack can span multiple command ticks.

## Same-step replay

With the SDK environment loaded, a built ares frontend and the patch utility installed, run the following to create a disposable capture. The modified frontend records the indexed screen for each completed step. This additional instrumentation is confined to the diagnostic build.

```sh
d=$(mktemp -d)
bash tests/replay/build-host.sh
bash tests/replay/build.sh engine "$d/match"
python3 -B tests/replay/record.py "$d/match"
sha256sum "$d/match/trace/indexed.ci8"
cat tests/replay/live/indexed.sha256
python3 -B tests/replay/check.py
```

The final command verifies the packaged captures. The archive keeps one compressed copy of the shared pixel stream, the separately recorded digests and each state trace. visplay and live are 0.9 and 0.10. The remaining trials are described in [the engineering record](../research/README.md). Per-camera diagnostics use `python3 tests/replay/lens.py engine "$d/instrumented"` before building from that directory. The extra counters affect the cost of rendering. The separate locked/ probe advances 512 E1M1 ticks with 144 recorded checkpoints in replay/lock09 and replay/lock10.

## Map coverage

`python3 -B tests/maps/check10.py` compares archived 0.9 and 0.10 diagnostics on the 100 maps. There are 500 startup samples, 1,000 static samples and 2,200 route samples. The check requires matching poses, state fields, filter audits and checksums for indexed and video output. It reports allocator changes separately. Across maps the median recorded difference was zero bytes, with extremes of −56 and +28 bytes.

The map sweep used the separate ParaLLEl N64 core at revision 9022a97. This diagnostic is independent of the ares performance tables. The hashes for the core and header are in maps/maps10/libretro.sha256. With the SDK loaded and LIBRETRO_PATH set to the directory holding libretro.h and parallel_n64_libretro.so, run the following in a disposable extraction.

```sh
d=$(mktemp -d)
bash tests/maps/sweep.sh engine "$d/maps10" all
cp -r tests/maps "$d/checks"
cp -r engine "$d/engine"
mkdir "$d/tests"
mv "$d/checks" "$d/tests/maps"
(cd "$d" && python3 -B tests/maps/check10.py --take)
```

The final command only updates the temporary copy of the comparison. It expects a matching core. Sampling cannot certify every route, save state or multiplayer combination.
