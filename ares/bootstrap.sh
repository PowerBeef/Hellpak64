#!/usr/bin/env bash
# Build with an unmodified source release of ares. No root privileges.
set -euo pipefail
cd "$(dirname "$0")"
if [[ ! -f ares.tar.gz ]]; then
    curl -fLSs --retry 3 https://github.com/ares-emulator/ares/releases/download/v148/ares-source.tar.gz -o ares.tar.gz.part
    mv ares.tar.gz.part ares.tar.gz
fi
echo '06b053d0f407d33272222efd55446d46bfd61859eea46b6ae16c0cc4fa1e51e5  ares.tar.gz' | sha256sum -c -
mkdir -p ares
tar -xzf ares.tar.gz -C ares
make -j"${JOBS:-4}"
