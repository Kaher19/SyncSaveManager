# Spec: desktop-server — V1

Status: approved (autonomous run, review at end)
Depends on: save-hash. Owns the wire protocol: `docs/protocol.md`.

## Objective
Make the Dolphin save folder reachable over the LAN: find Dolphin's user folder, answer discovery, and serve LIST / MANIFEST / GET / PUT so a Wii can copy saves both ways without data loss.

## Behavior
- **Dolphin user folder** (§3.3): `--dolphin-dir <path>` wins (also the only way to point at a portable `User/` folder); otherwise the first existing candidate of: Windows `%USERPROFILE%\Documents\Dolphin Emulator`, `%APPDATA%\Dolphin Emulator`; Linux `$XDG_DATA_HOME/dolphin-emu` (default `~/.local/share/dolphin-emu`), `~/.var/app/org.DolphinEmu.dolphin-emu/data/dolphin-emu` (Flatpak); macOS `~/Library/Application Support/Dolphin`. A candidate counts only if it contains `Wii/`.
- **Saves:** every `Wii/title/00010000/<hex>/data/` whose `<hex>` decodes to a valid ID4. Invalid names are skipped with a warning.
- **App data dir:** `%APPDATA%\SyncSaveManager` on Windows, `$XDG_DATA_HOME/SyncSaveManager` (default `~/.local/share/SyncSaveManager`) elsewhere. Backups go to `<appdata>/backups/<ID4>/<UTC timestamp>/`.
- **PUT:** receive into `<appdata>/tmp/<random>/`, verify every frame hash, the paths and limits, and the whole-save hash, then refuse with 409 if Dolphin is running. Otherwise back up the current `data/` (if any), and swap the new dir in with renames. Any failure before the swap leaves the original untouched. A failure during the swap restores from the backup.
- **Dolphin running:** detected by process name (`Dolphin.exe`, `dolphin-emu`, `dolphin-emu-nogui`, `Dolphin`).
- **Concurrency:** one thread per connection; PUTs are serialized by a global lock.
- **Commands:** `list` prints the saves; `serve` runs discovery + TCP; `listen` is the T3 debug tool.

## Tech Stack
Rust std threads and sockets (no async runtime needed at this scale), `sha2`, `sysinfo` for process detection.

## Commands
```
cargo run --manifest-path syncsavemanager-desktop/Cargo.toml -- list [--dolphin-dir DIR]
cargo run --manifest-path syncsavemanager-desktop/Cargo.toml -- serve [--dolphin-dir DIR]
cargo test --manifest-path syncsavemanager-desktop/Cargo.toml
```

## Project Structure
`src/save/dolphin.rs` (folder detection, save listing), `src/save/backup.rs`, `src/server/{mod,proto,discovery,put}.rs`, `src/main.rs` (CLI).

## Testing Strategy
Logic only: candidate selection, protocol line parsing/formatting, one LIST+GET round trip, PUT aborting on a bad hash or path, and the backup being made. No mocks of Dolphin; the Dolphin-running refusal is checked by hand.

## Boundaries
- Always: validate ID, paths, limits and hashes before writing anything; back up before replacing.
- Never: write into Dolphin's folder while Dolphin runs; follow symlinks.

## Success Criteria
- `list` shows real Dolphin saves with correct hashes.
- A Wii (or a test client) can LIST and GET, and a PUT replaces a save with a backup left behind.
- A bad frame never changes anything on disk.

## Open Questions
- Retention policy for backups (§6.4 says configurable, "last N"). V1 keeps everything; add pruning with the desktop UI.
