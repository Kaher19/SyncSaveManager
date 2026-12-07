# Implementation Plan: game titles from GameTDB and a pointer-first Wii UI (1.1.0)

Source spec: spec/SPEC-game-titles-and-pointer-ui.md

## Overview

Both apps show game titles instead of 4-letter IDs. The desktop downloads GameTDB's `wiitdb.zip`, with each save's `banner.bin` as the offline fallback. The Wii gets titles from the PC with a new `TITLES` command and falls back to its own `banner.bin`. The Wii UI becomes buttons-only: you point and click with A, the D-pad still works, a hint bar describes the button you're on, and a popover shows a row's details.

## Architecture Decisions

- **GameTDB XML is parsed with a small tag scanner**, not an XML crate. We only read a few known tags, and `zip` and `reqwest` are already dependencies.
- **Title lookup is one function, `games::info(id, save_dir)`**: GameTDB first, then `banner.bin`, then the ID. The table and `TITLES` both use it.
- **`TITLES` is stateless**: explicit IDs, in batches of at most 40, to fit `MAX_LINE` (255 bytes). Older peers answer `ERR`, and the Wii then falls back.
- **Only the title is cached in `state.txt`** (`title.<ID4>=`). Publisher, region and year exist only for the session, in `GameRow`.
- **Hint bar:** each `Screen` keeps a list of `(button, hint msgid)` pairs. `tick()` shows the hint of the button that is over or selected. libgui already sets `STATE::SELECTED` for both the IR pointer and D-pad focus.

## Task List

See `tasks/todo.md` for acceptance criteria per task.

### Phase 1: titles on the desktop
- [x] T1: `banner.bin` title decode (desktop)
- [x] T2: GameTDB XML parse into ID4 → GameInfo
- [ ] T3: GameTDB download and 30-day cache, with the `games::info` lookup
- [ ] T4: Desktop table with title and details columns, plus Pair wording

### Checkpoint A: `cargo test`, Windows build, screenshot of the table

### Phase 2: titles on the Wii
- [ ] T5: `TITLES` command on the server, and `docs/protocol.md`
- [ ] T6: Wii `banner.bin` decode, with the title in `GameRow`
- [ ] T7: Wii requests `TITLES`, parses the reply and caches it in `state.txt`

### Checkpoint B: host tests, Wii build, Dolphin mock shows titles

### Phase 3: pointer-first Wii UI
- [ ] T8: Button helper without key glyphs, plus the hint bar; main screen buttons and titles
- [ ] T9: Row popover on the main screen
- [ ] T10: Conflict, status, IP picker, settings and summary screens as buttons only; es.lang

### Checkpoint C: mock `.dol` in Dolphin, everything works with the pointer only and with the D-pad only

- [ ] T11: Release 1.1.0: version everywhere, spec status, artifacts copied

## Risks and Mitigations

| Risk | Impact | Mitigation |
|---|---|---|
| The GameTDB download fails or the site changes | Medium | Keep the old cache; `banner.bin` fallback; nothing blocks on it |
| Titles longer than the Wii row | Low | Ellipsize at a fixed width; the full title is in the popover |
| Wii font lacks glyphs (JP/KO) | Low | Spanish/English locales are Latin; ID fallback |
| libgui hover state on non-button rows | Medium | Rows are invisible `GuiButton`s, so they get over/selected state for free |

## Open Questions (from the spec, not settled here)

- Cover art on the desktop; a manual "update game database" action; titles in scripts the Wii font lacks.
