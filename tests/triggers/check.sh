#!/usr/bin/env bash
# Trigger-line list test. Needs only a C compiler on this computer.
set -euo pipefail
cd "$(dirname "$0")"
out=$(mktemp -d); trap 'rm -rf -- "$out"' EXIT
doom=../../engine/vendor/doom/linuxdoom-1.10
flags="-std=gnu99 -O1 -g -w -fsanitize=address -fcommon -DNORMALUNIX -I$doom -I../../engine/src"
${CC:-gcc} $flags -ffunction-sections -c $doom/p_map.c -o "$out/p_map.o"
${CC:-gcc} $flags -c check.c -o "$out/check.o"
${CC:-gcc} -fsanitize=address -no-pie -Wl,--gc-sections -Wl,--unresolved-symbols=ignore-all "$out/check.o" "$out/p_map.o" -o "$out/run"
ASAN_OPTIONS=detect_leaks=0 "$out/run"
