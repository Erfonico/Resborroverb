#!/usr/bin/env bash
# Builds the macOS installer: AU + VST3 into the system plug-in folders.
# Usage: build-pkg.sh <version> <artefacts-dir> <output.pkg>
set -euo pipefail

VERSION="$1"
ARTEFACTS="$2"
OUT="$3"

STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT

mkdir -p "$STAGE/Library/Audio/Plug-Ins/Components" "$STAGE/Library/Audio/Plug-Ins/VST3"
cp -R "$ARTEFACTS/AU/Resborroverb.component" "$STAGE/Library/Audio/Plug-Ins/Components/"
cp -R "$ARTEFACTS/VST3/Resborroverb.vst3"    "$STAGE/Library/Audio/Plug-Ins/VST3/"

# Ad-hoc signature: required for arm64 binaries to load. Not an Apple Developer ID signature.
codesign --force --deep --sign - "$STAGE/Library/Audio/Plug-Ins/Components/Resborroverb.component"
codesign --force --deep --sign - "$STAGE/Library/Audio/Plug-Ins/VST3/Resborroverb.vst3"

# Make the bundles non-relocatable so an upgrade always replaces the installed copy.
PLIST="$(mktemp -t resb).plist"
pkgbuild --analyze --root "$STAGE" "$PLIST" >/dev/null
python3 - "$PLIST" <<'PY'
import plistlib, sys
path = sys.argv[1]
with open(path, "rb") as f:
    items = plistlib.load(f)
for item in items:
    item["BundleIsRelocatable"] = False
    item["BundleOverwriteAction"] = "upgrade"
with open(path, "wb") as f:
    plistlib.dump(items, f)
PY

mkdir -p "$(dirname "$OUT")"
pkgbuild --root "$STAGE" \
         --component-plist "$PLIST" \
         --identifier com.erfonico.resborroverb \
         --version "$VERSION" \
         --install-location / \
         "$OUT"

echo "Created $OUT"
