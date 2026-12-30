#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
export PYTHONDONTWRITEBYTECODE=1
# The tests must leave every file as it was. Git can tell, if this is a clone.
state() { git status --porcelain 2>/dev/null || true; }
before="$(state)"
bash host.sh
python3 -B tests/console/check.py
python3 -B tests/sweep/check.py
python3 -B tests/fights/check.py
python3 -B ares/verify.py
# Archived evidence for 0.9 and 0.10
python3 -B tests/replay/check.py
python3 -B tests/maps/check10.py
python3 -B tests/trio/trio10_ares.py tests/trio/quick3 tests/trio/missing3
python3 -B research/pacing.py
python3 -B research/results.py
if [ "$(state)" != "$before" ]; then
    echo 'A test changed these files:' >&2; state >&2
    exit 1
fi
echo 'All checks passed.'
