#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Enforce exact matching when both engines sample the original flat textures."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import zlib
import compare, scenes, routes, audit
from compare import require

HERE = Path(__file__).resolve().parent
CASES = {
    "log": (compare, "summary.json", "canvases.csv"),
    "scene": (scenes, "stationary.json", "stationary.csv"),
    "route": (routes, "routes.json", "routes.csv"),
}
PIXELS = {"world", "delta", "ci8", "vi", "changed"}
BLANK = zlib.crc32(bytes(64000))


def trace(folder, name, ext):
    return folder / (ext if name == "-" else name + "." + ext)


def verify_layers(row):
    if "world" in row:
        # CRC32 over equal-length buffers is affine. The XOR of the two
        # layers removes the initial state, which is added back via BLANK.
        xor = int(row["ci8"], 16) ^ int(row["world"], 16) ^ BLANK
        require(xor == int(row["delta"], 16), "Opaque and final CRCs disagree with the masked XOR")
        require(0 <= row["changed"] <= 64000, "Invalid changed-byte count")


def compare_one(x, y, detail):
    verify_layers(x)
    verify_layers(y)
    allowed = (PIXELS if detail else set()) | {"zone"}
    changed = {k for k in x if x[k] != y[k]}
    require(changed <= allowed, f"Unexpected change {changed - allowed}, map {y['seq']} tick {y['tick']}")
    return changed & PIXELS


def compare_timing(old, new, module):
    # The level begins with leveltime zero. P_UpdateSpecials runs before
    # leveltime increments. For a speed of eight the first switch is
    # visible in sample nine and the second in sample seventeen.
    targets = range(2, 11) if module is scenes else range(17, 20)
    changed = {str(t): 0 for t in targets}
    for i, (x, y) in enumerate(zip(old, new)):
        if x["tick"] not in targets:
            continue
        expected = x["world"] != old[i-1]["world"]
        actual = y["world"] != new[i-1]["world"]
        require(actual == expected, f"Opaque change timing disagrees on map {x['seq']} tick {x['tick']}")
        changed[str(x["tick"])] += actual
    return changed


def read_pair(a, b, module, detail):
    old, new = module.parse(a), module.parse(b)
    require(len(old) == len(new), "Truncated capture")
    counts = {k: 0 for k in sorted(PIXELS) if k in old[0]}
    affected = set()
    for x, y in zip(old, new):
        diff = compare_one(x, y, detail)
        if "ci8" in diff:
            affected.add((x["phase"], x["episode"], x["level"]))
        for k in diff:
            counts[k] += 1
    result = dict(frames=len(old), differences=counts, maps_with_index_changes=len(affected))
    if module in (scenes, routes):
        result["opaque_changes_on_held_ticks"] = compare_timing(old, new, module)
    return result


def report(base, before, current, after, output, detail):
    output.mkdir(exist_ok=True, parents=True)
    checks = {}
    samples = []
    for ext, (module, *_) in CASES.items():
        ref, test = trace(base, before, ext), trace(current, after, ext)
        if not test.is_file() and after == "-":
            continue
        args = [sys.executable, "-B", module.__file__, str(ref), str(test), str(output)]
        if detail:
            args.append("--different-detail")
        subprocess.run(args, check=True, stdout=subprocess.DEVNULL)
        checks[ext] = read_pair(ref, test, module, detail)
        if detail:
            samples += audit.extract(test, module.parse(test), module.parse(ref), ext)
    if detail:
        audit.emit(samples, output)
    require(checks, "No traces found")
    if "scene" in checks:
        stats = json.loads((output / "stationary.json").read_text())["candidate"]
        require(stats["views_reused_with_flash"] and stats["views_reused_four_player"],
                "Missing light or split-screen snapshot evidence")
        require(stats["bands"]["tracked_views"] > 0 and not stats["bands"]["flagged_views"],
                "Incomplete band tracking")
        require(stats["bands"]["external_redraw_views"] == 196 and stats["bands"]["external_redraw_hits"],
                "Missing forced redraw coverage")
    result = dict(detail_change_allowed=detail, probes=checks,
                  total_frames=sum(v["frames"] for v in checks.values()),
                  total_ci8_changes=sum(v["differences"]["ci8"] for v in checks.values()),
                  total_vi_changes=sum(v["differences"]["vi"] for v in checks.values()))
    (output/"matching.json").write_text(json.dumps(result, indent=2) + "\n")
    print(f"{before} vs {after}: {result['total_frames']} frames, "
          f"{result['total_ci8_changes']} indexed and {result['total_vi_changes']} video differences")
    return result


def check_digests(home):
    for line in (home / "evidence.sha256").read_text().splitlines():
        digest, name = line.split("  ", 1)
        p = home / name
        require(hashlib.sha256(p.read_bytes()).hexdigest() == digest, "Digest mismatch " + name)
    engine = home.parent.parent / "engine"
    if engine.is_dir():
        for line in (home / "traces/candidate.sha256").read_text().splitlines():
            digest, name = line.split("  ", 1)
            p = engine / name
            require(hashlib.sha256(p.read_bytes()).hexdigest() == digest, "Engine input mismatch " + name)
        print("Diagnostic engine inputs match the packaged engine.")


def verify_all(home):
    traces = home / "traces"
    check_digests(home)
    require((home/"control").is_dir(), "Missing control reports")
    detail = True
    suites = [("candidate", home, detail)]
    if detail:
        require((traces/"candidate.sha256").read_bytes() == (traces/"control.sha256").read_bytes(),
                "The control and release need the same engine sources")
        suites.append(("control", home / "control", False))
    for tag, expected, mode in suites:
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            result = report(traces, "reference", traces, tag, out, mode)
            require(result["total_frames"] == 3700, "Incomplete full sweep")
            for item in out.iterdir():
                require(item.read_bytes() == (expected / item.name).read_bytes(),
                        "Archived report differs from raw traces: " + str(item))
            if mode:
                require(result["total_ci8_changes"] and result["total_vi_changes"],
                        "No evidence of a change in sampling")
                for ext, (module, *_) in CASES.items():
                    check = read_pair(trace(traces, "control", ext), trace(traces, "candidate", ext), module, True)
                    require(check == result["probes"][ext], "Cross-check differed from stock reference")
    probe = compare.parse(traces / "reference.log")[0]
    for field, mode in [("vi", False), ("pose", True), ("windows", True), ("fuzz", True)]:
        altered = dict(probe)
        altered[field] = "zzzzzzzz" if field == "vi" else probe[field] ^ 1
        try:
            compare_one(probe, altered, mode)
        except ValueError as error:
            require("Unexpected change" in str(error), str(error))
        else:
            raise ValueError("Altered " + field + " passed the comparison")
    if detail:
        for i in [5, 9, 11]:
            broken = [0,10,1,2,1,0,1,2,1,0,2,0]
            broken[i] = 1
            try:
                audit.verify_one(broken, probe)
            except ValueError as err:
                require("Filter readback failed" in str(err), str(err))
            else:
                raise ValueError("Simulated filter mismatch escaped detection")
    print("Verified reports and rejection of synthetic mismatches.")


if __name__ == "__main__":
    base, ref, current, test, output, tag = sys.argv[1:]
    require(tag in ("control", "candidate"), "Invalid comparison type")
    detail = tag == "candidate"
    report(Path(base), ref, Path(current), test, Path(output), detail)
