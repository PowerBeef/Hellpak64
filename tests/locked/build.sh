#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
src=$(cd "${1:?engine path}" && pwd)
out=${2:?new output directory}
: "${N64_INST:?Initialize the SDK first}"
export PATH="$N64_INST/bin:$PATH" PYTHONDONTWRITEBYTECODE=1
mkdir "$out"
cd "$out"
mkdir engine
for d in Makefile f64.ld src vendor art filesystem tools; do cp -a "$src/$d" engine/; done
cd engine
find src vendor art filesystem tools Makefile f64.ld -type f ! -name '*.pyc' -print0 | LC_ALL=C sort -z | xargs -0 sha256sum > ../engine.sha256
cp "$here/replay.c" src/
# Call the existing static split-screen draw routine with its HUD and effects.
printf '\nvoid fd_replay_split(void){split();}\n' >> src/fdfront.c
printf '\nLDFLAGS += --wrap=fd_launch --wrap=fd_loop\n' >> Makefile
if [[ "${3:-}" == nofilter ]]; then
    echo '$(BUILD_DIR)/$(DOOM_DIR)/r_plane.o: CFLAGS += -DFD_DISABLE_FILTER' >> Makefile
fi
make -j"${JOBS:-2}" > ../build.log 2>&1 || { tail -60 ../build.log; exit 1; }
sha256sum F64.z64 build/F64.elf > ../rom.sha256
