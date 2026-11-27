
#!/usr/bin/env bash

set -euo pipefail

REPO="https://github.com/hrydgard/ppsspp.git"
DEST="multiplayer/references/ppsspp"

COMMIT="454387f4a924164475cdc289d389fe8e4373039f"

if [ -z "$COMMIT" ]; then
    echo "Failed to resolve upstream commit."
    exit 1
fi

BASE="https://raw.githubusercontent.com/hrydgard/ppsspp/$COMMIT"

FILES=(
    "LICENSE.TXT"
    "Core/HLE/proAdhocServer.cpp"
    "Core/HLE/proAdhocServer.h"
    "Core/HLE/proAdhoc.cpp"
    "Core/HLE/proAdhoc.h"
    "Core/HLE/sceNetAdhoc.cpp"
    "Core/HLE/sceNetAdhoc.h"
    "Core/HLE/sceNetAdhocMatching.cpp"
)

if [ -e "$DEST" ]; then
    echo "Reference directory already exists: $DEST"
    exit 1
fi

TEMP=$(mktemp -d)
trap 'rm -rf "$TEMP"' EXIT

for FILE in "${FILES[@]}"; do
    mkdir -p "$TEMP/$(dirname "$FILE")"

    echo "Downloading $FILE"

    curl --fail --silent --show-error --location \
        "$BASE/$FILE" \
        --output "$TEMP/$FILE"
done

cat > "$TEMP/UPSTREAM.md" <<EOF
# PPSSPP Source Reference

Repository: https://github.com/hrydgard/ppsspp

Commit: $COMMIT

Purpose: MHFU multiplayer interoperability research.

Downloaded files retain their original upstream paths,
copyright notices and applicable licenses.

These files are initially provided as research references
and are not integrated into the MHPatch production build.
EOF

mkdir -p "$(dirname "$DEST")"
mv "$TEMP" "$DEST"

echo ""
echo "PPSSPP reference import complete."
echo "Upstream commit: $COMMIT"
echo "Destination: $DEST"

