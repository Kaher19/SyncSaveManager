#!/bin/sh
# Per-user install from a dist folder: binary, bundled Wii app, launcher and icons (no root needed).
set -eu
cd "$(dirname "$0")"
BIN=${BIN:-$HOME/.local/bin}
DATA=${XDG_DATA_HOME:-$HOME/.local/share}
mkdir -p "$BIN" "$DATA/applications" "$DATA/icons"
install -m 755 ../syncsavemanager-desktop "$BIN/"
if [ -f ../wii/boot.dol ]; then mkdir -p "$BIN/wii" && install -m 644 ../wii/boot.dol "$BIN/wii/"; fi
install -m 644 syncsavemanager.desktop "$DATA/applications/"
cp -r icons/hicolor "$DATA/icons/"
echo "Installed to $BIN; SyncSaveManager is in your app launcher."
