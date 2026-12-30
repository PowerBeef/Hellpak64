#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Read the instrumentation added by tests/maps/audit.h to diagnostic builds only."""
import csv
import json
from compare import require

FIELDS = ('seq', 'event', 'spans32', 'samples32', 'changed32', 'wrong32',
          'spans16', 'samples16', 'changed16', 'wrong16', 'lod_checks', 'wrong_lod')


def verify_one(values, expected):
    require(len(values) == len(FIELDS), f"Truncated audit {values}")
    obs = dict(zip(FIELDS, values))
    require((obs["seq"], obs["event"]) == (expected["seq"], expected["event"]), "Audit order")
    require(not (obs["wrong32"] or obs["wrong16"] or obs["wrong_lod"]), f"Filter readback failed {obs}")
    for level in ("16", "32"):
        count, spans = obs["samples" + level], obs["spans" + level]
        require(0 <= obs["changed" + level] <= count, f"Invalid point comparison {obs}")
        require(count % 2 == 0 and 2*spans <= count <= 320*spans, f"Invalid pixel count {obs}")
    require(obs["spans16"] + obs["spans32"] <= obs["lod_checks"], f"Missing level choices {obs}")
    return obs


def extract(path, new, old, case):
    inputs = [[int(v) for v in line.split(",")[1:]] for line in path.read_text().splitlines() if line.startswith("audit,")]
    require(len(inputs) == len(new), "Missing audit data in " + str(path))
    rows = []
    for check, row, ref in zip(inputs, new, old):
        obs = verify_one(check, row)
        m = f"MAP{row['level']:02}" if row["phase"] else f"E{row['episode']}M{row['level']}"
        rows.append(dict(case=case, game=("P1", "P2", "DM")[row["phase"]], map=m,
                         tick=row["tick"], ci8_changed=int(row["ci8"] != ref["ci8"]),
                         vi_changed=int(row["vi"] != ref["vi"]), **obs))
    return rows


def emit(rows, out):
    with (out/"samples.csv").open("w", newline="") as stream:
        wr = csv.DictWriter(stream, fieldnames=rows[0], lineterminator="\n")
        wr.writeheader()
        wr.writerows(rows)
    result = {}
    for case in ["all"] + sorted({r["case"] for r in rows}):
        subset = [r for r in rows if r["case"] == case or case == "all"]
        totals = {key: sum(r[key] for r in subset) for key in FIELDS[2:]}
        pixels = totals["samples32"] + totals["samples16"]
        changed = totals["changed32"] + totals["changed16"]
        result[case] = dict(frames=len(subset), samples=pixels, changed=changed,
                            affected_maps=len({(r["game"], r["map"]) for r in subset if r["changed16"] or r["changed32"]}),
                            **totals)
    if len(rows) == 3700:
        for level in ("16", "32"):
            require(result["all"]["changed"+level] > 0, "Missing evidence for level " + level)
    (out/"samples.json").write_text(json.dumps(result, indent=2)+"\n")
    print(f"Audit verified {result['all']['samples']:,} filtered writes, including {result['all']['changed']:,} different from native.")
