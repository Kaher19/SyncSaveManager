# Spec: desktop-ui — V1

Status: approved (autonomous run, review at end)
Depends on: desktop-server, sync-engine, pairing, cloud-drive. Source: ecosystem doc §16.2, §17, §20. Visual contract: `spec/design-system.md`.

## Objective
A window (and, on Windows, a tray icon) that runs everything `serve` runs and replaces its console: every user intervention in §16 is a click.

## Architecture
- `syncsavemanager-desktop` with no subcommand opens the GUI; `serve` stays as the headless console mode. Both start the same pieces in-process (discovery, TCP server, cloud worker) around one `Ctx`. The GUI only reads `Ctx` and calls the same functions the console commands call.
- eframe/egui (glow). The window repaints every second, plus right after each click.
- **Tray:** `tray-icon` on Windows and macOS only: the simplified mark, "Open" and "Quit"; closing the window hides it to the tray. On Linux, closing the window quits. shortcut: Linux tray needs GTK dev headers (not on this machine); add it when packaging for Linux distros.
- **Per-game rows:** for each game on the PC or in the cloud: state icon + color + label (design-system table), ID4, the first 8 hex digits of the PC hash, and the last state the Wii got from `CHECK` (kept in memory in `Ctx`, "—" if no Wii checked this session). The PC state is the state function with `wii` absent, so it uses the same labels as the Wii.
- **Status bar (§17.1):** cloud state, last verified sync ("5 min ago"), mode, and the Google account email. The email comes from `about.get?fields=user(emailAddress)` once per session; it never goes to the Wii.

## Actions (T29)
- **Allow new console:** opens the 2-minute pairing window. When a Wii is waiting, a dialog shows the console name and the 6-digit code with **Approve** / **Reject**.
- **Connect Google Drive / Disconnect:** runs the browser flow on a background thread, then kicks the cloud worker.
- **Mode:** Automatic / Ask / Backup only (writes `settings.txt`). The Wii sees it at its next STATUS (Refresh).
- **Consoles:** list with **Revoke**.
- **Resolve a PC ↔ cloud conflict:** "Keep PC" (upload over the cloud) or "Keep cloud" (back up, then install into Dolphin; refused while Dolphin runs). The new `base_cloud` is set from the fresh listing, as always. Wii ↔ PC conflicts are resolved on the Wii (the PC never writes the Wii).

## Look
- Colors only from `src/ui/theme.rs`, generated from the design-system tokens by `scripts/gen-theme.py` (same script as the Wii's `theme.h`).
- Light theme on `surface`, dark on `navy`, following the OS (`ThemePreference::System`). Text `navy` on light; accents as icons/fills only on light (contrast rule).
- Space Grotesk (OFL) bundled; state glyphs rendered from `assets/icons/state-*.svg` by `scripts/render-assets.sh` (light and dark variants).
- Window icon: the app icon (`assets/icons/icon-*.png`).

## Strings
English and Spanish through a small table (`src/ui/i18n.rs`), language from the OS locale (`LANG` / Windows user locale). shortcut: a Rust match table, not gettext; fine for a few dozen strings.

## Testing
Logic only: the relative-time formatter ("5 min ago") and the language pick. The window itself is checked by hand on Windows (and Linux via WSLg).

## Boundaries
- Always: the same states, colors and labels as the Wii; back up before any overwrite.
- Never: hex values outside the generated theme; resolve a conflict without a click; show the Google email on the Wii.

## Success criteria
- It shows the same per-game states as the Wii for the same data.
- Every intervention in §16 can be done with clicks only; mode changes reach the Wii after Refresh.
- Colors come only from the token table.

## Open Questions
- (design-system Q3) Dark sheet background hex: the dark theme uses `navy`.
- Dolphin folder picker (§16.2) when auto-detection fails: V1 keeps `--dolphin-dir`; a picker needs a file-dialog dependency (`rfd`). Add it?
- Start with the OS / start minimized to tray: not in V1.
