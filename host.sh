#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
export PYTHONDONTWRITEBYTECODE=1
bash tests/triggers/check.sh
bash tests/save/check.sh
python3 -B tests/trio/trio10_check.py engine
python3 -B tests/shot10_test.py engine
python3 -B research/bsp10-complete/c1/verify_clip.py engine
python3 -B research/bsp10-complete/verify.py
python3 -B research/planes10-study/verify.py
python3 -B tests/detail/verify_bank.py
python3 -B tests/sound/check.py
python3 -B tests/console-cost/check.py
python3 -B engine/tools/checkmip.py
python3 -B engine/tools/checkwallbank.py
python3 -B engine/tools/checkspritebank.py
python3 -B engine/tools/checksoundbank.py
bash engine/tools/check07.sh
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
for f in upload/*.zip; do unzip -oq "$f" -d "$tmp"; done
(cd engine && python3 -B tools/checkpack.py "$tmp" && python3 -B tools/checkglow.py "$tmp")
