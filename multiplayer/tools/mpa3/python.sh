#!/bin/sh
# Run MPA with an isolated interpreter and the existing, unmodified ModKit source.
set -eu
MPA_ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
MPA_INTERPRETER=${MPA_PYTHON:-"$MPA_ROOT/multiplayer/local/mpa3/venv/bin/python"}
MPA_MODKIT=${MODKIT_ROOT:-"$(dirname -- "$MPA_ROOT")/modkit"}
if [ ! -x "$MPA_INTERPRETER" ]; then
    echo "Missing MPA interpreter: $MPA_INTERPRETER. See multiplayer/tools/mpa3/DEPENDENCIES.md." >&2
    exit 2
fi
if [ ! -d "$MPA_MODKIT/packages/mhfu/src/mhfu" ] || [ ! -d "$MPA_MODKIT/packages/ppsspp-debug/src/ppsspp_debug" ]; then
    echo "Missing ModKit source packages under: $MPA_MODKIT" >&2
    exit 2
fi
if [ "$#" -eq 0 ]; then
    echo "Usage: bash multiplayer/tools/mpa3/python.sh SCRIPT.py [arguments...]" >&2
    exit 2
fi
export PYTHONDONTWRITEBYTECODE=1
export PYTHONPATH="$MPA_MODKIT/packages/mhfu/src:$MPA_MODKIT/packages/ppsspp-debug/src${PYTHONPATH:+:$PYTHONPATH}"
exec "$MPA_INTERPRETER" -B "$@"
