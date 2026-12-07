# SyncSaveManager

Keeps your Wii game saves in sync between a Homebrew Channel Wii, Dolphin on your PC, and Google Drive. Unofficial; not affiliated with Nintendo or the Dolphin project.

- **syncsavemanager-desktop** (Rust, Windows/Linux): the hub. It reads Dolphin's saves, talks to the Wii over your LAN and to Google Drive, decides every game's state, and backs up before overwriting anything.
- **syncsavemanager-wii** (Homebrew Channel app): shows each game's state and copies saves on request. It never talks to the internet.

Saves are compared by content hash; conflicts are never resolved automatically.

## Install

1. **Wii:** copy `apps/syncsavemanager/` (from `dist/sd/`) to the root of your SD card.
2. **PC:** run `syncsavemanager-desktop` (Windows: the `.exe` in `dist/windows/SyncSaveManager/`; Linux: `dist/linux/packaging/install.sh`). Keep the `wii/` folder next to it: that's how the Wii app updates itself.

## First run (no typing on the Wii)

1. On the PC, click **Connect Google Drive** and sign in (optional; without it, saves sync Wii ↔ PC only).
2. Click **Allow new console**, open SyncSaveManager on the Wii, and press **2**.
3. Check that both screens show the same 6-digit code, then click **Approve**.

After that, opening the app on the Wii syncs it. The sync mode (Automatic / Ask first / Backup only) is set on the PC.

## Backups and rollback

- PC: `<app data>/SyncSaveManager/backups/<ID4>/<date>/` (Windows `%APPDATA%`, Linux `~/.local/share`).
- Wii: `apps/syncsavemanager/backups/<ID4>/<date>/` on the SD card.
- Wii app update gone wrong: on the SD card, rename `apps/syncsavemanager/boot.dol.bak` to `boot.dol`.

## Build

- Desktop: `cargo build --release` in `syncsavemanager-desktop/`. Google Drive needs your own OAuth "Desktop app" client: copy `oauth.env.example` to `oauth.env` (git-ignored) and fill it in.
- Wii: `make -C syncsavemanager-wii -f Makefile.wii` (devkitPPC + libogc2; libgui is a submodule).
- Everything into `dist/`: `scripts/package.sh`. Icons and theme: `scripts/render-assets.sh`, `scripts/gen-theme.py`.

## License

The Wii app is GPL (it links libgui). Space Grotesk is under the SIL Open Font License (`assets/brand/fonts/OFL.txt`).
