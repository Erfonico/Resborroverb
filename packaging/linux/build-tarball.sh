#!/usr/bin/env bash
# Usage: build-tarball.sh <version> <artefacts-dir> <output.tar.gz>
set -euo pipefail

VERSION="$1"
ARTEFACTS="$2"
OUT="$3"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
NAME="Resborroverb-$VERSION-linux"

mkdir -p "$STAGE/$NAME"
cp -R "$ARTEFACTS/VST3/Resborroverb.vst3" "$STAGE/$NAME/"
cp "$ROOT/packaging/linux/install.sh" "$STAGE/$NAME/"
cp "$ROOT/LICENSE" "$STAGE/$NAME/"
chmod +x "$STAGE/$NAME/install.sh"

mkdir -p "$(dirname "$OUT")"
tar -C "$STAGE" -czf "$OUT" "$NAME"
echo "Created $OUT"
