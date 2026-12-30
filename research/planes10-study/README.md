# Six plane-rendering trials on 0.9

Each trial was built separately from the 0.9 engine, then run in ares v148 on the same four-player FreeDM MAP01 replay. The controlled run uses 32 turning steps followed by 112 combat steps. The summary reports milliseconds for the full split draw and join, the BSP pass and the plane pass. The CPU counter includes preemption and code layout can affect all three. These are isolated tests. Use fresh runs of the integrated build for release claims.

| Trial | Change |
| --- | --- |
| A | Limit unrolling and store merging in the plane translation unit. |
| B | Cache the sine, cosine and distance scale for each first column. Keep each fixed-point rounding step in order. |
| C | Move strip cache handling off the moving-camera path, schedule the first reduced-level lookup earlier and keep step-cache writes separate. |
| D | Add a direct-mapped table of 32 tagged rays to C. Each entry occupies one 16-byte line. Invalidate on generation wrap. |
| E | Pack current camera state into two cache lines and optimize the span routine for code size, starting from D. |
| F | Use 16 tagged rays, a non-inlined span wrapper and signed MULT with the high and low product halves joined at bit 16, starting from D. |

Run `python3 -B verify.py` here with NumPy and Pillow. The verifier reads the archived gameplay samples and indexed digests, checks the expected controls and state, and regenerates the timing table. It prints mean and 95th percentile for each stage. The corresponding experiment.patch applies to the engine in a fresh 0.9 source extraction with `patch -p1`. Use the four-player replay instructions there to capture a new trace. The ROM and ELF hashes identify instrumented builds. The raw indexed stream was compared byte for byte at collection. Only its digest is repeated here.
