#!/usr/bin/env bash
# Bootstrap a project-local RDK toolchain on Linux x64 or ARM64. Use bash.
# Host requirements: ca-certificates curl dpkg-dev build-essential python3
# libmpc3 libmpfr6 libgmp10 zlib1g-dev xz-utils coreutils
# Usage: bash bootstrap-linux.sh /path/to/new/sdk
# Then: source /path/to/new/sdk/env.sh
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
dest="${1:-$PWD/sdk}"
mkdir -p "$dest"
cd "$dest"
case "$(uname -s):$(uname -m)" in
 Linux:x86_64) pkg=amd64;;
 Linux:aarch64|Linux:arm64) pkg=arm64;;
 *) echo 'Requires Linux x86-64 or arm64 (on Mac use a Linux VM or container).'; exit 1;;
esac
# The upstream package tag is replaced over time. Look in a mirror first: the
# folder made by sdk/mirror.sh, or any folder or web address that holds a copy.
# Every file must match the pinned digest, wherever it came from.
source "$here/files.sh"
mirror="${F64_TOOLCHAIN_MIRROR:-$here/mirror}"
get() { # local name, mirror name, upstream address, digest
 if [ ! -e "$1" ]; then
  if [ -f "$mirror/$2" ]; then cp "$mirror/$2" "$1.tmp"
  elif [[ "$mirror" == https://* ]] && curl -fLsS --retry 3 "$mirror/$2" -o "$1.tmp"; then :
  else curl -fLS --retry 3 "$3" -o "$1.tmp"; fi
  mv "$1.tmp" "$1"
 fi
 if ! echo "$4  $1" | sha256sum -c -; then
  echo "This is not the toolchain that built Hellpak 64. Delete $PWD/$1 and set" >&2
  echo "F64_TOOLCHAIN_MIRROR to a copy made with sdk/mirror.sh." >&2
  exit 1
 fi
}
sha="tc_sha_$pkg"
get tc.deb "gcc-toolchain-mips64-$pkg.deb" "$tc_url-$pkg.deb" "${!sha}"
get rdk.tar.gz "realitydevkit-$rdk_rev.tar.gz" "$rdk_url" "$rdk_sha"
if [ ! -d tc/opt/libdragon ]; then dpkg-deb -x tc.deb tc; fi
if [ ! -e rdk/Makefile ]; then
 mkdir -p rdk; tar xzf rdk.tar.gz --strip-components=1 -C rdk
fi
cat > env.sh <<'ENV'
export N64_INST="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/tc/opt/libdragon"
export PATH="$N64_INST/bin:$PATH"
ENV
source ./env.sh
mips64-elf-gcc --version
# The libraries record where they found their headers. Give the folder a fixed
# name, so that the ROM does not depend on where the SDK was installed.
CFLAGS="-ffile-prefix-map=$N64_INST=sdk" make -C rdk -j"${JOBS:-4}" install tools-install
make -C rdk/examples/helloworld -j2 N64_ROM_SAVETYPE=flashram N64_ROM_EXPANSIONPAK=required
echo "SDK ready. Run: source '$PWD/env.sh'"
