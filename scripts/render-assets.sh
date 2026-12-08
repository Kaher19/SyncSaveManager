#!/bin/sh
# Renders every shipped PNG from the SVG sources (spec/design-system.md). Reproducible: only the
# bundled fonts are used. Needs resvg (`cargo install resvg`).
set -eu
cd "$(dirname "$0")/.."
RESVG=${RESVG:-$(command -v resvg || echo "$HOME/.cargo/bin/resvg")}
FONTS="--skip-system-fonts --use-font-file assets/brand/fonts/SpaceGrotesk-Bold.ttf --use-font-file assets/brand/fonts/SpaceGrotesk-Regular.ttf"
render() { "$RESVG" $FONTS -w "$3" -h "$4" "$1" "$2"; echo "  $2 (${3}x$4)"; }

echo "Homebrew Channel icon:"
render assets/brand/homebrew-icon.svg syncsavemanager-wii/icon.png 128 48

echo "Wii state glyphs:"
for s in up-to-date pending-upload pending-download conflict unverified no-cloud; do
	render "assets/icons/state-$s.svg" "syncsavemanager-wii/data/state_$(echo "$s" | tr - _).png" 24 24
done

echo "Wii connect glyph (recent IPs in the IP picker):"
render assets/icons/connect.svg syncsavemanager-wii/data/connect.png 24 24


echo "Wii header mark:"
render assets/brand/mark.svg syncsavemanager-wii/data/mark.png 40 40

echo "Desktop icons (simplified mark below 48 px):"
mkdir -p syncsavemanager-desktop/assets/icons
for n in 16 24 32; do render assets/brand/mark-small.svg "syncsavemanager-desktop/assets/icons/icon-$n.png" $n $n; done
for n in 48 64 96 128 256; do render assets/brand/mark.svg "syncsavemanager-desktop/assets/icons/icon-$n.png" $n $n; done

echo "Desktop state glyphs (48 px; indigo variants for light backgrounds):"
mkdir -p syncsavemanager-desktop/assets/states
TMP=$(mktemp -d)
for s in up-to-date pending-upload pending-download conflict unverified no-cloud; do
	render "assets/icons/state-$s.svg" "syncsavemanager-desktop/assets/states/$s.png" 48 48
done
for s in pending-upload pending-download; do
	sed 's/#7C85D5/#5560C9/g' "assets/icons/state-$s.svg" > "$TMP/$s.svg" # indigo-light -> indigo
	render "$TMP/$s.svg" "syncsavemanager-desktop/assets/states/$s-light.png" 48 48
done
rm -r "$TMP"

echo "Windows .ico:"
I=syncsavemanager-desktop/assets/icons
python3 scripts/make-ico.py syncsavemanager-desktop/packaging/windows/syncsavemanager.ico $I/icon-16.png $I/icon-24.png $I/icon-32.png $I/icon-48.png $I/icon-64.png $I/icon-96.png $I/icon-256.png

echo "Linux launcher icons (rounded base):"
L=syncsavemanager-desktop/packaging/linux/icons/hicolor
for n in 32 48 64 96; do
	mkdir -p "$L/${n}x$n/apps"
	render assets/brand/logo-base.svg "$L/${n}x$n/apps/syncsavemanager.png" $n $n
done
mkdir -p "$L/scalable/apps"
cp assets/brand/logo-base.svg "$L/scalable/apps/syncsavemanager.svg"
