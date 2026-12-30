# 0.14 engineering record

0.14 mixes sound in a fifth of the CPU time. The game plays exactly as before, and every picture is the same as in 0.13. No console was available. The [console costs](../tests/console-cost/README.md) make ares charge what memory and the RDP were measured to take on one.

## Results

Milliseconds per picture in the console test, with the game step, drawing and presentation added together.

| | 0.13 | 0.14 | |
| --- | ---: | ---: | ---: |
| Four players, console costs | 31.87 | 30.20 | -5.2% |
| One player, console costs | 18.68 | 16.37 | -12.4% |
| Four players, Gopher64 | 33.59 | 31.60 | -5.9% |
| One player, Gopher64 | 19.54 | 16.81 | -14.0% |
| Four players, ares | 34.41 | 32.63 | -5.2% |
| One player, ares | 18.83 | 16.81 | -10.7% |

Live play with inputs up to four fields early or late, five runs per scene. "Costs" is ares with console costs.

| Pictures per second | Costs 0.13 | Costs 0.14 | ares 0.13 | ares 0.14 | Gopher64 0.13 | Gopher64 0.14 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Four players, main | 36.3–37.1 | 40.3–40.9 | 34.2–34.7 | 39.0–39.3 | 35.7–36.3 | 40.2–40.5 |
| Four players, second | 38.8–39.3 | 40.8–41.1 | 36.5–36.6 | 39.2–39.3 | 38.0–38.4 | 40.3–40.8 |
| One player, main | 51.9–52.9 | 54.9–56.2 | 51.1–54.4 | 54.0–57.0 | 52.3–55.6 | 55.5–57.6 |
| One player, door | 52.5–56.2 | 54.8–58.7 | 49.2–57.9 | 53.7–58.3 | 49.8–58.5 | 54.7–58.6 |

On the 100 maps in ares, four-player pictures take 5% less time and one-player pictures 4% less. Single maps range from 11% less to 0.5% more (E1M3, 0.07 ms).

## Where the time went

Sound is made in blocks of 512 samples, 23 ms. One block took 2.05 ms of CPU time with console costs, 70,500 instructions. That was more than the game step with four players.

The RDK's mixer works in rounds. A round ends whenever something happens to any voice, and after about 70 samples in any case, because every voice is fed through a small buffer. After each round, all voices are looked at, supplied with samples and sent to the RSP again. That made about 7 rounds and 57 commands per block, for 8 voices.

| Per block of 512 samples | 0.13 | 0.14 |
| --- | ---: | ---: |
| CPU time, console costs | 2.05 ms | 0.41 ms |
| Instructions | 70,500 | 7,500 |
| Waiting for memory | 0.72 ms | 0.23 ms |

## The new mixer

`fdmix.c` takes the place of the RDK's `mixer.c` and offers the same calls, so the RDK's MIDI player and synthesizer run on it unchanged.

- **A time for each voice.** A voice is sent to the RSP up to the present just before something about it changes, and at the end of a block. A new note no longer cuts the other voices. A voice to which nothing happens takes a single command per block.
- **The RSP fetches samples itself.** Sound effects are read straight from the cached lump. The RSP turns Doom's unsigned samples into signed ones while it loads them. Instruments are loaded with the song (`fdbank.c`): the program first plays the song to nobody and notes which samples it uses. That takes about 48 ms per song with console costs, before the map is loaded. There are no more buffers to fill while the game runs, and no reads from the cartridge for sound.
- **Samples stay until the RSP is done.** Each block has a number, which the RSP writes back when it has finished. A lump or an instrument is only released once the last block that contains it is through.
- **Commands go out in one piece.** The CPU first works out the whole block and then sends it. The RSP used to hold up drawing for as long as the CPU was mixing. With one player, waiting for the RDP falls from 3.2 to 1.6 ms per picture.
- **Fades in straight lines.** The RSP can only change a volume in a straight line. An exponential fade is cut wherever it falls by another 4.5 dB, which keeps it within 0.3 dB. Below -40 dB the pieces are four times as long.
- **A grid of 8 samples.** Notes start on multiples of 0.36 ms instead of 0.09 ms. The score itself keeps exact time, so nothing drifts.

`rsp_fdmix.S` is based on the mixing program of the RDK, which is in the public domain. A command can now start anywhere in the block. When the sample window runs out in the middle of a group of eight samples, the whole group is done again with its finished samples muted. The original continues in mid-group and may write up to seven samples past the end, which did not matter when all voices ended together.

## Sound

- All 110 songs, 301 minutes with random sound effects, were mixed on a PC by this code and by an exact calculation. The difference is at least 37.9 dB below the sound, and the loudness of any 46 ms agrees within 0.4 dB.
- 6,000 random stretches give the same samples as the RDK's mixing program, bit for bit, in ares and in Gopher64. Moving volumes follow their line more closely than before.
- 70 seconds of E1M1 recorded in ares are as loud as in 0.13 within 0.06 dB, and within 0.08 dB in each of eight bands.
- Two runs of four minutes with random input, one with four players, have no gaps in the sound apart from the rests in the music.

See the [sound tests](../tests/sound/README.md).

## Memory

A song needs 9 to 202 KB for its instruments, 100 KB in the middle. In return, the buffers of the old mixer and most of its code are gone.

Over all 100 maps with their songs, the free memory rises from 257 to 297 KB on average. The smallest amount falls from 211 to 175 KB (Phase 2 MAP30). No song misses an instrument. If memory ever ran short, single instruments would stay silent and the debug log would say so.

## Tests

- All 1,152 pictures and game states of the console test agree with 0.13, in ares and in Gopher64. So do the 4,800 game states of the 100 maps.
- The [sound tests](../tests/sound/README.md) are new: `check.py` for the mixer and every song, `rsp/` for the RSP program.
- The campaign checks pass (death, checkpoints, map change, resume, options), and so do the compatibility scenes with 1 to 4 players, PAL, a missing pad and no Expansion Pak.
- `-DFD_CHECK_FLOORS` found no difference in 14.7 million pixels.
- Functions and variables have new positions in the CPU's caches (`engine/layout`), because the old ones were chosen for the old mixer.
- `sdk/patches` is gone. It only changed the RDK's mixer, which is no longer part of the cartridge.

## Still open

- No figure here comes from a console. `F64-test.z64` shows its timings and its picture checks on screen.
- Some pictures still miss the refresh that they were drawn for: 12 to 21% with four players (17 to 27% in 0.13) and 6 to 9% with one (11 to 16%).
- With one player, the game step takes 4.5 of 16.4 ms with console costs. Drawing takes 9.9 ms. Sprites on the RDP are the next candidate there.
- The inherited 512-entry intersection array in `p_maputl.c` still has no bound.
