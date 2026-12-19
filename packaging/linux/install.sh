#!/usr/bin/env bash
# Installs Resborroverb (VST3) for the current user. No admin rights needed.
#   ./install.sh              install to ~/.vst3
#   ./install.sh --system     install to /usr/lib/vst3 (needs sudo)
#   ./install.sh --uninstall  remove the installed copy
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEST="$HOME/.vst3"
ACTION=install

for arg in "$@"; do
    case "$arg" in
        --system)    DEST="/usr/lib/vst3" ;;
        --uninstall) ACTION=uninstall ;;
        -h|--help)   sed -n '2,6p' "${BASH_SOURCE[0]}"; exit 0 ;;
        *) echo "Unknown option: $arg" >&2; exit 1 ;;
    esac
done

if [ "$ACTION" = uninstall ]; then
    rm -rf "$DEST/Resborroverb.vst3"
    echo "Removed $DEST/Resborroverb.vst3"
    exit 0
fi

mkdir -p "$DEST"
rm -rf "$DEST/Resborroverb.vst3"
cp -R "$HERE/Resborroverb.vst3" "$DEST/"
echo "Installed Resborroverb.vst3 to $DEST"
echo "Rescan plug-ins in your DAW."
