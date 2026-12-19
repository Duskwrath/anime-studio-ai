#!/bin/sh
set -eu
for tool in ffmpeg ffprobe rhubarb sd-cli vulkaninfo python3 espeak-ng; do
    if command -v "$tool" >/dev/null 2>&1; then
        printf '%s: %s\n' "$tool" "$(command -v "$tool")"
    else
        printf '%s: unavailable\n' "$tool"
    fi
done
if command -v lspci >/dev/null 2>&1; then lspci | awk '/VGA compatible controller|Display controller/{print}'; fi
if [ -r /proc/meminfo ]; then awk '/^MemTotal:|^MemAvailable:/{print}' /proc/meminfo; fi
if command -v vulkaninfo >/dev/null 2>&1; then vulkaninfo --summary; fi
