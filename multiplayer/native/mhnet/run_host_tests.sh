#!/usr/bin/env bash
# Builds and runs the native integration host (macOS) tests against the real MHNet core (all
# sources, including the PDP data plane, which receive-only tests drive with a scripted UDP
# seam) and a scripted PRO server. Usage: run_host_tests.sh [normal|asan|tsan] (default asan).
# Output goes to a temp dir. Host tests do not establish iOS runtime compatibility.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
mhnet="$(cd "$here/../../mhnet" && pwd)"
mode="${1:-asan}"
out="$(mktemp -d "${TMPDIR:-/tmp}/mhnet-native-host.XXXXXX")"
trap 'rm -rf "$out"' EXIT
case "$mode" in
  normal) san=(-fno-sanitize=all) ;;
  asan) san=(-fsanitize=address,undefined) ;;
  tsan) san=(-fsanitize=thread) ;;
  *) echo "usage: $0 [normal|asan|tsan]" >&2; exit 2 ;;
esac
core=()
for f in "$mhnet"/src/*.cpp; do core+=("$f"); done
xcrun clang++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-objc-arc "${san[@]}" \
  -DMHNET_NATIVE_TESTING -DMHNET_NATIVE_NO_CONSTRUCTOR -I"$mhnet/include" -framework Foundation -framework Network \
  -o "$out/native_host_test" "${core[@]}" "$here/../probe/probe_log.cpp" "$here/local_network_probe.cpp" "$here/local_network_probe_apple.mm" "$here/mhnet_native.mm" "$here/hunter/hunter_runtime.mm" "$here/test/native_host_test.mm"
"$out/native_host_test" "${@:2}"
if [[ "${2:-}" == "--diagnostics" ]]; then exit 0; fi
# Portable controller (no Objective-C, no network).
xcrun clang++ -std=c++17 -O1 -g -Wall -Wextra -Werror "${san[@]}" -I"$mhnet/include" \
  -o "$out/local_network_probe_test" "$here/local_network_probe.cpp" "$here/test/local_network_probe_test.cpp"
"$out/local_network_probe_test"
