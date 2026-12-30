#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Validate camera positions and cache use, then compare consecutive frames."""
from pathlib import Path
import csv
import json
import re
import sys
from scenes import FIELDS as SCENE_FIELDS, CACHE, LIGHT, SUM, LAYERS, aggregate_crc, require

HERE = Path(__file__).resolve().parent
POSES = [f"p{i}_{key}" for i in range(1, 5) for key in ("x", "y", "z", "yaw")]
PROJECTION = "replays recordings projection_full replay_mask".split()
FIELDS = SCENE_FIELDS[:-5] + POSES + PROJECTION + SCENE_FIELDS[-5:]
OBSERVATIONS = [k for k in FIELDS if k not in CACHE + PROJECTION + ["reused_mask", "zone"]]
TURN = 1 << 29
MASK = (1 << 32) - 1


def camera(row, i):
    return tuple(row[key] for key in POSES[4*i:4*i+4])


def verify_positions(row, prior):
    t = row["tick"]
    digest = 2166136261
    for i in range(row["pads"]):
        pose = camera(row, i)
        for val in pose:
            for byte in val.to_bytes(4, "big"):
                digest = ((digest ^ byte) * 16777619) & MASK
        if t > 1:
            previous = camera(prior[-1], i)
            rotation = (-TURN if i & 1 else TURN) if t <= 16 else 0
            require((pose[3]-previous[3]) & MASK == rotation & MASK,
                    f"Turn error, map {row['seq']} tick {t} player {i+1}")
            if pose != previous:
                require(not (row["reused_mask"] & (1 << i)), f"Moved camera reused old image: {row}")
            if pose[:2]+pose[3:] != previous[:2]+previous[3:]:
                require(not (row["replay_mask"] & (1 << i)), f"Moved camera replayed projection: {row}")
        if t >= 17:
            x, y, z, yaw = camera(prior[15], i)
            wanted = ((x + (4096 if t == 20 else 0)) & MASK,
                      (y + (4096 if t == 21 else 0)) & MASK, z, yaw)
            require(pose == wanted, f"Subunit shift error on map {row['seq']}, tick {t}: {pose} vs {wanted}")
    require(digest == row["pose"], f"Pose digest mismatch: {row}")
    require(not any(row[k] for k in POSES[4*row["pads"]:]), "Inactive camera residue")


def parse(path):
    text = path.read_text()
    require("system RAM 8388608" in text and "done,100" in text, f"Incomplete trace {path}")
    rows = []
    for line in text.splitlines():
        if not line.startswith("route,"):
            continue
        cols = line.split(",")[1:]
        require(len(cols) == len(FIELDS), line)
        require(all(re.fullmatch("[a-f0-9]{8}", c) for c in cols[-4:]), line)
        r = dict(zip(FIELDS, [int(v) for v in cols[:-4]] + cols[-4:]))
        n, step = divmod(len(rows), 22)
        phase = 0 if n < 36 else 1 if n < 68 else 2
        episode = 1+n//9 if not phase else 1
        level = 1+n%9 if not phase else n-35 if phase == 1 else n-67
        pads = 4 if phase == 2 else 1
        t = step+1
        expected = [n, 40+step, phase, episode, level, t, pads]
        require([r[k] for k in FIELDS[:7]] == expected, f"{path} expected {expected}, got {r}")
        require(r["masked_calls"] == pads and r["zone"] > 0, r)
        require(r["shots"] == (pads if t in (1, 7, 13, 17) else 0), r)
        require(r["live"] == (0 if t in (6, 12, 22) else (1 << pads)-1), r)
        require(r["reused"] == r["reused_mask"].bit_count() <= pads, r)
        require(r["replays"] == r["replay_mask"].bit_count() <= pads, r)
        require(not ((r["replay_mask"] | r["reused_mask"]) >> pads), r)
        require(not (r["replay_mask"] & r["reused_mask"]), r)
        require(r["reused"]+r["saved"]+r["full"] <= pads, r)
        require(r["other"] <= r["hits"] and r["opening"] <= r["hits"], r)
        require(pads == 4 or not r["other"], r)
        require(not any(r[k] for k in ("neighbor", "invalid", "overflow")), r)
        verify_positions(r, rows[22*n:])
        rows.append(r)
    require(len(rows) == 2200, f"{path} found {len(rows)} of 2200 continuous canvases")
    return rows


def stats(rows):
    metrics = {k: sum(r[k] for r in rows) for k in CACHE + SUM + PROJECTION[:3]}
    checks = dict(repeated_heading_pairs=0, translated_pairs=0, four_player_pairs=0,
                  translated_four_player_pairs=0, shifted_views=0,
                  changed_world_after_x_shift=0, changed_world_after_y_shift=0)
    for j in range(0, len(rows), 22):
        group = rows[j:j+22]
        pads = group[0]["pads"]
        for a, b in zip(group[:8], group[8:16]):
            for i in range(pads):
                x, y, _, yaw = camera(a, i)
                u, v, _, other = camera(b, i)
                require(other == yaw, "Differing heading eight ticks apart")
                changed = (x, y) != (u, v)
                checks["repeated_heading_pairs"] += 1
                checks["translated_pairs"] += changed
                checks["four_player_pairs"] += pads == 4
                checks["translated_four_player_pairs"] += pads == 4 and changed
        checks["shifted_views"] += 2*pads
        checks["changed_world_after_x_shift"] += group[18]["world"] != group[19]["world"]
        checks["changed_world_after_y_shift"] += group[18]["world"] != group[20]["world"]
    require(checks["translated_pairs"] > 0 and checks["translated_four_player_pairs"] > 0,
            "Insufficient movement")
    require(metrics["reused"] > 0 and metrics["replays"] > 0, "Hold did not exercise both caches")
    return {
        "counts": metrics,
        **checks,
        "views_reused_by_tick": [sum(r["reused"] for r in rows[i::22]) for i in range(22)],
        "projections_replayed_by_tick": [sum(r["replays"] for r in rows[i::22]) for i in range(22)],
        "min_free_or_purgeable": min(r["zone"] for r in rows),
        "crc32": aggregate_crc(rows)
    }


def main():
    different_detail = sys.argv[-1:] == ["--different-detail"]
    if different_detail:
        sys.argv.pop()
    if len(sys.argv) == 1:
        different_detail = different_detail or (HERE/"control").is_dir()
        a, b, out = HERE/"traces/reference.route", HERE/"traces/candidate.route", HERE
    elif len(sys.argv) == 4:
        a, b, out = map(Path, sys.argv[1:])
    else:
        raise SystemExit("Usage: routes.py [REFERENCE_LOG CANDIDATE_LOG NEW_OUTPUT_FOLDER]")
    old, new = parse(a), parse(b)
    out.mkdir(exist_ok=True, parents=True)
    checks = {layer: [layer] for layer in LAYERS}
    checks.update(pose=POSES+["pose"], windows=["windows", "samples"], lighting=LIGHT, fuzz=["fuzz"])
    summary = {"maps": 100, "canvases": 2200,
               "matches": {name: sum(all(a[k] == b[k] for k in group) for a, b in zip(old, new))
                           for name, group in checks.items()},
               "reference": stats(old), "candidate": stats(new)}
    count = 0
    with (out / "routes.csv").open("w", newline="") as f:
        wr = csv.writer(f, lineterminator="\n")
        keep = [k for k in FIELDS if k not in POSES + ["reserved"]]
        wr.writerow(["game", "map", "differences"] + ["old_"+k for k in LAYERS] + keep)
        for x, y in zip(old, new):
            phase, ep, m = (y[k] for k in ("phase", "episode", "level"))
            name = f"MAP{m:02}" if phase else f"E{ep}M{m}"
            changed = [k for k in OBSERVATIONS if x[k] != y[k]]
            count += bool(changed)
            wr.writerow([("P1", "P2", "DM")[phase], name, " ".join(changed)] +
                        [x[k] for k in LAYERS] + [y[k] for k in keep])
    summary["different_canvases_or_telemetry"] = count
    report = json.dumps(summary, indent=2)
    (out / "routes.json").write_text(report+"\n")
    print(report)
    if count and not different_detail:
        raise SystemExit(f"{count} different observations. Inspect routes.csv.")


if __name__ == "__main__":
    main()
