# Tasks: game titles from GameTDB and a pointer-first Wii UI (1.1.0)

Source spec: spec/SPEC-game-titles-and-pointer-ui.md

Verification for every task:
- Desktop: `cargo test` (in `syncsavemanager-desktop/`) plus the Windows build.
- Wii: `make -f Makefile.host test` plus `make -f Makefile.wii` (in `syncsavemanager-wii/`).

## Phase 1: titles on the desktop

- [x] **T1: Desktop reads a title from `banner.bin`.** `save::banner::title(bytes) -> Option<String>`: magic `WIBN`, UTF-16BE at 0x20 (32 units), trimmed at NUL; subtitle at 0x60. Tests: a fixture banner, a short or garbage file → None. *Files: `src/save/banner.rs`, `src/save/mod.rs`. S*
- [x] **T2: GameTDB XML parse.** `games::tdb::parse(xml, lang) -> HashMap<ID4, GameInfo{title, region, developer, publisher, year, genres, players, online_players, rating}>`. Keeps the first `<game>` per ID4; locale is `lang`, then EN, then the `name` attribute. Tests: a fixture with RSPE01 plus an RMCE02 hack after RMCE01, a missing ES locale, and an empty field. *Files: `src/games/mod.rs`, `src/games/tdb.rs`, `src/main.rs` (mod). M*
- [x] **T3: Download, cache and lookup.**
  - A background thread at startup: if `<app data>/gametdb/wiitdb.xml` is missing or older than 30 days, download `wiitdb.zip?LANG=..`, unzip to a temp file and rename it into place. Errors are logged and the old copy is kept.
  - `games::info(id, dolphin save dir)`: GameTDB → `banner.bin` → ID.
  - Tests: the staleness decision; lookup order with a fake DB and a fake save.
  - *Files: `src/games/mod.rs`, `src/main.rs`. M*
- [ ] **T4: Desktop table.**
  - Columns: State · Title (ID4 + region muted under it) · Publisher · Year · Genre · Players · SHA-256 · Wii · actions.
  - Footer "Game data: GameTDB (date)".
  - The pairing wait text says "click Pair on it".
  - es strings.
  - Check: screenshot with the fixture.
  - *Files: `src/ui/mod.rs`, `src/ui/i18n.rs`. M*

**Checkpoint A:** all desktop tests pass, the Windows build is clean, and the screenshot shows titles.

## Phase 2: titles on the Wii

- [ ] **T5: `TITLES` on the server.**
  - Parse `TITLES <ID4>...` (1–40 valid IDs, else 400). It requires auth.
  - Reply `OK n` plus tab lines; values are stripped of `\t` and `\n`, `-` when unknown.
  - Document it in `docs/protocol.md`.
  - Tests: parse, plus a round trip on the test server.
  - *Files: `src/server/proto.rs`, `src/server/mod.rs`, `docs/protocol.md`. M*
- [ ] **T6: Wii reads `banner.bin`.**
  - `bannerTitle(bytes) -> std::string` (UTF-16BE → UTF-8, NUL-trimmed), as a host test.
  - The scan reads `data/banner.bin` and fills a new `GameRow.title`.
  - *Files: `source/sync/save.cpp`/`.h` (or a new `banner.cpp`), `source/nand/scan.cpp`, `source/app_state.h`, `tests/test_save.cpp`. M*
- [ ] **T7: Wii asks the PC for titles.**
  - After LIST: `TITLES` in batches of 40; parse the lines (host test in `test_proto`).
  - Fill `GameRow.title`, `region`, `publisher` and `year`; cache `title.<ID4>` in `state.txt`.
  - On `ERR`, keep the banner or cached title.
  - The mock build shows titles.
  - *Files: `source/net/proto.cpp`/`.h`, `source/app.cpp`, `tests/test_proto.cpp`. M*

**Checkpoint B:** all host tests pass, the Wii build is clean, and the mock `.dol` shows titles.

## Phase 3: pointer-first Wii UI

- [ ] **T8: Hint bar, and the main screen as buttons.**
  - `button()` drops the key glyph.
  - `Screen::addButton(msgid, hint, ...)` records the hint. `tick` shows the over/selected button's hint at y≈392.
  - Main screen buttons:
    - Sync all, Refresh, Settings.
    - Resolve conflicts (n) and Install update x.y.z, when they apply.
    - ▲/▼ scroll.
  - Rows show the title (ellipsized) instead of the ID.
  - The 1, 2, + and − shortcuts are removed.
  - *Files: `source/ui/ui.cpp`/`.h`, `source/ui/screen.h`, `source/ui/main_screen.cpp`/`.h`. M*
- [ ] **T9: Row popover.**
  - Each row is an invisible `GuiButton`.
  - When it is over or selected, a card shows: title, ID4 + region, publisher + year, a one-sentence state explanation, files + size, and hash[0:16].
  - The card sits over the list, never over the hint bar or the buttons.
  - *Files: `source/ui/main_screen.cpp`/`.h`, `source/ui/state_style.cpp` (state sentence), `tests/test_ui.cpp`. M*
- [ ] **T10: The other screens as buttons only.**
  - Conflict: title instead of ID; "Keep this Wii's" / "Keep the PC's" / "Decide later" buttons.
  - Status: an "Enter the PC's IP" button.
  - IP picker: ▲/▼ per octet, Connect and Back.
  - Settings and summary: no glyphs. B is only "back".
  - es.lang for every new msgid.
  - *Files: `source/ui/conflict_screen.cpp`, `status_screen.cpp`, `ip_picker_screen.cpp`, `settings_screen.cpp`, `summary_screen.cpp`, `data/es.lang`. L (mechanical, same pattern)*

**Checkpoint C:** the mock `.dol` in Dolphin works with the pointer only and with the D-pad only, and no screen mentions 1, 2, + or −.

- [ ] **T11: Release 1.1.0.**
  - Update Cargo.toml/lock, `version.h`, `meta.xml` and the README badge; the spec's `Status: implemented`.
  - Build, then copy the `.dol` and exe to Dolphin and Downloads.
  - *XS*
