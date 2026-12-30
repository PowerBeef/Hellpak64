#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
if test -f mesa/env.sh && test -d mesa/root && [[ -z "${USE_SYSTEM_VULKAN:-}" ]]; then source mesa/env.sh; fi
rom="${ROM:?Set ROM to the release cartridge image}"
folder=$1
mkdir -p "$folder"
if [[ -n "${RECORD:-}" ]]; then export RAW="$folder/raw.bgra" PCM="$folder/audio.s16"; fi
timeout --foreground "${TIMEOUT:-600}" ./runner "$rom" "$@" > "$folder/run.log" 2>&1 || { tail -10 "$folder/run.log";exit 1; }
tail -6 "$folder/run.log"
if [[ -n "${RECORD:-}" ]];then
 rate=60
 if [[ "${PAL:-0}" == "1" ]]; then rate=50;fi
 ffmpeg -loglevel error -y -f rawvideo -pix_fmt bgra -s 640x480 -framerate "$rate" -i "$RAW" -f s16le -ar 48000 -ac 2 -i "$PCM" -af apad -shortest -pix_fmt yuv420p -c:v libx264 -preset veryfast -crf 16 -threads 3 -c:a aac -b:a 160k -movflags faststart "$folder/output.mp4"
 rm -f "$RAW" "$PCM"
fi
