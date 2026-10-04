# Spec: wii-ui — V1

Status: approved (autonomous run, review at end)
Depends on: wii-client, sync-engine, pairing. Source: ecosystem doc §16.4–16.7, §17, §19. Visual contract: `spec/design-system.md`.

## Objective
Replace the debug text log with libgui screens that run the daily flow (§16.5) with no typing: connect, pair once, see every game's state, sync, resolve conflicts. Everything works with just the D-pad and buttons.

## Architecture
- **One worker, one snapshot.** The existing worker thread (`source/app.cpp`) does discovery, auth, hashing, CHECK and transfers. It publishes an `AppSnapshot` (phase, PC name, mode, cloud state, games with state and action, progress, summary, pairing code, last error) behind a `Mutex`. Each frame the UI copies the snapshot and draws it. The UI talks back only through request flags (sync, pair, conflict choice, cancel, IP).
- **Screens** (`source/ui/`), one `GuiWindow` each, switched by the snapshot's phase:
  - `connect`: discovery progress, "open SyncSaveManager on your PC", auto-retry; after 3 failed rounds, offers the IP picker.
  - `ip_picker`: four octets with the D-pad (◀▶ field, ▲▼ value), A to try, B to go back. Last resort only (§16.4).
  - `pair`: the 6-digit code, large, plus "approve it on the PC". A starts pairing, B cancels.
  - `main`: header (mark, name, version, cloud bar §17.1) and a game list (`GuiOptionBrowser`): state icon + color + label, ID4, the first 8 hex digits of the hash. Buttons: Sync all (A), Refresh (+), Settings (−).
  - `progress`: current game, a bar over the games and Cancel (B). Cancel takes effect between games, never during a NAND write.
  - `summary`: the T15 counts. A goes back to main, or to the conflict screen if any conflict is left.
  - `conflict`: two cards (Wii / PC) with size and file count. A = use the Wii's, B = use the PC's, 1 = decide later (§16.6). Either choice backs up the replaced side first.
  - `settings` (read only): mode, paired PC, app version, console ID.
- **Theme:** `source/ui/theme.h` is generated from the design-system token table by `scripts/gen-theme.py`, so no hex values live in hand-written code.
- **Strings:** gettext `.lang` files (`data/lang/en.lang`, `es.lang`) compiled by the Makefile and loaded with `GuiTextTranslator`. UI code passes English msgids; the language follows the Wii's system setting. Worker messages go through the same table.
- **Assets:** `scripts/render-assets.sh` renders `icon.png` (128×48), the state glyphs (24 px, "on dark" variants) and the header mark (40 px) from SVG.

## Input (Wiimote / Classic / GameCube via libgui triggers)
A = confirm/primary · B = back/cancel · 1 = "decide later" (conflict) · + = refresh · − = settings · HOME = exit, except during a NAND write. D-pad moves focus everywhere; the pointer also works.

## Safety (§19.6)
- No exit during a NAND write. HOME, Power and Reset set an exit request. The worker finishes or rolls back the current save (install already swaps atomically), stops at the next boundary, and the app then joins threads and exits.
- Rumble: short pulse on conflict or error only.

## Testing
Pure logic only: snapshot-to-row formatting (state → icon/token/label) and the IP picker's octet stepping, in WT. Screens are checked in Dolphin, and on hardware at Checkpoint 4.

## Boundaries
- Always: icon + color + text for every state; strings through the table; D-pad reachable.
- Never: GuiKeyboard or any text entry; libgui template art or music; Nintendo assets; more than 3 primary actions per screen.

## Success criteria
- First run goes from connect → pair → main using only buttons.
- All six states render as in the design system.
- The UI never freezes during network, hashing or NAND work.

## Open Questions
- (§19.8) Sounds: none in V1 unless we get our own.
- Cover art (GameTDB via the PC, §16.8) is deferred; rows show the ID4 and, later, names from the PC.
- (§19.8) Wii U GamePad support via libwiidrc: not planned.
- HBC lockup: `assets/brand/homebrew-icon.svg` is a candidate vector rebuilt from the 4× PNG and needs designer review (design-system open question 1).
