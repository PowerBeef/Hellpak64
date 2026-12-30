#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
export PYTHONDONTWRITEBYTECODE=1
sha256sum --quiet -c MANIFEST.sha256
bash host.sh
python3 -B tests/console/check.py
python3 -B tests/sweep/check.py
python3 -B ares/verify.py
# Archived evidence for 0.9 and 0.10
python3 -B tests/replay/check.py
python3 -B tests/maps/check10.py
python3 -B tests/trio/trio10_ares.py tests/trio/quick3 tests/trio/missing3
python3 -B research/pacing.py
python3 -B research/results.py
sha256sum --quiet -c MANIFEST.sha256
echo 'All 0.19.2 checks passed.'
