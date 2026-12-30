#!/usr/bin/env bash
# Local headless software Vulkan environment for Debian 13 amd64.
# Requires the standard desktop Vulkan loader + LLVM 19.1 libraries.
# Tested with libvulkan1, libllvm19, curl, coreutils and dpkg.
# Runtime libraries on a minimal image may also require libdrm2 libwayland-client0
# libx11-xcb1 libxcb-dri3-0 libxcb-present0 libxcb-randr0 libxcb-shm0
# libxcb-sync1 libxcb-xfixes0 libxshmfence1 libexpat1 libzstd1 zlib1g.
# For missing dependencies, see ldd root/usr/lib/x86_64-linux-gnu/libvulkan_lvp.so.
set -euo pipefail
cd "$(dirname "$0")"
test "$(uname -sm)" = "Linux x86_64" || { echo "Expected Linux x86_64"; exit 1; }
mkdir -p root
extract() {
  local name=$1 pkg=$2 sha=$3
  if [[ ! -f $name.deb ]]; then
    curl --fail --location --retry 3 --silent --show-error "https://deb.debian.org/debian/pool/main/$pkg" -o "$name.deb.tmp"
    echo "$sha  $name.deb.tmp" | sha256sum -c -
    mv "$name.deb.tmp" "$name.deb"
  fi
  echo "$sha  $name.deb" | sha256sum -c -
  dpkg-deb -x "$name.deb" root
}
extract mesa m/mesa/mesa-vulkan-drivers_25.0.7-2+deb13u1_amd64.deb caf2f7d296b7522efe74e40a74bce762a3ce84c33b53b5e54e1248ac2e0a13a5
extract tools v/vulkan-tools/vulkan-tools_1.4.304.0+dfsg1-1_amd64.deb 742d1cd78c333a94b8214e21ba455d47884dc32f110016ffe6998cf88f2a2f94
source ./env.sh
root/usr/bin/vulkaninfo --summary | tee summary.txt
grep -q 'DRIVER_ID_MESA_LLVMPIPE' summary.txt
echo "Use 'source $PWD/env.sh' in the shell that runs the emulator."
