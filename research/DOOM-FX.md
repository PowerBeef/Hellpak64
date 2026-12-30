# DOOM-FX · Group wall work by BSP subtree

**Start with a counter in the existing renderer.** Before writing more RSP assembly, count how many segments the CPU actually visits in a group of nearby BSP leaves. None of the 97,000 individual leaves in this cartridge is large enough to reach the 64-segment break-even point observed in the standalone packed test. A group of leaves can be large enough. Visibility determines whether it contains enough useful work.

I studied [Randal Linden’s Super FX source at 90af5149](https://github.com/RandalLinden/DOOM-FX/tree/90af514994d6434b7ba6e74ca9109dad81639a28/source) and measured the supplied Nightshift assets. These are independent design experiments for the next version. No external code or assets enter the cartridge. I did not run the SNES code.

## 1 · Give the RSP ranges instead of individual rooms

DOOM-FX [builds a list of areas and their segments](https://github.com/RandalLinden/DOOM-FX/blob/90af514994d6434b7ba6e74ca9109dad81639a28/source/rlbsp.a#L137-L197) as a separate operation. It [checks whether vertices already have transformed coordinates](https://github.com/RandalLinden/DOOM-FX/blob/90af514994d6434b7ba6e74ca9109dad81639a28/source/rlsegs2.a#L132-L207), [marks rejected segments in place](https://github.com/RandalLinden/DOOM-FX/blob/90af514994d6434b7ba6e74ca9109dad81639a28/source/rlsegs2.a#L379-L422) and [then tests facing](https://github.com/RandalLinden/DOOM-FX/blob/90af514994d6434b7ba6e74ca9109dad81639a28/source/rlsegs3.a#L122-L191). A later pass [resolves horizontal coverage](https://github.com/RandalLinden/DOOM-FX/blob/90af514994d6434b7ba6e74ca9109dad81639a28/source/rlsegs4.a#L291-L407). These phases let independent math run separately from decisions that depend on which walls are in front.

Nightshift 0.8 interleaves those tasks. See [R_RenderBSPNode](../engine/vendor/doom/linuxdoom-1.10/r_bsp.c#L748-L782) and [R_AddLine](../engine/vendor/doom/linuxdoom-1.10/r_bsp.c#L457-L526). It can skip an entire rear branch after drawing the front. Flattening the whole tree would throw away that advantage. Instead, precompute a second layout for integer endpoints, while the CPU keeps the same traversal and all final visibility decisions.

### What fits

I parsed SEGS, SSECTORS and NODES in all three original WADs. Starting at each root, recursively split nodes above the chosen cap. Keep each remaining subtree containing at least 64 segments. All selected subtrees occupy contiguous ranges in the original segment array. The probe verifies that disjoint child ranges tile each chosen range without gaps. This property allows direct indexing by segment number even when the CPU visits the second child first.

| Grouping | Eligible groups | Segments in groups | Share of all 301,846 | Peak extra endpoint bytes for one map |
|---|---:|---:|---:|---:|
| One subsector per group | 0 | 0 | 0% | 0 if skipped |
| Subtrees of 64–128 | 2,510 | 237,569 | 78.71% | 74,240 on Phase 2 MAP12 |
| Subtrees of 64–256 | 1,759 | 286,573 | 94.94% | 87,488 on Phase 2 MAP28 |

The largest single subsector has 32 segments, on Phase 1 E3M7. Four signed 16-bit coordinates cost eight bytes per segment. On Phase 2 MAP28, packing the entire map with no padding would cost 90,640 bytes. Padding every individual leaf to eight lanes would cost 253,184 bytes. The table pads only qualifying groups to eight lanes and excludes descriptors, output masks, cache maintenance, code and alignment between groups. **94.94% is static addressability.** It says nothing about the fraction tested in a frame.

The [0.8 RSP experiment](../tests/rsp/README.md) measured 3,533 Count ticks for 256 prepacked segments versus 9,447 for the repeated CPU classifier. Repacking per request cost 11,778 including the RSP. Even the winning case saves only about 0.126 ms for that standalone comparison. Its CPU classifier differs from the actual Doom path. The [synchronized replay](../tests/replay/timing.csv) measured 25.935 ms inside the BSP timer for all four cameras in combat. That includes wall generation and other work beyond endpoint tests.

### First test on the port

1. Attach a group ID to the selected subtree root at level load. Count visits, unique requested lanes and the first and last CPU demand for each group per eye. Also count how many vertex angle lookups already hit the cache. Log useful lanes divided by padded lanes. Test 128 and 256 caps separately on the 144-tick replay and the Phase 1 route.
2. For groups with enough demand, prepare endpoints once at load, starting with FreeDM MAP01. Issue a mask request on entry. Keep the original CPU path if its result is late. Mark the group, eye, camera generation and level generation on every result. Reuse immutable endpoints across players, never their masks. Time queueing, DMA, audio contention, scratch use and total frame completion.
3. Run the RSP as an observer first. It must never reject a line the renderer would use. [The counterexample in the probe](../tests/rsp/results/boundary.json) exposes a plane-rounding error. The SNES [box sightline tests](https://github.com/RandalLinden/DOOM-FX/blob/90af514994d6434b7ba6e74ca9109dad81639a28/source/rlbsp.a#L405-L657) suggest a cheaper CPU alternative for the failed cases. For an octant, derive angular bounds from [Nightshift’s actual slope table and octant biases](../engine/vendor/doom/linuxdoom-1.10/r_main.c#L294-L318). Reject only when both bounds prove the span is ordered and outside the actual viewport. Keep the exact CPU path for ties, wraparound, a camera inside a box, and spans of 180° or more.
4. Require unchanged indexed pixels, masks, HUD and game-state checks for speed-only changes. Use the full 3,700-view tests and the synchronized replay, plus targeted near-plane, door and diagonal cases. Disable the idea if median draw time or slow-frame pacing regresses across repeated release runs. Profile actual hardware separately.

## 2 · Restrict sprite clipping to nearby screen columns

DOOM-FX [divides a view into three horizontal ranges of x coordinates](https://github.com/RandalLinden/DOOM-FX/blob/90af514994d6434b7ba6e74ca9109dad81639a28/source/rlbuild.a#L24-L67), [clips its existing segment list to each range](https://github.com/RandalLinden/DOOM-FX/blob/90af514994d6434b7ba6e74ca9109dad81639a28/source/rltrace.a#L42-L153) and [tests overlapping walls while clipping objects](https://github.com/RandalLinden/DOOM-FX/blob/90af514994d6434b7ba6e74ca9109dad81639a28/source/rltraceo.a#L554-L701).

[Our sprite pass](../engine/vendor/doom/linuxdoom-1.10/r_things.c#L935-L1050) walks the draw segments backwards for each sprite. Try an index of ten horizontal bins, each holding a bit per draw segment. With [640 slots](../engine/vendor/doom/linuxdoom-1.10/r_defs.h#L55) that is **800 bytes** plus an optional 80-byte scratch mask, reused between cameras. Set bits only for silhouettes and masked surfaces. OR bins touched by the sprite, visit set bits in descending order, and retain the existing exact overlap, depth, silhouette and masked drawing tests. Rebuild after a cached scene restores its segments. Use the original loop for sparse scenes or wide sprites when building and combining masks costs more.

This preserves fences, partial cover, translucent ordering and edge detail. The entire masked timer averages 3.968 ms during the matching combat window, so its avoidable scan cost is only a fraction of that. Instrument draw-segment visits per sprite before committing to the extra writes.

## 3 · Test texture equality before adding a new codec

The DOOM-FX authoring tool [encodes runs](https://github.com/RandalLinden/DOOM-FX/blob/90af514994d6434b7ba6e74ca9109dad81639a28/source/mkwall2.asm#L815-L953), [searches existing bank bytes for complete strips or overlapping tails](https://github.com/RandalLinden/DOOM-FX/blob/90af514994d6434b7ba6e74ca9109dad81639a28/source/mkwall2.asm#L964-L1117), and the [drawer interprets runs](https://github.com/RandalLinden/DOOM-FX/blob/90af514994d6434b7ba6e74ca9109dad81639a28/source/rldraww.a#L155-L190). Nightshift already shares matching full resources in FDP1 and uses [16-column pages](../engine/src/fdwall.c#L78-L140). A smaller experiment is to use identical-column metadata while drawing.

Using the same 128-byte first-post normalization as the opaque wall path, I found **8,290 identical pairs among 227,226 neighboring direct-column pairs** (3.65%) within one texture and page. This counts logical texture entries across the three mounts, including shared art, and excludes composites, pairs crossing a page and wraparound. Frame frequency is unknown. Start by counting actual different-U pairs with identical normalized bytes. Only if frequent, experiment with an offline equality mask per selected page so [the existing two-pixel rectangle path](../engine/src/fdwall.c#L202-L249) can serve both rays. Require identical mapping, light and vertical phase. Keep masks, sprites and composites untouched. Check total commands, page loads, CPU cost and pixel identity. A new RLE decoder looks lower priority because the RDP consumes directly addressable texels.

## Reproduce the offline measurements

From the extracted source root, run `python3 -B research/fx-probe.py` with NumPy and liblz4 available. The probe validates the supplied WAD sizes and CRCs, checks BSP grouping and derives column bytes from the packaged FDP1 game bank. It writes only the report to standard output. The subtree grouping, sprite bit index and two-column alias test are proposed Nightshift adaptations. The ROM contains none of these changes.

