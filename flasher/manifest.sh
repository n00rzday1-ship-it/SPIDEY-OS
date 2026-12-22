#!/usr/bin/env bash
# Run from the repository root with a directory containing the five images.
set -euo pipefail
version=$(sed -n "s/.*versionName '\\([0-9.]*\\)'.*/\\1/p" android/app/build.gradle)
[[ "$version" =~ ^[0-9]+\.[0-9]+(\.[0-9]+)?$ ]]
[[ "$GITHUB_SHA" =~ ^[a-f0-9]{40}$ && "$GITHUB_RUN_NUMBER" =~ ^[1-9][0-9]*$ ]]
cd "$1"
printf '{"version":"%s","commit":"%s","build":%s,"board":"ESP32-2432S028 ILI9341","flash_mb":4,"offsets":{"bootloader.bin":"0x1000","partitions.bin":"0x8000","boot_app0.bin":"0xE000","firmware.bin":"0x10000","littlefs.bin":"0x1E0000"}}\n' "$version" "$GITHUB_SHA" "$GITHUB_RUN_NUMBER" > manifest.json
sha256sum *.bin manifest.json > SHA256SUMS.txt
