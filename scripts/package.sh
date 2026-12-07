#!/bin/sh
# Builds release artifacts into dist/:
#   dist/sd/apps/syncsavemanager/   copy to the SD card root (Homebrew Channel app)
#   dist/linux/                     desktop app + bundled Wii app (for self-update) + launcher; run packaging/linux/install.sh
#   dist/windows/SyncSaveManager/   only if a Windows build exists in $WIN_TARGET (see CLAUDE.md for the command)
set -eu
cd "$(dirname "$0")/.."
export PATH="$HOME/.local/opt/hosttools/usr/bin:$PATH" LD_LIBRARY_PATH="$HOME/.local/opt/hosttools/usr/lib/x86_64-linux-gnu"
rm -rf dist && mkdir -p dist/sd/apps/syncsavemanager dist/linux/wii

rm -f syncsavemanager-wii/build_wii/main.o # never ship a MOCK=1 object
make -C syncsavemanager-wii -f Makefile.wii >/dev/null
cp syncsavemanager-wii/syncsavemanager-wii.dol dist/sd/apps/syncsavemanager/boot.dol
cp syncsavemanager-wii/meta.xml syncsavemanager-wii/icon.png dist/sd/apps/syncsavemanager/

(cd syncsavemanager-desktop && cargo build --release -q)
cp syncsavemanager-desktop/target/release/syncsavemanager-desktop dist/linux/
cp dist/sd/apps/syncsavemanager/boot.dol dist/linux/wii/
cp -r syncsavemanager-desktop/packaging/linux dist/linux/packaging

WIN_TARGET=${WIN_TARGET:-/mnt/c/Users/Kirbey/AppData/Local/Temp/ssm-target/release}
if [ -f "$WIN_TARGET/syncsavemanager-desktop.exe" ]; then
	mkdir -p dist/windows/SyncSaveManager/wii
	cp "$WIN_TARGET/syncsavemanager-desktop.exe" dist/windows/SyncSaveManager/
	cp dist/sd/apps/syncsavemanager/boot.dol dist/windows/SyncSaveManager/wii/
fi
find dist -type f | sort
