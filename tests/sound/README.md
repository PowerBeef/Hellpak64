# Sound

0.14 has a mixer of its own (`engine/src/fdmix.c`, `rsp_fdmix.S`). These tests compare it with an exact calculation, with the RDK's mixer and with 0.13.

## Every song on a PC

```sh
python3 tests/sound/check.py /path/to/rdk/sources     # sdk/rdk after the first build
```

`host.c` runs the game's mixer, the RDK's MIDI player and synthesizer and a model of the RSP program on a PC. It plays all 110 songs once through and five seconds into the repeat, 301 minutes in all, with random sound effects on top. `ideal.c` plays the same thing one sample at a time in double precision, without blocks, straight lines or integers.

The difference is at least 37.9 dB below the sound in every song. Over any 46 ms the loudness agrees within 0.4 dB. The model stops if a voice reads outside its sample, if stretches overlap or if an instrument is missing. Results are in `0.14.csv`. Without the sources of the RDK, the script checks those.

## The RSP program

```sh
source sdk/env.sh
make -C tests/sound/rsp
python3 tests/sound/rsp/run.py ares /tmp/rsp-ares
python3 tests/sound/rsp/run.py gopher64 /tmp/rsp-gopher64
```

This small cartridge image sends 6,000 random stretches to the RDK's mixing program and to the game's. With a steady volume, every sample is the same, bit for bit. Nothing is written outside a stretch. With a moving volume, the game's program is never more than 1 of 32,768 levels from the straight line, the RDK's up to 25. ares and Gopher64 give the same samples. `rsp/ares.txt` and `rsp/gopher64.txt` hold the output.

## Against 0.13

`recordings.py OLD.s16 NEW.s16` aligns two recordings of the same music from ares (`PCM=` in `ares/play.sh`) and compares them by frequency. For 70 seconds of E1M1, the overall loudness differs by 0.06 dB, and no band by more than 0.08 dB. The samples themselves differ, because notes start on a grid of 0.36 ms instead of 0.09 ms, and that shifts tones against each other.
