#!/usr/bin/env python3
"""Measure raw 48 kHz stereo s16le from ares, excluding the launcher.

For the FreeDM DM01 quad route use the default start time. For a route
with different timing, pass the start of active gameplay using --start.
Rests in quiet sections also count as zero pairs. This is a regression
indicator for the same active scene, not an automatic underrun detector.
"""
import argparse
import array
import json
import math
import pathlib
import sys

def measure(path, start):
    data = array.array("h")
    if path.stat().st_size % 4:
        raise ValueError("Truncated stereo sample in " + str(path))
    with path.open("rb") as f:
        f.seek(round(start * 48000) * 4)
        data.frombytes(f.read())
    if sys.byteorder != "little":
        data.byteswap()
    if len(data) < 96000:
        raise ValueError("Measure at least one second of gameplay")
    peak = full = zeros = run = longest = gaps = 0
    for i in range(0, len(data), 2):
        l, r = abs(data[i]), abs(data[i+1])
        peak = max(peak, l, r)
        full += (l >= 32767) + (r >= 32767)
        if l == r == 0:
            run += 1
            longest = max(run, longest)
            gaps += (run == 49)
            zeros += 1
        else:
            run = 0
    return dict(file=str(path), start_s=start, duration_s=round(len(data)/96000,4),
                peak=peak, peak_dBFS=round(20*math.log10(peak/32767),3) if peak else None,
                full_scale_samples=full, silent_stereo_pairs=zeros,
                longest_silence_ms=round(longest/48,3), gaps_over_1ms=gaps)

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('pcm', nargs='+', type=pathlib.Path)
    p.add_argument('--start', type=float, default=6.0)
    p.add_argument('--strict', action='store_true', help='Fail on full scale or a gap over 1 ms')
    args = p.parse_args()
    result = [measure(path, args.start) for path in args.pcm]
    print(json.dumps(result, indent=2))
    if args.strict and any(r["full_scale_samples"] or r["gaps_over_1ms"] for r in result):
        raise SystemExit(1)
