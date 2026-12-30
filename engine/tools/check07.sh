#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export ASAN_OPTIONS=detect_leaks=0
cc -std=c11 -Wall -Wextra -Werror -O2 tools/checkpads.c -o "$tmp/checkpads"
"$tmp/checkpads"
python3 tools/checklights.py
python3 tools/checkwall.py
python3 tools/checkmotion.py
python3 tools/checkripple.py
python3 tools/checkbsp.py
python3 tools/checksprite.py
bash tools/rendercheck.sh
