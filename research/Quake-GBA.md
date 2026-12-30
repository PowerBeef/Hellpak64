# Quake on Game Boy Advance

**The first experiment worth trying is a directional filter for muzzle lighting.** We can apply the portal demo’s idea of narrowing a field of view to the flash itself. That lets all four cameras reuse the same spatial test. A host probe identified 12,463,393 of 15,762,119 exact barrier tests that could be skipped on the existing stress suite. The saving is 79.1% of these calls. How much time that saves in play depends on how often a flash reaches a wall and how many rays share the preparation.

## What the archive contains

[HendrixString’s project](https://github.com/HendrixString/Quake-Gameboy-Advance/tree/679e988ffb40cf29b46c0f339953afc42b4ef354) contains several distinct demos and converters. I checked both archives against their Git blob identifiers and read the source files inside. The paths and one-based line numbers below refer to those files. The GBA programs were not run. No source or assets from either archive are included.

| Archive | Git blob | File inside the archive | Evidence |
|---|---|---|---|
| [GBA Engines.rar](https://github.com/HendrixString/Quake-Gameboy-Advance/blob/679e988ffb40cf29b46c0f339953afc42b4ef354/GBA%20Engines.rar) | 6b19194bd7127f430d3256b78c33ca827cd0abdd | `GBA Engines/PORTAL/Mode5 - grid3d/includes/main.c` | Lines 398–500 test both portal endpoints against two boundary planes. The next room inherits a narrower wedge when the portal cuts into the current view. |
| Same engine archive | Same | `GBA Engines/Quake 3D BSP Project/Quake BSP + View Frustum/includes/main.c` | Lines 494–530 decode a leaf visibility row with runs of zero bytes and use an all-visible fallback. Lines 654–683 mark faces by bit, and 704–778 reduce leaf flags to ancestor flags before drawing. |
| [Tools.rar](https://github.com/HendrixString/Quake-Gameboy-Advance/blob/679e988ffb40cf29b46c0f339953afc42b4ef354/Tools.rar) | 2ec990b446351ab2ef8a65cb9b33165b863ee5a0 | `Tools/Quake1 BSP Exporter/main.cpp` | Lines 216–257 emit nodes, leaf offsets and face ranges. Lines 275–298 export face indices and the existing visibility stream. This converter relies on precomputed Quake data. |
| Engine archive | As above | `GBA Engines/Renderer + fx/Multi-Texturing/includes/main.c` | Lines 41–45 modulate the main texture with a second sample at half the coordinate frequency. The active loop is at 61–68 and 244. |
| Engine archive | As above | `GBA Engines/Dynamic Lighting/mode 5 - Dynamic Lighting + Attenuation/includes/main.c` | Lines 341–375 use a normal and distance factor per polygon. The C expression on line 352 uses XOR where a square might be expected. The active pixel loop at 28–34 and 66–73 does channel arithmetic. The lookup variant at 49–51 is separate. |

## 1. Reuse a flash’s directional visibility

A flash has a fixed origin for up to five ticks. Nightshift already collects nearby barriers once, in `engine/src/fdfx.c` lines 98–145. Its `transfer` function at lines 159–181 still checks the list for every eligible wall sample.

After collection and compaction, build eight bitsets in barrier order, one for each 45° wedge. A segment can be excluded if both endpoints are strictly outside the same boundary. Every point on the segment then lies outside that half-plane, while the entire ray stays inside. Keep boundary ties, degenerate edges and uncertain cases. At draw time, visit the marked barriers in their original order. Preserve the test for the target wall, exact crossings and the live openings checked by `gate_gain`. Never cache the final gain across changing door heights.

Eight 192-bit masks cost 192 bytes per shooter or 768 bytes for four, excluding any flags. First measure how many rays each shot actually produces. Building every mask for a flash that lights no receivers wastes time. Compare direct scanning, building all wedges and building each wedge only after a second ray enters it. Measure total flash preparation and transfer time together. Keep the original path for sparse requests if it wins.

The diagnostic below constructed 869,487 barrier entries across 35,128 positions. It checked every proposed exclusion against the original exact test and compared 937,571 ray results with the full reference. Zero mismatches. These are synthetic starts and stress positions with static sector heights. A release decision requires live door motion, grates, the dense MAP15 case, simultaneous shooters, pixel comparison and ares timings with sound active.

## 2. Schedule wall batches ahead of the BSP traversal

In Nightshift, a subsector is the smallest region visited by the map tree. The renderer processes its wall segments in order in `engine/vendor/doom/linuxdoom-1.10/r_bsp.c` lines 708–783. The supplied 100 maps contain 301,846 segments across 97,000 subsectors. The median is three per subsector, the 95th percentile is six and the largest is 32. **No individual subsector reaches 64**, the first tested size at which the prepacked RSP classifier beat the hot CPU in `tests/rsp`. Sending one job per leaf would be a poor fit.

Instead, test grouping 128 consecutive segment indices at a time. For each camera subsector, learn which groups to prepare from recent visits or offline traces. Predict one group ahead, let the CPU traverse in the original order and allow an immediate CPU fallback on misses. Keep immutable endpoints shared across eyes and keep every visibility answer private to the camera and frame. An unmarked group remains eligible. The WAD’s sector REJECT data and sampled traces cannot prove that a visible wall may be discarded.

A byte-aligned bitset per source leaf pointing to target leaves would take 19,510,799 bytes across the three games. One bit per 128-segment group reduces the raw rows to 521,970 bytes, with a maximum of 12 bytes for one active row. These figures exclude endpoints, alignment beyond byte boundaries, indices and metadata. First measure how many preclassified segments the CPU actually visits, plus wasted batches and audio stalls. Retain the original angle calculation for all decisions until the existing RSP boundary counterexample and Doom’s quantization are handled. A useful packet predictor can also stage materials if classification proves uneconomical.

## 3. Give glowing materials a second channel

Test a small material mask for two selected luminous wall textures. Average the source’s intended emission over 4 × 4 texels and quantize to four strengths. A 64 × 128 texture then needs 128 bytes. Use the current animated texture and wrap coordinates, sample the mask at the existing wall beam positions and feed only the visible rows into the low-resolution glow pass. Nightshift already records beam geometry in `r_segs.c` lines 399–427 and composites in `engine/src/fdfx.c` lines 270–357. The current beam capture depends on an active muzzle light. Add a separate opt-in capture for tagged materials and check stationary scene replay before enabling this.

Compare slow pans over a bright sign next to an ordinary wall of similar color. Look for false halos, light through doorframes, and changes at animation boundaries. Measure extra wall work, material reads and the cost of the light pass with no gunfire. The GBA demo supplies the idea of a second scale of detail. The emissive mask is a proposed Nightshift experiment.

## Reproduce the host measurements

Run `python3 -B research/quake-probe.py` from the 0.8 source root with the dependencies listed in `tests/grid/README.md`. It modifies only temporary copies of the host adapter and checker. It intentionally evaluates every exact test to verify the skipped work. Elapsed host time would be misleading. The probe also checks that the byte-per-edge representation in `research/wedges.py` gives the same eight decisions. See the follow-up experiments for timings in ares.
