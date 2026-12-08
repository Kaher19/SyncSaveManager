# Tasks: offline home screen, click sounds, remembered PC IP (1.2.0)

Source spec: spec/SPEC-offline-home-sounds-ip-memory.md

Verification for every task (in `syncsavemanager-wii/`):
- `make -f Makefile.host test`, then `make -f Makefile.wii`.
- Copy the real `.dol` to the Dolphin folder, or the mock build to `SyncSaveManager-Mock`, per CLAUDE.md.

## Phase 0: sound (blocking gate)

- [x] **T1: Click sound, approved by the user.** Approved 2026-12-08 after 6 rounds: round 2 tone + one darker echo at 28 ms, peak 0.7.
  - `scripts/gen-click.py` (stdlib only) synthesizes a soft, low "thock": 38 ms plus one darker echo 28 ms behind (66 ms in all), attack under 2 ms, energy mostly 150–1500 Hz, 16-bit mono 48 kHz.
  - Writes:
    - `click.wav`: one press.
    - `click-hold.wav`: about 1.5 s of held ▲/▼ (a first press, a pause of about 1/3 s, then about 15 clicks/s with ±3% pitch and ±10% volume).
  - Copies both to `Downloads\SyncSavesManager\sound-review\` for listening.
  - **Gate:** the user listens and asks for changes; repeat until they say it's approved. Record the final parameters in the script.
  - *Files: `scripts/gen-click.py`. S (plus iterations)*

**⛔ Nothing below starts until T1 is approved.**

## Phase 1: click in the app, IP memory

- [x] **T2: Click in the app.**
  - `gen-click.py` also writes `syncsavemanager-wii/data/click.pcm`, big-endian as GuiSound expects; check it against libgui's PCM loader.
  - `playClick(float pitch = 1, float vol = 1)` in `ui.cpp`.
  - The `Screen` button helper plays it once when a button is clicked (pointer or D-pad + A). No sound on hover or focus.
  - IP picker ▲/▼: each hold-repeat step clicks, with variation; it stops on release.
  - Acceptance: in Dolphin, every button clicks once; holding ▲ clicks continuously, with no glitch.
  - *Files: `scripts/gen-click.py`, `data/click.pcm`, `source/ui/ui.cpp`/`.h`, `source/ui/screen.h`, `source/ui/ip_picker_screen.cpp`. M*
- [x] **T3: `ip_memory` module.**
  - `migrate(StateMap&)`: `last_ip` → `main_ip`.
  - `remember(StateMap&, ip)`: sets `main_ip` and pushes to the front of `recent_ips`, deduped, at most 3.
  - `recentFor(StateMap&, selected)`: at most 2, never `selected`.
  - `countdownText(roundsElapsed)`: seconds left (12 → 0) and the retry number.
  - Host tests for each, including an empty, a full and a duplicate list.
  - *Files: `source/net/ip_memory.cpp`/`.h`, `tests/test_ip_memory.cpp`, `Makefile.host`, `Makefile.wii` (if sources are listed). S*
- [x] **T4: Worker connection flow.** (The first-time screen's "Change PC IP" button from T7 landed here, replacing the auto button.)
  - `migrate` on load.
  - With `main_ip`: a TCP probe on 48201 first, then broadcast + HELLO rounds.
  - Publish `searchIp`, `secondsLeft` and `retry` each 1 s step.
  - Remove `offerIpPicker` and its auto button.
  - `remember()` only after AUTH OK, not on discovery.
  - Acceptance: with the PC on, `main_ip` is saved after pairing; with an unpaired PC it isn't saved.
  - *Files: `source/app.cpp`, `source/app_state.h`, `source/ui/status_screen.cpp`. M*

**Checkpoint A:** host tests pass, the build is clean, and the real `.dol` in Dolphin connects and writes `main_ip` + `recent_ips` to `state.txt`.

## Phase 2: offline home

- [x] **T5: Offline list from the worker.** (SD is now mounted before the network, so the list shows even with no network.)
  - When `state.txt` has any `base.*`: after the SD mount, scan the NAND, then publish `Phase::Ready` with `pcConnected = false`. Every row is `unverified`, with its cached title and local hash.
  - Then `findPc` runs. After AUTH, the first CHECK updates the rows in place.
  - Unpaired / BadPc / Pairing still take over the full screen.
  - Mock: a variant that starts offline and connects after about 15 s, so the countdown and the retry can be seen.
  - *Files: `source/app.cpp`, `source/app_state.h`, mock data in `source/app.cpp` or `main.cpp`. M*
- [x] **T6: Main screen status line.**
  - Under the header, one line with icon + color + text:
    - "Connecting to PC at IP: x · N s"
    - "· retry n · N s"
    - "PC not found" (coral) + Change PC IP
    - "Looking for your PC..." (no main IP)
    - "PC: name (ip)" (turquoise)
  - Sync all / Refresh / Resolve are dimmed and unclickable while offline, with a hint saying why.
  - es.lang entries for the new strings.
  - *Files: `source/ui/main_screen.cpp`/`.h`, `source/ui/header.cpp`, `data/es.lang`. M*
- [x] **T7: Change PC IP buttons.**
  - On the first-time "Looking for your PC..." screen: a normal button, not pre-focused.
  - In Settings.
  - On the main status line when "PC not found".
  - The picker opens pre-filled with `main_ip` (or the Wii's subnet).
  - *Files: `source/ui/status_screen.cpp`, `source/ui/settings_screen.cpp`, `source/ui/main_screen.cpp`, `source/ui/ip_picker_screen.cpp`, `data/es.lang`. S*

**Checkpoint B:** in Dolphin, the mock `.dol` shows the offline list, the 12 s countdown, "PC not found", "retry 2", and then connected. Pointer-only and D-pad-only both work. No picker pops up by itself.

## Phase 3: picker and labels

- [x] **T8: Picker recents and scroll repeat.**
  - Draw a new connect icon (`assets/icons/connect.svg` → `data/connect.png`, 24 px, via `render-assets.sh`).
  - Under the selector: up to 2 buttons [icon + IP] from `recentFor(state, selected)`, refreshed when the selector changes.
  - One click connects (same as Connect). Hint: "Connect to the PC at x now."
  - Main list ▲/▼ scroll: hold-repeat at the picker's rate, with a click per step.
  - *Files: `assets/icons/connect.svg`, `scripts/render-assets.sh`, `data/connect.png`, `source/ui/ip_picker_screen.cpp`/`.h`, `source/ui/main_screen.cpp`, `source/ui/ui.cpp`, `data/es.lang`. M*
- [x] **T9: State labels.**
  - `state_style`: Synced / Upload / Download are icon-only in the list. Unchecked / Conflict / No cloud keep a label of ≤11 characters (es: Al día, Subir, Bajar, Sin revisar, Conflicto, Sin nube).
  - Popover and hint bar keep the full sentence.
  - Update `test_ui.cpp` with a ≤10-char check on every es/en label, and `es.lang`.
  - Rule text in `CLAUDE.md` (§19.6 line) and `spec/design-system.md`: "icon + color, plus text unless the icon defines itself".
  - *Files: `source/ui/state_style.cpp`/`.h`, `source/ui/main_screen.cpp`, `tests/test_ui.cpp`, `data/es.lang`, `CLAUDE.md`, `spec/design-system.md`. S*

**Checkpoint C:** real and mock `.dol` in Dolphin; the user tests on hardware.

- [ ] **T10: Release 1.2.0.**
  - Update Cargo.toml/lock, `version.h`, `meta.xml` and the README badge, and set the spec to `Status: implemented`.
  - Fold the outcome into `SPEC-wii-ui.md`.
  - Build, then copy the normal, log and mock builds to Dolphin and Downloads.
  - No tag until asked.
  - *XS*
