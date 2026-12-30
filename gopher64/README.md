# Hellpak 64 in Gopher64

A second emulator for timing and compatibility. It fills a gap in the ares results: ares finishes every RDP command in no time, so it never shows the CPU waiting for the RDP. Gopher64 charges for each rectangle and each scanline of it.

That is a model too, and nobody has compared it with a console for this game. Use both. A change should not be slower in either.

```sh
bash gopher64/bootstrap.sh
python3 gopher64/suite.py engine/F64-bench.z64 engine/build-bench/F64-bench.elf /tmp/suite
python3 ares/range.py engine/F64-bench.z64 engine/build-bench/F64-bench.elf /tmp/range --emulator gopher64
```

`trace.rs` and `trace.patch` add a passive observer to Gopher64 1.2.8 at the pinned commit. It writes the same `state.csv` as the ares runner, with a checksum of each picture. `bk2.py` turns the ares controller schedules into the input log format that Gopher64 already reads. `play.py` runs one scene with a fresh profile and a virtual display.

Gopher64 is distributed under the GPL, version 3. Its source is downloaded by the bootstrap script and is not part of this package.
