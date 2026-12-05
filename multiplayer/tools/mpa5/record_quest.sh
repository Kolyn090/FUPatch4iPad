#!/bin/sh
# Operator-run only. Does not launch PPSSPP or drive gameplay.
set -eu
cd "$(dirname "$0")/../../.."
if [ "$#" -gt 2 ]; then
    echo 'Usage: bash multiplayer/tools/mpa5/record_quest.sh [DEBUGGER_PORT [STORAGE_MIB=256]]' >&2
    exit 2
fi
if [ "$#" -eq 0 ]; then
    port=$(bash multiplayer/tools/mpa3/python.sh - <<'PYPORT'
from ppsspp_debug import find_debuggers
ports = list(find_debuggers())
if len(ports) != 1:
    raise SystemExit('Need exactly one running PPSSPP debugger; enable it, or pass its confirmed port explicitly.')
print(ports[0])
PYPORT
)
else
    port=$1
fi
storage_mib=${2:-256}
for value in "$port" "$storage_mib"; do
    case "$value" in ''|*[!0-9]*) echo 'Port and storage MiB must be numeric.' >&2; exit 2;; esac
done
if [ -z "$port" ] || [ -z "$storage_mib" ] || [ "$port" -lt 1 ] || [ "$port" -gt 65535 ] || [ "$storage_mib" -lt 32 ] || [ "$storage_mib" -gt 8192 ]; then
    echo 'Port range: 1..65535; storage range: 32..8192 MiB.' >&2; exit 2
fi
mkdir -p multiplayer/local/stage4d1
recording_root=$(mktemp -d "$PWD/multiplayer/local/stage4d1/continuous-XXXXXX")
exec bash multiplayer/tools/mpa3/python.sh multiplayer/tools/mpa5/acquire.py \
  --live --continuous --allow-owned-resume --allow-original-restoration \
  --port "$port" --game-version 1.01 --recipe quest-dissolution \
  --storage-mib "$storage_mib" --samples 32 --packets 128 --bytes 65536 \
  --output "$recording_root/session"
