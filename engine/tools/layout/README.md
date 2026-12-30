# Cache placement

The VR4300 has a direct-mapped instruction cache (16 KiB) and data cache (8 KiB). Two busy functions or arrays that share a position evict each other every time. Up to 0.10.1 the linker script placed about 40 functions by hand. Now `engine/layout/*.ld` holds a position for about 190 functions and 100 groups of variables, chosen by simulating both caches on recorded pictures.

`code.txt` and `data.txt` are the chosen positions, counted in cache lines. The rest is only needed to choose again, for example after a large change to the renderer. Small edits do not require it: each entry is aligned to its own position, so nothing after an edited function moves.

```sh
# 1. An ares that records memory accesses. Apply ares-trace.patch to the ares
#    sources in ares/ares, then rebuild the runner there.
# 2. Record the console test and fights (tests/fights). Every 29th picture is
#    written to trace.bin.
make -C engine TEST=1 N64_EXTRA_CFLAGS=-DFD_FIGHTS=2
sym() { mips64-elf-nm engine/build-test/F64-test.elf | awk -v s=$1 '$3==s{print $1;exit}'; }
ROM=engine/F64-test.z64 SERIAL=1 PROF=prof.bin PROF_TRACE=trace.bin \
  PROF_START=$(sym P_Ticker) PROF_STOP=$(sym test_picture) ares/runner engine/F64-test.z64 out 9000 0
# 3. Choose the positions. The longer, the better: 0.20 took forty minutes.
cd engine/tools/layout
gcc -O3 -march=native -o code code.c -lm && gcc -O3 -march=native -o data data.c -lm
python3 sections.py ../../build-test/F64-test.map > functions.txt
python3 variables.py ../../build-test/F64-test.map trace.bin variables
EVERY=1 PAGES=9 LAM=60 ./code trace.bin functions.txt 2400 1 code.txt
EVERY=1 LAM=30 NOSTACK=1 ./data trace.bin variables 2400 1 data.txt
# 4. Write the linker includes and check a build.
python3 layout.py functions.txt code.txt variables.json data.txt ../../layout ../../build-test/F64-test.map
```

`layout.py` needs NumPy and SciPy. It fills the gaps between positions with functions and variables that are rarely used.

The memory traces come from the eight scenes of the console test and twelve fights. Check a new placement on other maps too. The gain of the first one was just as large on eight maps that it never saw. See `research/Release-011.md`.
