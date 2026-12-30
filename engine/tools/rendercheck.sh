#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
cd "$(dirname "$0")/.."
doom=vendor/doom/linuxdoom-1.10
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
flags=(-g -O1 -fno-omit-frame-pointer -fno-sanitize-recover -fsanitize=address,undefined
    -ffunction-sections -fdata-sections -fcommon -fwrapv -w -DLINUX -DNORMALUNIX -I"$doom" -Isrc -include string.h)
# The plain functions that the inline ones of FD_RENDER_FAST stand in for, and
# the order of the sprites
for f in m_fixed r_things; do "${CC_HOST:-gcc}" "${flags[@]}" -c "$doom/$f.c" -o "$out/$f.o"; done
"${CC_HOST:-gcc}" "${flags[@]}" -DFD_RENDER_FAST -Wl,--gc-sections \
    tools/rendercheck.c src/fd{pool,tone}.c "$out"/{m_fixed,r_things}.o \
    "$doom"/{r_plane,r_segs,r_bsp,tables}.c -o "$out/check" -lm
# This test uses only static pools. LSan is unavailable on traced hosts.
ASAN_OPTIONS=detect_leaks=0 "$out/check"
