#!/usr/bin/env bash
# Source from bash in an isolated launch process to choose local Mesa lavapipe.
F64_MESA="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export LD_LIBRARY_PATH="$F64_MESA/root/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export VK_DRIVER_FILES="$F64_MESA/root/usr/share/vulkan/icd.d/lvp_icd.json"
export VK_ICD_FILENAMES="$VK_DRIVER_FILES"
export XDG_RUNTIME_DIR="$F64_MESA/runtime"
export XDG_CACHE_HOME="$F64_MESA/cache"
mkdir -p -m 700 "$XDG_RUNTIME_DIR" "$XDG_CACHE_HOME"
export LP_NUM_THREADS="${LP_NUM_THREADS:-4}"
