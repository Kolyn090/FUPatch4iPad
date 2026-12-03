#!/usr/bin/env bash
# Offline observer/writer tests only: no transport owner, sockets or game process.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
mode="${1:-normal}"
out="${2:?output directory required}"
mkdir -p "$out"
case "$mode" in
 normal) san=(-fno-sanitize=all);;
 asan) san=(-fsanitize=address,undefined -fno-omit-frame-pointer);;
 tsan) san=(-fsanitize=thread -fno-omit-frame-pointer);;
 *) exit 2;;
esac
xcrun clang++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-objc-arc "${san[@]}" \
 -DMHNET_HUNTER_TESTING -I"$here/../../../mhnet/include" -framework Foundation \
 "$here/hunter_runtime.mm" "$here/../../../mhnet/src/hunter_diagnostic.cpp" \
 "$here/../../probe/probe_log.cpp" "$here/runtime_test.mm" -o "$out/hunter_runtime_test"
"$out/hunter_runtime_test"
