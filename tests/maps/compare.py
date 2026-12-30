#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify two independent ParaLLEl N64 map traces and emit a comparison."""
from pathlib import Path
import csv
import json
import re
import sys
import struct
import zlib

HERE = Path(__file__).resolve().parent
FIELDS = ("seq event phase episode level tick pads pose windows samples views shots hits "
          "opening other blocked overflow positives neighbor invalid image_repeat window_repeat "
          "moved live zone fuzz ci8 vi").split()
FAIL = "neighbor invalid image_repeat window_repeat".split()
LIGHT = "shots hits opening other blocked overflow positives live".split()
SUM = "views samples shots hits opening other blocked overflow positives moved".split() + FAIL


def require(ok, detail):
    if not ok:
        raise ValueError(detail)


def parse(path):
    text = path.read_text()
    require("system RAM 8388608" in text, f"{path} needs 8 MiB emulation")
    require("done,200" in text, f"{path} incomplete")
    rows = []
    for line in text.splitlines():
        if not line.startswith("view,"):
            continue
        cols = line.split(",")[1:]
        require(len(cols) == len(FIELDS), line)
        require(all(re.fullmatch("[a-f0-9]{8}", c) for c in cols[-2:]), line)
        r = dict(zip(FIELDS, [int(v) for v in cols[:-2]] + cols[-2:]))
        rows.append(r)
    require(len(rows) == 500, f"{path} found {len(rows)} of 500 canvases")
    for j, r in enumerate(rows):
        moving = j >= 400
        n, direction = (j - 400, 0) if moving else divmod(j, 4)
        phase = 0 if n < 36 else 1 if n < 68 else 2
        episode = 1+n//9 if not phase else 1
        level = 1+n%9 if not phase else n-35 if phase == 1 else n-67
        pads = 4 if phase == 2 else 1
        expected = [n+100*moving, 10+direction, phase, episode, level,
                    19 if moving else direction+1, pads]
        require([r[k] for k in FIELDS[:7]] == expected, f"{path} row {j} expected {expected}, got {r}")
        require(r["views"] == r["shots"] == pads and r["zone"] > 0, r)
        require(r["moved"] <= moving*pads, r)
        require(r["live"].bit_count()+r["overflow"] == pads, r)
        require(r["other"] <= r["hits"] and r["opening"] <= r["hits"], r)
        require(pads == 4 or not r["other"], r)
        require(not any(r[k] for k in FAIL), f"{path} in-ROM invariant failed at {r}")
    return rows


def aggregate(old, new):
    checks = {"ci8": ["ci8"], "vi": ["vi"], "pose": ["pose", "moved"],
              "windows": ["windows", "samples"], "lighting": LIGHT, "fuzz": ["fuzz"]}
    return {
        "canvases": len(new),
        "matches": {name: sum(all(a[k] == b[k] for k in group) for a, b in zip(old, new))
                    for name, group in checks.items()},
        "reference_min_free_or_purgeable": min(r["zone"] for r in old),
        "candidate_min_free_or_purgeable": min(r["zone"] for r in new),
        "candidate_maps_with_positive_spill": len({r["seq"] for r in new if r["positives"]}),
        "reference": {k: sum(r[k] for r in old) for k in SUM},
        "candidate": {k: sum(r[k] for r in new) for k in SUM}
    }


def verify_png(folder, rows):
    # The headless runner writes one RGB IDAT chunk with zero row filters.
    require(len(list(folder.glob("*.png"))) == 100, "Expected 100 starting frames")
    for r in rows[:400:4]:
        phase, ep, level = (r[k] for k in ("phase", "episode", "level"))
        name = (f"P1-E{ep}M{level}" if phase == 0 else
                ("P2" if phase == 1 else "DM") + f"-MAP{level:02}")
        png = (folder / (name + ".png")).read_bytes()
        require(png.startswith(bytes.fromhex("89504e470d0a1a0a")), name)
        require(struct.unpack_from(">II", png, 16) == (320, 240), name)
        pos = png.index(b"IDAT")
        length, = struct.unpack_from(">I", png, pos-4)
        pixels = zlib.decompress(png[pos+4:pos+4+length])
        require(len(pixels) == 240*961 and not any(pixels[::961]), name)
        require(zlib.crc32(pixels) == int(r["vi"], 16), name)
    print("Verified all 100 first-direction PNGs against the VI trace.")


def main():
    different_detail = sys.argv[-1:] == ["--different-detail"]
    if different_detail:
        sys.argv.pop()
    if len(sys.argv) == 1:
        different_detail = different_detail or (HERE/"control").is_dir()
        a, b, output = HERE/"traces/reference.log", HERE/"traces/candidate.log", HERE
    elif len(sys.argv) == 4:
        a, b, output = map(Path, sys.argv[1:])
    else:
        raise SystemExit("Usage: compare.py [REFERENCE_LOG CANDIDATE_LOG NEW_OUTPUT_FOLDER]")
    old, new = parse(a), parse(b)
    summary = {"starts": aggregate(old[:400], new[:400]), "motion": aggregate(old[400:], new[400:])}
    if (output / "mapshots").is_dir():
        verify_png(output / "mapshots", new)
    require(sum(r["moved"] for r in new) == 196, "A camera did not translate during the motion probe")
    require(all(sum(r[k] for r in new) for k in ("hits", "other", "opening", "positives")), "Missing lighting exercise")
    output.mkdir(exist_ok=True, parents=True)
    count = 0
    with (output / "canvases.csv").open("w", newline="") as f:
        csvout = csv.writer(f, lineterminator="\n")
        csvout.writerow(["game", "map", "test", "differences", "old_ci8", "old_vi",
                         "old_zone"] + FIELDS)
        for x, y in zip(old, new):
            phase, ep, m = (y[k] for k in ("phase", "episode", "level"))
            name = f"MAP{m:02}" if phase else f"E{ep}M{m}"
            case = "motion" if y["seq"] >= 100 else str((y["event"]-10)*90)
            changed = [k for k in FIELDS if k != "zone" and x[k] != y[k]]
            count += int(bool(changed))
            csvout.writerow([("P1", "P2", "DM")[phase], name, case, " ".join(changed),
                             x["ci8"], x["vi"], x["zone"]] + list(y.values()))
    summary["different_canvases_or_telemetry"] = count
    report = json.dumps(summary, indent=2)
    (output / "summary.json").write_text(report+"\n")
    print(report)
    if count and not different_detail:
        raise SystemExit(f"{count} different observations. Inspect canvases.csv.")


if __name__ == "__main__":
    main()
