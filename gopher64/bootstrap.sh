#!/usr/bin/env bash
# Build Gopher64 1.2.8 with a passive trace of the running game. Linux only.
# Needs git, a Rust toolchain (rustup), a C++ compiler, cmake and the SDL
# development packages of the distribution. Running it needs xvfb and a Vulkan
# driver. Mesa's software driver is enough.
set -euo pipefail
cd "$(dirname "$0")"
rev=91740afa79e3a57ae57dcd95fb7f236eadeba695
if [ ! -d src ]; then
    git clone https://github.com/gopher64/gopher64 src
    git -C src checkout -q "$rev"
    git -C src submodule update --init --recursive
    cp trace.rs src/src/device/trace.rs
    git -C src apply ../trace.patch
fi
cd src && cargo build --release --no-default-features
