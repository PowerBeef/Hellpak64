#!/usr/bin/env bash
# Keep a private copy of the exact toolchain. Upstream replaces its package, and
# after that this version can only be built from a copy.
# Usage: bash sdk/mirror.sh [folder]      (default: sdk/mirror, about 230 MB)
# Store the folder with the project's releases. bootstrap-linux.sh uses
# sdk/mirror by itself, or the folder or address in F64_TOOLCHAIN_MIRROR.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$here/files.sh"
to="${1:-$here/mirror}"
mkdir -p "$to"; cd "$to"
save() { # name, address, digest
 if [ ! -e "$1" ]; then curl -fLS --retry 3 "$2" -o "$1.tmp"; mv "$1.tmp" "$1"; fi
 echo "$3  $1" | sha256sum -c -
}
save gcc-toolchain-mips64-amd64.deb "$tc_url-amd64.deb" "$tc_sha_amd64"
save gcc-toolchain-mips64-arm64.deb "$tc_url-arm64.deb" "$tc_sha_arm64"
save "realitydevkit-$rdk_rev.tar.gz" "$rdk_url" "$rdk_sha"
sha256sum -- *.deb *.tar.gz > SHA256SUMS
echo "Saved in $PWD"
