#!/usr/bin/env bash
# Checkpoint test. Needs only a C compiler on this computer.
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp); trap 'rm -f "$out"' EXIT
${CC:-gcc} -std=gnu99 -O1 -g -fsanitize=address,undefined -w -DNORMALUNIX -DLINUX -I. \
  -I../../engine/src -I../../engine/vendor/doom/linuxdoom-1.10 check.c -o "$out"
"$out"
