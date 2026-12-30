#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# all.sh NEW_FOLDER: every test that runs without a console, one after the other.
# Takes a few hours. First load the SDK (source sdk/env.sh) and build ares and
# Gopher64 with their bootstrap scripts. Stops at the first failure.
set -euo pipefail
cd "$(dirname "$0")/.."
export PYTHONDONTWRITEBYTECODE=1
out=$(realpath -m "$1"); mkdir "$out"
say(){ echo; echo "== $*"; }

say Host tests
bash host.sh

say Random play on a PC with memory checks: 636 games on all 100 maps
CHECKED=1 bash tests/host/build.sh "$out/checked"
PADS_DM="4 3" bash tests/host/play.sh "$out/checked" "$out/play.txt" "4 3 2" 2
EXIT=300 bash tests/host/play.sh "$out/checked" "$out/exits.txt" 3 1 3000
python3 -B tests/host/faults.py "$out/play.txt" "$out/exits.txt"
STARTS=1 bash tests/host/play.sh "$out/checked" "$out/starts.txt" 3 1 1
python3 -B tests/host/faults.py "$out/starts.txt"

say 1.8 million views from many places on a PC
VIEWS=48 PADS_DM="4 3" bash tests/host/play.sh "$out/checked" "$out/views-pc.txt" 3 1
python3 -B tests/host/faults.py "$out/views-pc.txt"

say Console test in ares and Gopher64
make -C engine TEST=1 >/dev/null 2>&1
python3 -B tests/console/run.py engine/F64-test.z64 engine/build-test/F64-test.elf ares "$out/console-ares"
python3 -B tests/console/run.py engine/F64-test.z64 engine/build-test/F64-test.elf gopher64 "$out/console-gopher64"
python3 -B tests/console/pictures.py "$out"/console-{ares,gopher64}/result.csv

say All 100 maps, then views from many places
python3 -B tests/sweep/run.py maps "$out/maps"
python3 -B tests/sweep/run.py maps "$out/maps-gopher64" gopher64
python3 -B tests/sweep/check.py --same "$out"/maps{,-gopher64}/run.log
python3 -B tests/sweep/run.py views "$out/views"

say Views that take turns look as if they were drawn at once
for n in 4 3 2; do python3 -B tests/fights/run.py turns "$out/turns$n" $n; done

say Fights
python3 -B tests/fights/run.py fights "$out/fights"
python3 -B tests/fights/run.py live "$out/arenas" 4 4
python3 -B tests/fights/run.py live "$out/campaign" 1 9

say Saving, resuming and options
make -C engine >/dev/null 2>&1
python3 -B tests/campaign/check.py engine/F64.z64 engine/build/F64.elf "$out/campaign"
echo; echo 'All tests passed.'
