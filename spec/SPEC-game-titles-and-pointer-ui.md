# Delta spec: game titles from GameTDB and a pointer-first Wii UI — V1.1.0

Status: implemented

Changes `SPEC-wii-ui.md`, `SPEC-desktop-ui.md` and `docs/protocol.md`. MINOR bump: a new protocol command that an older peer can ignore.

## Objective

1. **Wii UI: buttons only.** Every action is an on-screen button you point at with the Wii Remote (IR) and click with A. No more "press 1 / 2 / + / −" instructions or key letters in labels. D-pad + focus keeps working on every button (§19.6 rule).
2. **Hint bar instead of hover tooltips (Wii).** One fixed line above the button row describes whatever button the pointer (or focus) is on: what it does and what happens when you click it. Empty when nothing is pointed at.
3. **Game titles instead of 4-letter IDs**, on both sides, taken from GameTDB (the public WiiTDB database). The Wii list shows state + title + short hash; pointing at a row opens a popover with the details. The desktop table shows the details as columns (like Dolphin), with no hover popover.

## Where titles come from

| Source | Used by | Notes |
|---|---|---|
| `https://www.gametdb.com/wiitdb.zip?LANG=<EN\|ES>` (≈1.7 MB zip, ≈10 MB XML, 5 000+ Wii discs) | Desktop | Downloaded to `<app data>/SyncSaveManager/gametdb/wiitdb.xml` on first run and when older than 30 days, in the background. A failed download keeps the old copy; nothing blocks on it. The site states the data is "for anyone to use in any Wii-related project". |
| `data/banner.bin` of the save itself (title at 0x20, subtitle at 0x60, UTF-16BE, 32 chars each) | Both | Offline fallback: works with no internet, unpaired, and for games GameTDB doesn't list (fan discs, homebrew). Read-only; already part of every save. |
| The 4-letter ID | Both | Last resort. |

- **ID matching:** saves are keyed by ID4, GameTDB by ID6 (`RSPE01`). Use the first `<game>` in file order whose ID starts with the ID4 (official releases come before hacks such as `RMCE02`).
- **Language:** `<locale lang="ES">` when the UI is Spanish, else `EN`; fall back to `EN`, then the `name` attribute.
- **Fields kept per game:** title, region, developer, publisher, release year, genres, players (local / online), age rating. Synopsis and ROM hashes are dropped.
- **The Wii never goes online** (unchanged). It gets titles from the PC.

## Protocol (MINOR)

New command after `AUTH`:

```
> TITLES <ID4> [<ID4> ...]                             (up to 40 IDs: lines are at most 255 bytes)
< OK <n>
< <ID4>\t<title>\t<region>\t<publisher>\t<year>      (n lines, one per requested ID, UTF-8; tabs and newlines stripped from values, "-" when unknown)
```

Stateless: the Wii sends the IDs it has, in batches of 40. An older PC answers `ERR`; the Wii then uses `banner.bin`. Titles are cached in `state.txt` lines `title.<ID4>=<title>` so they show before the PC is found.

## Wii UI changes

- **Main:** rows `state icon · state label · title (ellipsized) · hash[0:8]`. Buttons: `Sync all`, `Refresh`, `Settings`, plus `Resolve conflicts (n)` and `Install update x.y.z` when they apply. Up/Down scrolls (D-pad) and on-screen ▲/▼ buttons scroll for the pointer.
- **Row popover** (pointer over a row, or focus on it): title, ID4 + region, publisher + year, state explained in one sentence, files and size, hash[0:16]. Drawn over the list, never over the hint bar or the buttons.
- **Conflict screen:** title instead of ID; the two cards become buttons ("Keep this Wii's" / "Keep the PC's"); `Decide later` button.
- **IP picker:** ▲/▼ buttons over each octet, `Connect` and `Back` buttons.
- **Status / pairing:** `Enter the PC's IP` button replaces "Press A to enter…"; `Pair` button (already there) loses the "2".
- **Hint bar:** y≈392, muted 14 px, one line, translated. Every button gets a hint string.
- B stays as "back" on secondary screens (convenience, also shown as a `Back` button).

## Desktop UI changes

- Table columns: State · Title (ID4 + region muted under it) · Publisher · Year · Genre · Players · SHA-256 · Wii (last check) · actions.
- "Waiting for a Wii: press 2 on it to pair." → "…click Pair on it."
- Footer line: "Game data: GameTDB" with the database date.

## Success criteria

- All 36 real games on the test Wii show a GameTDB title on both sides; `WFSF` shows its `banner.bin` title.
- With the PC unreachable, the Wii list still shows titles (cache or banner).
- No Wii screen mentions a key other than A/B; every action can be done with the pointer only, and with the D-pad only.
- Hint bar text changes when pointing at each button; row popover appears on pointer-over.
- Host tests: GameTDB parsing (ID4 match, locale fallback), `banner.bin` decode, `TITLES` round trip.

## Open Questions

- Should the desktop also show cover art (GameTDB has it, larger download)? Not in this change.
- Refresh interval (30 days) and a manual "update game database" action.
- Titles in scripts the Wii font lacks (Japanese/Korean) fall back to the ID: acceptable?
