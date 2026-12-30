#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build and exercise a clean copy. Reject existing output paths.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
src=$(cd "${1:?Path to engine}" && pwd)
out="${2:?New output directory required}"
libs=$(cd "${LIBRETRO_PATH:-$here}" && pwd)
: "${N64_INST:?Initialize the SDK first}"
export PATH="$N64_INST/bin:$PATH" PYTHONDONTWRITEBYTECODE=1
mkdir "$out"; cd "$out"
out="$PWD"
cc -O2 -Wall -Wextra "$here/runner.c" -I"$libs" -L"$libs" -l:parallel_n64_libretro.so -Wl,-rpath,"$libs" -lz -o runner
(cd "$libs"; sha256sum libretro.h parallel_n64_libretro.so) > libretro.sha256
if [ "${MAP_PNG:-0}" = 1 ]; then
    export F64MAPSHOTS="$out/mapshots"
    mkdir "$F64MAPSHOTS"
else
    unset F64MAPSHOTS
fi
work=$(mktemp -d "$out/build.XXXXXX")
trap 'rm -rf -- "$work"' EXIT
cd "$work"
for f in src vendor art filesystem f64.ld Makefile tools; do cp -a "$src/$f" .; done
unset F64PROBE_DETAIL
variant="${VARIANT:-candidate}"
case "$variant" in control|candidate) ;; *) echo "Use VARIANT=control or VARIANT=candidate"; exit 2;; esac
find src vendor art filesystem tools f64.ld Makefile -type f ! -name '*.pyc' -print0 | LC_ALL=C sort -z | xargs -0 sha256sum > "$out/engine.sha256"
printf '\nLDFLAGS += --wrap=fd_launch --wrap=fd_loop\n' >> Makefile
if [[ "$variant" = control ]]; then
    echo '$(BUILD_DIR)/$(DOOM_DIR)/r_plane.o: CFLAGS += -DFD_DISABLE_FILTER' >> Makefile
else
    cp "$here/audit.h" src/
    echo '$(BUILD_DIR)/$(DOOM_DIR)/r_plane.o: CFLAGS += -include audit.h' >> Makefile
    export F64PROBE_DETAIL=1
fi
function run_probe {
    local name="$1" stop="$2" addr
    make -j"${JOBS:-1}" > "$out/$name.build" 2>&1 || { tail -50 "$out/$name.build"; exit 1; }
    # Prepared files in the manifest must still match after any make rules.
    grep '  filesystem/' "$out/engine.sha256" | sha256sum --quiet -c -
    addr=$(mips64-elf-nm build/F64.elf | awk '$NF=="fd_probe" {print $1}')
    test -n "$addr"
    sha256sum F64.z64 > "$out/$name.diagnostic.sha256"
    unset PCM DUMP SAVE NO_PAK
    F64PROBE="$addr" THREADS=off CPU=dynamic_recompiler PADS=4 RSP=parallel VI=Unfiltered \
        timeout 1150 "$out/runner" F64.z64 map 35000 0 > "$out/$name" 2>&1 || { tail -25 "$out/$name"; exit 1; }
    grep -q "^done,$stop" "$out/$name" || { tail -25 "$out/$name"; exit 1; }
}
suite="${3:-all}"
case "$suite" in all|classic|camera|stationary|route) ;; *) echo 'Choose all, classic, camera, stationary or route'; exit 2;; esac
if [ "$suite" != stationary ] && [ "$suite" != route ]; then
    cp "$here/mapprobe.c" src/
    run_probe log 200
fi
if [ "$suite" != camera ]; then
    cp "$here/stationary.c" src/mapprobe.c
    echo '$(BUILD_DIR)/src/n64_prof.o: CFLAGS += -D__wrap_R_DrawMasked=fd_probe_masked' >> Makefile
    if [ -f src/fdscene.c ]; then echo '$(BUILD_DIR)/src/mapprobe.o: CFLAGS += -DFD_HAS_SCENE' >> Makefile; fi
    rm -f build/src/{n64_prof,mapprobe}.o
    if [ "$suite" != route ]; then run_probe scene 100; fi
    if [ "$suite" = route ] || [ "$suite" = all ]; then
        echo '$(BUILD_DIR)/src/mapprobe.o: CFLAGS += -DFD_ROUTE' >> Makefile
        rm -f build/src/mapprobe.o
        run_probe route 100
    fi
fi
cd "$out"
echo "Sweep complete. Compare runs with tests/maps/check10.py as described in tests/README.md."
