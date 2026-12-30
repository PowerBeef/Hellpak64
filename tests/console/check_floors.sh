#!/usr/bin/env bash
# Draw every floor of the console test again in plain C and compare each pixel.
# check_floors.sh NEW_FOLDER   needs the SDK environment and a built ares/
set -euo pipefail
root=$(cd "$(dirname "$0")/../.." && pwd); out=$1; mkdir -p "$out"
cp -r "$root/engine" "$out/engine"; rm -rf "$out"/engine/build*
make -C "$out/engine" TEST=1 N64_EXTRA_CFLAGS=-DFD_CHECK_FLOORS > "$out/build.log" 2>&1
# The slower image may not reach its end in the time that run.py allows.
python3 -B "$root/tests/console/run.py" "$out/engine/F64-test.z64" "$out/engine/build-test/F64-test.elf" ares "$out/run" || true
grep -a '^FLOOR ' "$out/run/run.log" | head -20 || true
last=$(grep -a '^FLOORS' "$out/run/run.log" | tail -1); echo "$last"
[[ "$last" == *" 0 wrong"* ]]
