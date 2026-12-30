#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Install the pinned RealityDevKit locally, or use the active N64_INST.
set -euo pipefail
cd -P "$(dirname "$0")"          # a link to the folder would end up in the symbols
case "${1:-}" in
  ""|--from-wads) ;;
  -h|--help) echo 'Usage: bash build.sh [--from-wads]'; exit 0 ;;
  *) echo 'Usage: bash build.sh [--from-wads]' >&2; exit 2 ;;
esac
if [ -z "${N64_INST:-}" ]; then
    if [ ! -f sdk/env.sh ]; then bash sdk/bootstrap-linux.sh "$PWD/sdk"; fi
    source sdk/env.sh
fi
export PATH="$N64_INST/bin:$PATH"
export PYTHONDONTWRITEBYTECODE=1
if [ ! -r "$N64_INST/include/n64.mk" ] || [ ! -x "$N64_INST/bin/mips64-elf-gcc" ]; then
    echo 'Missing RealityDevKit, check N64_INST or rerun bash sdk/bootstrap-linux.sh "$PWD/sdk"' >&2
    exit 1
fi
if [ "${1:-}" = "--from-wads" ]; then
    sha256sum -c inputs.sha256
    work="$(mktemp -d)"
    trap 'rm -rf "$work"' EXIT
    for name in freedoom freedm; do unzip -oq "upload/$name-0.13.0.zip" -d "$work"; done
    (
        cd engine
        python3 tools/fdpack.py "$work" > tools/fdpack-report.json
        python3 tools/checkpack.py "$work"
        rm -f filesystem/cart/{render.fdi,flats.fdm,walls.fdw,sprites.fds,sounds.fda,titles.raw}
        python3 tools/build-ui.py "$work"
        bash tools/build-music.sh "$work"/freedoom-0.13.0/freedoom{1,2}.wad "$work"/freedm-0.13.0/freedm.wad
    )
fi
if [ "${1:-}" != "--from-wads" ]; then
    # A fresh copy can give the prepared data older dates than the programs that
    # made it. Without this, make would make the data again.
    touch engine/filesystem/cart/{render.fdi,flats.fdm,walls.fdw,sprites.fds,sounds.fda}
fi
version="$(sed -n 's/^#define FD_VERSION "\(.*\)"$/\1/p' engine/src/fdversion.h)"
make -C engine clean
make -C engine -j"${JOBS:-4}"
cp engine/F64.z64 "Hellpak64-$version.z64"
sha256sum "Hellpak64-$version.z64"
