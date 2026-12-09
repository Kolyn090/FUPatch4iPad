#!/usr/bin/env bash
# Builds and runs the Phase 1 original-game behavioural harness (HARNESS.md): the real MHNet runtime
# for the iPad, and each hunter's original QuestNet code under Unicorn. Needs Unicorn (Homebrew) and
# the local game images in multiplayer/local (gitignored). Usage: run_original_harness.sh [scenario] [--verbose]
# Artifacts (MHNet diagnostic log, configurations) go to multiplayer/local/harness/<UTC stamp>/ and are
# never deleted.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
native="$(cd "$here/../.." && pwd)"
mhnet="$(cd "$native/../../mhnet" && pwd)"
local_dir="$(cd "$native/../../local" && pwd)"
unicorn="${UNICORN_PREFIX:-$(brew --prefix unicorn 2>/dev/null || echo /usr/local/opt/unicorn)}"
mkdir -p "$local_dir/harness"
out="$(mktemp -d "$local_dir/harness/build-XXXXXX")"
core=()
for f in "$mhnet"/src/*.cpp; do core+=("$f"); done
xcrun clang++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fno-objc-arc \
  -DMHNET_NATIVE_TESTING -DMHNET_NATIVE_NO_CONSTRUCTOR -I"$mhnet/include" -I"$here" -I"$unicorn/include" \
  -framework Foundation -framework Network -L"$unicorn/lib" -lunicorn -Wl,-rpath,"$unicorn/lib" \
  -o "$out/original_harness" "${core[@]}" "$native/../probe/probe_log.cpp" "$native/local_network_probe.cpp" \
  "$native/local_network_probe_apple.mm" "$native/mhnet_native.mm" "$native/hunter/hunter_runtime.mm" \
  "$here/guest.cpp" "$here/simnet.cpp" "$here/simpostoffice.cpp" "$here/relay_checks.cpp" "$here/ppsspp_adhoc.cpp" "$here/nodes.cpp" "$here/harness_main.mm"
printf 'harness executable: %s\n' "$out/original_harness"
export MHNET_ORIGINAL_IOS_IMAGE="${MHNET_ORIGINAL_IOS_IMAGE:-$local_dir/ios/MH Unite}"
export MHNET_ORIGINAL_PSP_RAM="${MHNET_ORIGINAL_PSP_RAM:-$local_dir/stage4b46/ram_08804000_09b23c80.bin}"
export MHNET_ORIGINAL_PSP_ELF="${MHNET_ORIGINAL_PSP_ELF:-$local_dir/psp/EBOOT.ELF}"
export MHNET_ORIGINAL_ARTIFACTS="${MHNET_ORIGINAL_ARTIFACTS:-$local_dir/harness}"
if [[ "${1:-}" == "lan" ]]; then
  shift
  for scenario in two native three four psp_first ipad_first disconnect control; do "$out/original_harness" "$scenario" "$@"; done
elif [[ "${1:-}" == "internet" ]]; then
  shift
  for scenario in relay_protocol relay relay_window_master relay_window_120 relay_p2p_nat relay_mhnet_two relay_mhnet_three relay_mhnet relay_mhnet_window relay_mhnet_dns; do "$out/original_harness" "$scenario" "$@"; done
elif [[ "${1:-}" == "all" ]]; then
  shift
  for scenario in two native three four psp_first ipad_first disconnect control relay_protocol relay relay_window_master relay_window_120 relay_p2p_nat relay_mhnet_two relay_mhnet_three relay_mhnet relay_mhnet_window relay_mhnet_dns; do "$out/original_harness" "$scenario" "$@"; done
else
  "$out/original_harness" "$@"
fi
