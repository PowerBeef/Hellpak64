#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# build.sh RDK OUT: compile the mixer and the ideal one for this PC
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"; src="$here/../../engine/src"; rdk="$1/src/audio"
mkdir -p "$2"
for name in mix ideal; do
    if [ $name = mix ]; then this=("$src/fdmix.c" -Wl,--wrap=powf); else this=("$here/ideal.c"); fi
    gcc -O2 -g -static -no-pie -fno-pie -std=gnu11 -Wall -Wno-unused-function -DLIBDRAGON_PREVIEW=2 \
        -I"$here/stub" -I"$src" -I"$1/include" -I"$rdk" "$here/host.c" "${this[@]}" "$src/fdbank.c" \
        "$rdk/mid64.c" "$rdk/sf64_midi.c" "$rdk/sf64_synth.c" -lm -o "$2/$name"
done
