# Nightshift 0.10.1 in ares v148

This folder keeps the full 0.10.1 capture. For 0.20 see [tests/console](../tests/console/README.md), [tests/console-cost](../tests/console-cost/README.md) and [research/Release-020.md](../research/Release-020.md).

Open **RESULTS.md** for the direct Enhanced comparison. The **baseline** directory contains the published 0.10 evidence and **v0.9** the older one. **reference** contains the new 0.10.1 capture. This developer package supplies scripts, traces, test saves in hexadecimal and lossless screenshots. It excludes the game ROM, ELF, emulator executables, raw audio and console firmware.

## Verify the archived suite

Use Python 3.10 or later with NumPy and Pillow. From this directory run the following.

```sh
python3 -B verify.py
```

The verifier checks file digests, the identities of the original 0.10 ROM and ELF, the exact 15 schedules, every stored screenshot against its video trace, and all 15 checks on each build. It regenerates throughput, Count timings, submission cadence, route comparisons and image metrics from the archived evidence in a temporary directory. It validates the audio sample counts for each window. Recomputing PCM amplitude statistics requires a fresh capture with `--pcm`.

## Build the test frontend

On Linux x86-64 install GCC and G++ supporting C++20, Make, curl, tar, awk, sed, coreutils, zlib headers and a Vulkan driver. See mesa/summary.txt for the original software Vulkan setup. The script checks the SHA-256 of the public ares v148 source archive before compiling. The existing desktop emulator remains unchanged.

```sh
JOBS=4 bash bootstrap.sh
# Optional, for the supported Mesa host
bash mesa/setup.sh
```

The frontend uses the v148 N64 recompiler, SD output and Vulkan paraLLEl-RDP with Homebrew Mode disabled. The default comparison uses 8 MiB and NTSC. Separate PAL and 4 MiB checks use the same controller scripts as 0.10. Player events go through normal emulated controllers. The frontend reads the emulated CPU data cache or RDRAM at each video field and writes game memory only when POKE is set, which the campaign checks use to cause a death or a level exit.

## Capture a build

Use the benchmark build (`make -C engine BENCH=1`) and its unstripped ELF. The release has no timers. Put the SDK's mips64-elf-nm and mips64-elf-readelf on PATH. The scripts use target DWARF layout information and symbol addresses, so the game and ELF must be from the same build. Run from the harness directory.

```sh
source /path/to/sdk/env.sh
export LP_NUM_THREADS=1 TIMEOUT=1200
python3 -B benchmark.py ../engine/F64-bench.z64 ../engine/build-bench/F64-bench.elf trial \
    --suite --quality --pcm --compare baseline/metrics.csv -j 4
python3 -B prepare.py trial ../new-source-package/ares
```

Choose fresh directories for the capture and package. The staging command validates both suites and publishes the new directory only after verification succeeds. A release comparison requires the original snapshot intervals and all 15 matching schedules. The resume scene has its own route, because the setup menu changed. The old and new builds must have distinct ROM digests.

For a shorter measurement use the following.

```sh
python3 -B benchmark.py ../engine/F64-bench.z64 ../engine/build-bench/F64-bench.elf pair \
    --rdp-only --pcm --quality --compare baseline/metrics.csv -j 2
```

| Option | Behaviour |
| --- | --- |
| No options or `--rdp-only` | Solo and four-player Enhanced runs, including pause and movement |
| `--players 1` or `--players 4` | Select one member of the pair |
| `--quick` | Stop after stationary windows |
| `--suite` | Run all 15 scripts. Save and cold restart share one test save in sequential emulator sessions. |
| `--pcm` | Capture signed 16-bit stereo at 48 kHz and calculate window statistics |
| `--record` | Use FFmpeg to record video and audio instead of the PCM analysis |
| `--quality` | Compare two fixed captures against the archived Enhanced images |
| `--interval 0` | Only first and last snapshots. Incompatible with image comparisons and release packaging. |
| `--no-effects` | Label a separately built diagnostic. This flag does not change the ROM. |
| `-j 2` | Run two emulator jobs concurrently |

All 32-bit ELF counter symbols named fd_rdp_* are discovered at capture time. The fd_rdp_time_* symbols are also reported in milliseconds. A missing baseline value is left blank. RESULTS.md lists intervals with lower throughput, a worse low, or a longer p95.

Each run.json records both input digests and every controller schedule. The two release manifests must agree exactly on scene names, order, ports, region, memory, save handling, sampling interval, field count and controller events. The historical `-rdp` scene suffix identifies a controller trajectory. Every release scene uses the same Enhanced renderer. After a second capture of the pair with the same inputs and ROM, run `python3 -B stable.py reference pair` to compare the gameplay counters, shared output CRCs and measured rates.

### Ranges

A live run is one sample. A press that lands a field later can change the fight. `python3 -B range.py ROM ELF NEW_FOLDER` repeats the door, solo and both four-player scenes with every input 4 and 2 fields early, on time, and 2 and 4 fields late. Quote its range, and lead with the fixed replay in [tests/console](../tests/console/README.md).

## Read the evidence

| File | Interpretation |
| --- | --- |
| metrics.csv and rdp-comparison.csv | Fourteen matched stationary and movement windows. The lowest rate comes from overlapping 120-field spans. Each row has the exact first and last fields. |
| cadence.csv | Median, nearest-rank p95 and maximum milliseconds between complete game frame submissions pulled from fd_rdp_presents. The field sampling resolution is around 16.7 ms. Multi-arrival fields leave adjacent intervals unresolved and are counted separately. |
| timing.csv and timing-comparison.csv | Unsigned Count register deltas. At 46,875 ticks per ms the derived times include interrupt work. Camera totals overlap their rendering subphases. Candidate-only counters have blank previous values. |
| rdp-work.csv and rdp-counters.csv | Total and per-view wall submissions, texture loads, light and cache counters, and pending joins. Wall coverage applies to recorded opaque wall pixels. |
| motion.csv | Same-field gameplay tick gaps, player-one health, ammunition and kills, and single-player position and heading divergence. Split-screen positions can refer to any camera and are omitted. |
| quality.csv | The 640 × 480 solo image at output 700 and four-player image at output 900. Each is checked against the CRC of the BGRA image logged by the frontend. Fixed masks omit HUD, weapons, margins and crosshairs. The error is an image difference, independent of visual preference. |
| audio.csv | Signed sample peaks, full-scale sample counts and exact stereo silence. Duration is measured from the emulated 48 kHz sample counter. |
| results.txt | Gameplay and compatibility assertions, including commands, shot evidence and PAL startup notes. |
| p2.flash.hex | Reversible text encoding of the disposable 128 KiB test save. The checker validates the first page's checksum and inventory, then compares with cold restart. |
| f64.sym | Passive watcher addresses for the corresponding ROM. The top-level file belongs to 0.10. |

A game frame rate is the change in started view count divided by active players and elapsed emulated seconds. A field boundary may land between players in a single frame. The value describes rendering throughput. Display latency, real hardware performance and performance across every level require different tests.

A moving window must contain changed pixels and a nonzero movement or turning command for every active player. Solo windows additionally require camera displacement. Both builds record four ammunition pools, weapon state and command history in their primary traces. A separate weapons.csv must match the primary non-image telemetry if supplied. All ports must submit attacks. The three multiplayer `-rdp` scripts also require observed ammunition consumption by every port. In a secondary moving script a changed weapon can coincide with a held attack and no visible ammo decrease. The checker prints that exception explicitly, without crediting that port with a confirmed shot.

For video checks, the emulator can invoke adjacent asynchronous video callbacks between field samples. When a target output is missing from a field trace, only an adjacent output with an identical CRC can supply evidence. The two image comparisons additionally require bracketing field observations. The original image is retained unchanged.

The PAL startup check reports the original output-count threshold separately from the functional cadence test, which requires a valid image before the first event and at most one subsequent output of drift. The 4 MiB case verifies no gameplay begins. Inspect the no-pak screenshot for the visible warning.

In the archived 0.10 door run, video output 320 could not be paired with a stored field checksum. The package excludes that optional screenshot from both sides and retains paired output 576 and both 960-field traces. The stationary image comparison uses separate output numbers 700 and 900.
