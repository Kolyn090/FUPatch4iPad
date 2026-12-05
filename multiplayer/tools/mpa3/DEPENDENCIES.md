# MPA.3 dependency setup

Use the existing `/usr/local/bin/python3.13`; ModKit requires Python >=3.11.
Python 3.15 was used by the unsuccessful download attempt. Prefer the installed 3.13
interpreter for this isolated environment. Installation is now complete; imports through
`python.sh` passed. The installed versions are recorded in
`multiplayer/local/mpa3/dependency-setup/inventory.json` and `installed.txt`.

Missing modules were checked with `importlib.util.find_spec` in Python 3.13:

| Dependency | ModKit requirement | Local uv.lock version | Purpose |
| --- | --- | --- | --- |
| rabbitizer | >=1.16 | 1.16.2 | `mhfu.mips.Code`: decoding, function/call/constant/switch analysis |
| pyelftools | >=0.31 | 0.33 | `mhfu.eboot.Eboot`: main executable loading |
| websockets | >=15 | 17.1 | Imported by `ppsspp_debug`, through `mhfu.memory` |
| psutil | >=6 | 7.2.2 | Imported by `ppsspp_debug` process helpers |
| simpleeval | >=1.0.8 | 1.0.8 | Remaining declared mhfu runtime, outside selected static imports |
| tomli-w | >=1.2 | 1.2.0 | Remaining declared mhfu runtime, outside selected static imports |
| cattrs | >=26.2.1 | 26.2.1 | Remaining declared mhfu runtime, outside selected static imports |

All seven were absent from the original base interpreter. They are now installed in the venv.
`attrs==26.1.0` and
`typing-extensions==4.16.0` are cattrs' dependencies, also pinned from ModKit's
lockfile. `uv_build==0.11.2` is the local packages'
packaging backend, not an analyzer dependency. Installing only the first three
packages attempted earlier would also miss `ppsspp-debug` distribution metadata:
its `_client.py` evaluates `importlib.metadata.version("ppsspp-debug")` on import.

## Terminal setup

These commands install the declared runtime and both local packages into an isolated
environment. They do not install the entire ModKit workspace, GUI/dev dependencies,
or GPL format packages. The local packages are copied into ignored research storage
before pip packages them, keeping external repositories untouched. Pip's local wheel
packaging is required for real distribution metadata; no game/tool binary compilation
or regression commands are included. The `--only-binary` dependency installation fails
explicitly if compatible dependency wheels are unavailable rather than compiling them.

Run from Terminal with working PyPI access:

```bash
cd /Users/kolynlin/Code/FUPatch4iPad
MPA_ENV="$PWD/multiplayer/local/mpa3/venv"
MPA_SETUP="$PWD/multiplayer/local/mpa3/dependency-setup"
mkdir -p "$MPA_SETUP/tmp" "$MPA_SETUP/pip-cache"
export TMPDIR="$MPA_SETUP/tmp"
export PIP_CACHE_DIR="$MPA_SETUP/pip-cache"
export PYTHONDONTWRITEBYTECODE=1
/usr/local/bin/python3.13 -m venv "$MPA_ENV"
source "$MPA_ENV/bin/activate"
"$MPA_ENV/bin/python" -m pip install --only-binary=:all: \
  -r multiplayer/tools/mpa3/requirements-modkit.txt
MPA_SOURCES=$(mktemp -d "$MPA_SETUP/sources.XXXXXX")
cp -R /Users/kolynlin/Code/modkit/packages/ppsspp-debug "$MPA_SOURCES/ppsspp-debug"
cp -R /Users/kolynlin/Code/modkit/packages/mhfu "$MPA_SOURCES/mhfu"
# The copied LICENSE symlinks point outside these isolated copies. Replace only those copies.
rm "$MPA_SOURCES/ppsspp-debug/LICENSE" "$MPA_SOURCES/mhfu/LICENSE"
cp /Users/kolynlin/Code/modkit/LICENSES/MIT.txt "$MPA_SOURCES/ppsspp-debug/LICENSE"
cp /Users/kolynlin/Code/modkit/LICENSES/MIT.txt "$MPA_SOURCES/mhfu/LICENSE"
"$MPA_ENV/bin/python" -m pip install --no-deps --no-build-isolation \
  "$MPA_SOURCES/ppsspp-debug" "$MPA_SOURCES/mhfu"
"$MPA_ENV/bin/python" -m pip freeze --all > "$MPA_SETUP/installed.txt"
```

The lock versions above are taken from the local checkout, not a claim about current
PyPI availability. The earlier attempt failed on DNS resolution of `pypi.org` before
retrieving any package. The user completed installation with the activation and copied-license
corrections above. Activation makes the venv's `uv-build` executable discoverable during packaging.

## Use the environment afterward

The new launcher uses that venv by default and reads ModKit's original source via
`PYTHONPATH`. Installed package metadata comes from the legitimate local package installs.
It never stubs imports, copies an analyzer implementation, or opens a debugger connection.

Optional import-only dependency check after installation (no analysis or tests):

```bash
bash multiplayer/tools/mpa3/python.sh -c \
  'from mhfu.mips import Code; from mhfu.overlay import Overlay; from mhfu.eboot import Eboot; print("ModKit static imports available")'
```

Run existing MPA Python entry points through the same launcher when work resumes:

```text
bash multiplayer/tools/mpa3/python.sh SCRIPT.py [arguments...]
```

`MPA_PYTHON` overrides the interpreter; `MODKIT_ROOT` overrides the external source root.
MPA.3's entry point is now `discover.py`; see [README.md](README.md). Existing MPA.1/2
entry points can also use the environment without source changes. No replay rebuild
is needed for MPA.3 discovery.

## Resume from existing results

- `multiplayer/local/mpa3/extraction.log`: external extractor completed, reports298 overlays.
- `multiplayer/local/mpa3/overlays/`: extracted MWo3 files; retain and index these on resumption.
- `multiplayer/local/mpa3/dependencies.log`: failed PyPI DNS attempt; retain as blocker evidence.
- `multiplayer/tools/mpa3/AtlasExport.java`: native batch exporter; completed output
  and exact input bindings are cached under `multiplayer/local/mpa3/native-cache/`.
- Existing Ghidra projects/exports under `multiplayer/local/stage3a/`, `stage3d/`,
  `stage4d1/` and `stage4b46/` remain unchanged. Cached functions are reused; newly
  discovered caller functions were exported incrementally with the project read-only.
- Existing MPA.1/2 source and generated results remain intact. No production changes.
- Stage4D.1.2 physical acceptance remains PENDING.

The completed orchestrator validates input profiles and cached overlay boundaries, records
input/source hashes, and reuses unchanged analysis. It does not re-extract DATA.BIN merely
because the environment changed.
