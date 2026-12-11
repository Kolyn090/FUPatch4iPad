#!/usr/bin/env bash
# Builds the Stage 4C.3D native MHNet integration as a thin arm64 iOS-device dylib: the
# GameCenterSupport hook layer, the probe's bounded logger, the MHNet core and the PDP data
# plane (mode gated, with consume-once authorization for native bidirectional sends).
# Usage: build_ios.sh [output-dir]   (default: multiplayer/local/stage4c2_3, gitignored)
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
repo="$(cd "$here/../../.." && pwd)"
mhnet="$repo/multiplayer/mhnet"
out="${1:-$repo/multiplayer/local/stage4c2_3}"
mkdir -p "$out"
name=libmhnet_native.dylib
core=()
for f in "$mhnet"/src/*.cpp; do core+=("$f"); done
xcrun -sdk iphoneos clang++ \
  -target arm64-apple-ios12.0 \
  -std=c++17 -O2 -Wall -Wextra -Werror \
  -fno-objc-arc -fvisibility=hidden -fvisibility-inlines-hidden \
  -I"$mhnet/include" \
  -dynamiclib -install_name "@executable_path/Frameworks/$name" \
  -current_version 1.0.0 -compatibility_version 1.0.0 \
  -framework Foundation -framework Network -framework UIKit \
  -Wl,-dead_strip \
  -o "$out/$name" \
  "${core[@]}" "$here/../probe/probe_log.cpp" "$here/local_network_probe.cpp" "$here/local_network_probe_apple.mm" "$here/mhnet_native.mm" "$here/settings_panel.mm" "$here/provision.mm" "$here/hunter/hunter_runtime.mm"
cp "$here/resources/mhnet-official-servers.json" "$out/mhnet-official-servers.json"
echo "$out/$name"
