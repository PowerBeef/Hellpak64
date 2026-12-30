# Four-camera wall traversal trials

Each experiment applies one patch to a clean 0.9 engine. The instrumented ares v148 test renders the same four FreeDM MAP01 cameras at each of 144 game steps. Timing data uses only steps 33–144. The split timer measures the combined draw and wait. Its BSP subset includes wall clipping, projection and opaque drawing. All indexed streams were hashed on capture. Verify the stored hash values, state traces, nearest-rank p95 and count deltas with `python3 -B verify.py`. Each row in summary.csv describes one capture and minor differences may come from memory layout.

| Trial | Intervention |
| --- | --- |
| baseline | 0.9 visplay capture |
| counts1 | Count leaf visits and types of wall work. Exclude instrumented timings from release claims |
| st1 | Group the wall raster state and move transient world heights into locals |
| b1 | Signed 16-bit angular projection table, packed box selection and early exit from fully obscured leaves when projection recording is inactive |
| c1 | Inline very small clip copies and bypass width-two scale division |
| d1 | Keep exhausted stepping accumulators local at the end of a wall range |
| cd1 | Combine short clip copies, width-two division bypass and local end-of-range accumulators |

The work table pairs baseline frame time with separate counts from the same step in counts1. Lines counts visited segments, Segments counts those reaching classification and Ranges counts actual wall intervals after clipping. Short counts ranges one or two rays wide. Point and Points count vertex and box-corner bearing misses respectively. Open, Solid and Split count untextured transitions, single-tier walls and two-sided opaque ranges. Flat, Single, Texture and Mask count rays for those categories and masked surfaces. Axis counts segments with an axis-light adjustment. Closed counts visits after screen coverage is complete. Trivial counts same-sector edges without middle texture.

The six longest baseline draws visited 621–777 segments and processed 226–256 wall ranges each. Across the entire fight, 6,874 out of 19,090 wall ranges spanned at most two rays. Inline short clipping improved the slow tail slightly while increasing the average. Grouped state and the compact projection experiment increased the overall p95. Use the total split time when evaluating these results.

For a fresh capture apply the desired trial.patch from an untouched 0.9 engine root with `patch -p1`, then use the 0.9 tests/replay recording steps. The b1 projection comparison accepts the original and modified engine paths. It checks a wide table against a signed halfword table across 319 viewport widths.

The c1 and cd1 patches use the same clip helper. Run `python3 -B c1/verify_clip.py /path/to/patched/engine` with a host compiler and address and undefined-behavior sanitizer support. It exercises 410,880 copies over every width and start with eight destination alignments. The stepped scales are compared at widths two through 320. Guard regions cover writes immediately before or after the valid copy.
