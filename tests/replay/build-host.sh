#!/usr/bin/env bash
# SPDX-License-Identifier: ISC
set -euo pipefail
cd "$(dirname "$0")"
qa=$(cd "${1:-../../ares}" && pwd)
test -d "$qa/ares/ares/n64" || { echo "First build the ares harness following ares/README.md." >&2; exit 1; }
mkdir host
cp "$qa"/{runner.cpp,play.sh,Makefile} host/
ln -s "$qa/ares" host/ares
mkdir host/mesa
cp "$qa/mesa/env.sh" host/mesa/
ln -s "$qa/mesa/root" host/mesa/root
patch --batch --forward -d host -p1 < indexed.patch
make -C host -j"${JOBS:-2}"
