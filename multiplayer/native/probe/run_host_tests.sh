#!/usr/bin/env bash
# Builds and runs the Stage 4C.1B host (macOS) fixture tests. Output goes to a temp dir.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
out="$(mktemp -d "${TMPDIR:-/tmp}/mhnet-probe-host.XXXXXX")"
trap 'rm -rf "$out"' EXIT
flags=(-std=c++17 -O1 -g -Wall -Wextra -Werror -fno-objc-arc -fsanitize=address,undefined)
xcrun clang++ "${flags[@]}" -o "$out/log_host_test" "$here/probe_log.cpp" "$here/test/log_host_test.cpp"
xcrun clang++ "${flags[@]}" -DMHNET_PROBE_NO_CONSTRUCTOR -framework Foundation \
  -o "$out/probe_host_test" "$here/probe_log.cpp" "$here/mhnet_probe.mm" "$here/test/probe_host_test.mm"
"$out/log_host_test"
"$out/probe_host_test"
