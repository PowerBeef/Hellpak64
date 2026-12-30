#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Read consecutive stationary-view traces and verify all four image layers."""
from pathlib import Path
import csv
import zlib
import json
import re
import sys

HERE = Path(__file__).resolve().parent
FIELDS = ("seq event phase episode level tick pads pose windows samples masked_calls shots hits "
          "opening other blocked overflow positives neighbor invalid reused_mask full reserved live zone "
          "fuzz reused saved rejected changed world delta ci8 vi").split()
CACHE = "reused saved rejected full".split()
LIGHT = "shots live hits opening other blocked overflow positives".split()
SUM = "masked_calls samples shots hits opening other blocked overflow positives neighbor invalid changed".split()
LAYERS = ["world", "delta", "ci8", "vi"]


def require(ok, detail):
    if not ok:
        raise ValueError(detail)


def band_values(r):
    # 0.6 leaves the entire probe word at zero.
    word = r["reserved"]
    guarded = r["tick"] == 10 and (word >> 8) == 1
    return {"external_redraw": int(guarded), "tracked_mask": word & 15, "bad_mask": (word >> 4) & 15,
            "restored_bytes": 0 if guarded else ((word >> 8) & 4095)*16,
            "unchanged_bytes": ((word >> 20) & 4095)*16}


def check_bands(r):
    b = band_values(r)
    require(not b["bad_mask"], f"Dirty band missed foreground bytes or crosshair at {r}")
    require(b["tracked_mask"] < (1 << r["pads"]), f"Invalid band owner at {r}")
    require(b["tracked_mask"].bit_count() == r["saved"] + r["reused"], f"Untracked world at {r}")
    require((b["tracked_mask"] & r["reused_mask"]) == r["reused_mask"], f"Untracked hit at {r}")
    require(bool(b["external_redraw"]) == (r["tick"] == 10), f"External redraw marker at {r}")
    amount = (320*168 if r["pads"] == 1 else 160*88)*r["reused"]
    require(b["restored_bytes"] + b["unchanged_bytes"] == (0 if b["external_redraw"] else amount), f"Band byte total at {r}")


def parse(path):
    text = path.read_text()
    require("system RAM 8388608" in text and "done,100" in text, f"Incomplete trace {path}")
    rows = []
    for line in text.splitlines():
        if not line.startswith("scene,"):
            continue
        cols = line.split(",")[1:]
        require(len(cols) == len(FIELDS), line)
        require(all(re.fullmatch("[a-f0-9]{8}", c) for c in cols[-4:]), line)
        r = dict(zip(FIELDS, [int(v) for v in cols[:-4]] + cols[-4:]))
        n, step = divmod(len(rows), 10)
        phase = 0 if n < 36 else 1 if n < 68 else 2
        episode = 1+n//9 if not phase else 1
        level = 1+n%9 if not phase else n-35 if phase == 1 else n-67
        pads = 4 if phase == 2 else 1
        t = step+1
        expected = [n, 20+step, phase, episode, level, t, pads]
        require([r[k] for k in FIELDS[:7]] == expected, f"{path} expected {expected}, got {r}")
        require(r["masked_calls"] == pads and r["zone"] > 0, r)
        require(r["shots"] == (pads if t == 5 else 0), r)
        require(r["live"] == ((1 << pads)-1 if 5 <= t <= 9 else 0), r)
        require(r["reused"] == r["reused_mask"].bit_count() <= pads, r)
        require(r["reused"]+r["saved"]+r["full"] <= pads, r)
        require(r["other"] <= r["hits"] and r["opening"] <= r["hits"], r)
        require(pads == 4 or not r["other"], r)
        require(not any(r[k] for k in ("neighbor", "invalid", "overflow")), r)
        if step:
            require(r["pose"] == rows[-1]["pose"], f"Pose changed at {r}")
        rows.append(r)
    require(len(rows) == 1000, f"{path} found {len(rows)} of 1000 stationary canvases")
    if any(r["reserved"] for r in rows):
        for r in rows:
            check_bands(r)
    return rows


def aggregate_crc(rows):
    # Append a fixed-length frame using Python's zlib alone. Advancing
    # the previous CRC over zero bytes gives the contribution of the old
    # stream. Remove the zero-frame CRC and insert the measured frame CRC.
    result = {}
    for layer in LAYERS:
        crc = 0
        blank = bytes(240*961 if layer == "vi" else 64000)
        zero = zlib.crc32(blank)
        for row in rows:
            crc = zlib.crc32(blank, crc) ^ zero ^ int(row[layer], 16)
        result[layer] = f"{crc:08x}"
    return result


def stats(rows):
    return {
        "counts": {k: sum(r[k] for r in rows) for k in CACHE + SUM},
        "bands": {
            "external_redraw_views": sum(r["pads"] for r in rows if band_values(r)["external_redraw"]),
            "external_redraw_hits": sum(r["reused"] for r in rows if band_values(r)["external_redraw"]),
            "tracked_views": sum(band_values(r)["tracked_mask"].bit_count() for r in rows),
            "flagged_views": sum(band_values(r)["bad_mask"].bit_count() for r in rows),
            "restored_bytes": sum(band_values(r)["restored_bytes"] for r in rows),
            "unchanged_bytes": sum(band_values(r)["unchanged_bytes"] for r in rows),
        },
        "min_free_or_purgeable": min(r["zone"] for r in rows),
        "maps_with_reuse": len({r["seq"] for r in rows if r["reused"]}),
        "views_reused_with_flash": sum(r["reused"] for r in rows if r["live"]),
        "views_reused_four_player": sum(r["reused"] for r in rows if r["pads"] == 4),
        "views_reused_by_tick": [sum(r["reused"] for r in rows[i::10]) for i in range(10)],
        "frames_with_masked_changes": sum(r["changed"] > 0 for r in rows),
        "maps_with_world_change_on_tick_7": sum(a["world"] != b["world"]
                                                   for a, b in zip(rows[5::10], rows[6::10])),
        "crc32": aggregate_crc(rows)
    }


def main():
    different_detail = sys.argv[-1:] == ["--different-detail"]
    if different_detail:
        sys.argv.pop()
    if len(sys.argv) == 1:
        different_detail = different_detail or (HERE/"control").is_dir()
        a, b, out = HERE/"traces/reference.scene", HERE/"traces/candidate.scene", HERE
    elif len(sys.argv) == 4:
        a, b, out = map(Path, sys.argv[1:])
    else:
        raise SystemExit("Usage: scenes.py [REFERENCE_LOG CANDIDATE_LOG NEW_OUTPUT_FOLDER]")
    old, new = parse(a), parse(b)
    out.mkdir(exist_ok=True, parents=True)
    checks = {layer: [layer] for layer in LAYERS}
    checks.update(pose=["pose"], windows=["windows", "samples"], lighting=LIGHT, fuzz=["fuzz"])
    summary = {"maps": 100, "canvases": 1000,
               "matches": {name: sum(all(a[k] == b[k] for k in group) for a, b in zip(old, new))
                           for name, group in checks.items()},
               "reference": stats(old), "candidate": stats(new)}
    count = stale = 0
    with (out / "stationary.csv").open("w", newline="") as f:
        wr = csv.writer(f, lineterminator="\n")
        wr.writerow(["game", "map", "differences"] + ["old_"+k for k in LAYERS] + FIELDS + list(band_values(new[0])))
        for x, y in zip(old, new):
            phase, ep, m = (y[k] for k in ("phase", "episode", "level"))
            name = f"MAP{m:02}" if phase else f"E{ep}M{m}"
            changed = [k for k in FIELDS if k not in CACHE + ["reused_mask", "zone", "reserved"] and x[k] != y[k]]
            count += bool(changed)
            stale += bool(changed and y["reused"])
            wr.writerow([("P1", "P2", "DM")[phase], name, " ".join(changed)] +
                        [x[k] for k in LAYERS] + list(y.values()) + list(band_values(y).values()))
    summary["different_canvases_or_telemetry"] = count
    summary["different_canvases_with_reuse"] = stale
    report = json.dumps(summary, indent=2)
    (out / "stationary.json").write_text(report+"\n")
    print(report)
    require(summary["candidate"]["maps_with_world_change_on_tick_7"] == 100,
            "The lighting mutation must change the opaque image on all 100 maps")
    if len(sys.argv) == 1:
        require(summary["candidate"]["bands"]["tracked_views"] > 0, "Archived logs must include band observations")
        require(summary["candidate"]["views_reused_with_flash"] > 0 and
                summary["candidate"]["views_reused_four_player"] > 0,
                "Archived logs must exercise snapshot reuse with lights and four players")
    if count and not different_detail:
        raise SystemExit(f"{count} different observations. Inspect stationary.csv.")
    if summary["candidate"]["views_reused_by_tick"][6]:
        raise SystemExit("Unexpected reuse during the forced sector lighting change.")


if __name__ == "__main__":
    main()
