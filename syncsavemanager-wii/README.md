# syncsavemanager-wii

Homebrew Channel app for SyncSaveManager (C++, devkitPPC + libogc2, GUI via libgui).

## Build

```
git submodule update --init
make -f Makefile.wii
```

Output: `syncsavemanager-wii.dol`. Requires devkitPPC, libogc2 (+ libogc2-libdvm), ppc-freetype, ppc-libpng, ppc-zlib, ppc-libvorbisidec, ppc-libogg, libsmb2 built for libogc2, and `msgfmt`. See libgui's `doc/building.md`.

libgui is consumed as source (`third_party/libgui`, pinned to tag `3.01`). Only its `libgui/` core and `drivers/` are compiled. Its `widgets/`, template screens and template art are not used (spec/design-system.md).

## License

- **libgui** states "Under GPL License" in its README, without a version, and has no LICENSE file (checked at tag 3.01). This is an open question for the upstream author.
- **This app:** proposed `GPL-2.0-or-later`. It stays compatible whether libgui turns out to be GPLv2-only or GPLv3. To be confirmed before the first release.
- No code from Savegame Manager GX is used.
