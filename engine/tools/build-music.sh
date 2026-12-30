#!/usr/bin/env bash
# Offline MIDI conversion. Use the three user-supplied WAD paths, in order.
set -euo pipefail
exec python3 "$(dirname "$0")/fd_music.py" "$@"
