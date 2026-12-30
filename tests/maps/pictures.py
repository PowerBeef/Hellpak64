#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Compare optional first-direction RGB captures with the archived fingerprints."""
import csv
from pathlib import Path
import sys
import zlib
import struct

from compare import require, parse, verify_png

HERE = Path(__file__).resolve().parent


def load(png):
    raw = png.read_bytes()
    data = raw.index(b"IDAT")
    n, = struct.unpack_from(">I",raw,data-4)
    pixels = zlib.decompress(raw[data+4:data+4+n])
    require(len(pixels) == 240*961 and not any(pixels[::961]), png.name)
    return b"".join(pixels[i+1:i+961] for i in range(0,len(pixels),961))


def compare_frames(a, b):
    # Track a high-change 80 by 48 area to make a review crop easy to find.
    total = changed = peak = hi = 0
    blocks = [[0]*40 for _ in range(30)]
    for i in range(0, len(a), 3):
        if a[i:i+3] == b[i:i+3]:
            continue
        dr = abs(a[i]-b[i])
        dg = abs(a[i+1]-b[i+1])
        db = abs(a[i+2]-b[i+2])
        y, x = divmod(i//3, 320)
        different = dr+dg+db
        changed += 1
        total += different
        peak = max(peak,dr,dg,db)
        blocks[y//8][x//8] += different
        hi += max(dr,dg,db) >= 16
    best,x0,y0 = -1,0,0
    for y in range(25):
        for x in range(31):
            err = sum(sum(row[x:x+10]) for row in blocks[y:y+6])
            if err > best:
                best,x0,y0 = err,x*8,y*8
    return dict(changed_pixels=changed, pixels_with_channel_diff_ge_16=hi,
                mean_abs_channel=round(total/len(a),5), max_abs_channel=peak,
                crop_x=x0,crop_y=y0,crop_width=80,crop_height=48, crop_mae=round(best/(80*48*3),5))


def verify_table(home):
    a,b = [parse(home/"traces"/(tag+".log")) for tag in ("control","candidate")]
    with (home/"pictures.csv").open(newline="") as handle:
        rows = list(csv.DictReader(handle))
    require(len(rows) == 100, "Missing start-image rows")
    names = {r["name"]: r for r in rows}
    for x, y in zip(a[:400:4], b[:400:4]):
        phase = x["phase"]
        name = (f"P1-E{x['episode']}M{x['level']}" if phase == 0 else
                ("P2" if phase == 1 else "DM") + f"-MAP{x['level']:02}")
        r = names[name]
        n = int(r["changed_pixels"])
        require(0 <= int(r["pixels_with_channel_diff_ge_16"]) <= n <= 76800, name)
        require(bool(n) == (x["vi"] != y["vi"]), f"Inconsistent video change on {name}")
        require(0 <= float(r["mean_abs_channel"]) <= float(r["crop_mae"]) <= int(r["max_abs_channel"]) <= 255, name)
        require(int(r["crop_x"]) in range(0,241,8) and int(r["crop_y"]) in range(0,193,8), name)
        require(int(r["crop_width"]) == 80 and int(r["crop_height"]) == 48, name)
    print("Checked all 100 start-image table entries against the video traces.")


def main():
    if len(sys.argv) != 4:
        raise SystemExit("Usage: pictures.py CONTROL_MAPSHOTS FILTERED_MAPSHOTS OUT.csv")
    a,b,out=map(Path,sys.argv[1:])
    for folder,tag in [(a,"control"),(b,"candidate")]:
        verify_png(folder,parse(HERE/"traces"/(tag+".log")))
    rows = [dict(name=png.stem, **compare_frames(load(png), load(b/png.name))) for png in sorted(a.glob("*.png"))]
    with out.open("w",newline="")as handle:
        writer=csv.DictWriter(handle,fieldnames=rows[0],lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    print(f"{sum(1 for r in rows if r['changed_pixels'])} starts have different video pixels.")
    print(f"{sum(r['changed_pixels'] for r in rows):,} of 7,680,000 pixels have any change in at least one channel.")


if __name__ == "__main__":
    main()
