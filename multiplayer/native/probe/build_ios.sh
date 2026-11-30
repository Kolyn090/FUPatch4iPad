#!/usr/bin/env bash
# Builds the Stage 4C.1B logging-only probe as a thin arm64 iOS-device dylib.
# Usage: build_ios.sh [output-dir]   (default: multiplayer/local/stage4c1b, gitignored)
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../../.." && pwd)"
out="${1:-$repo/multiplayer/local/stage4c1b}"
mkdir -p "$out"
name=libmhnet_probe.dylib
xcrun -sdk iphoneos clang++ \
  -target arm64-apple-ios12.0 \
  -std=c++17 -O2 -Wall -Wextra -Werror \
  -fno-objc-arc -fvisibility=hidden -fvisibility-inlines-hidden \
  -dynamiclib -install_name "@executable_path/Frameworks/$name" \
  -current_version 1.0.0 -compatibility_version 1.0.0 \
  -framework Foundation \
  -Wl,-dead_strip \
  -o "$out/$name" \
  "$here/probe_log.cpp" "$here/mhnet_probe.mm"
echo "$out/$name"
