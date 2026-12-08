# Design System: SyncSaveManager — V1 (DRAFT, awaiting approval)

Cross-cutting visual contract for `wii-ui` and `desktop-ui` (see `capability-map.md`). Both UIs must show the same states with the same colors, icons and labels (§17 of `docs/ecosystem-spec.es.md`).

Source artwork, in `assets/brand/`:

| File | What it defines |
|---|---|
| `logo-principal.pdf` | Primary logo on its rounded base, wordmark, tagline, 3 core colors |
| `icon-sizes-windows-linux.pdf` | App-icon variants and sizes for Windows and Linux, on light and dark backgrounds |
| `homebrew-icon@4x.png` | Homebrew Channel `icon.png` lockup at 4× (512×192; ships at 128×48) |
| `logo-base.svg` | **Vector source of truth**: the mark on its rounded base (400×400, corner radius 96), as delivered |
| `mark.svg` | Full mark without the base, copied 1:1 from `logo-base.svg` (100×100 viewBox) |
| `mark-small.svg` | Simplified mark (no pads; outline 4, arrows 9 instead of 2.5 and 6). Derived by hand, check against the size sheet |

All PNG and ICO exports are rendered from these SVGs, never by downscaling the PDFs or PNG.

## Brand

- **Name:** SyncSaveManager (one word, camel case). The two-line lockup splits it as "Sync / SaveManager".
- **Tagline:** "Tus partidas guardadas, siempre al día." English (proposed): "Your saves, always up to date."
- **Mark:** an SD-card silhouette (cut top-right corner, three contact pads top-left) in navy with an indigo outline. Inside, an "S" made of two arrows chasing each other: coral on top (clockwise), turquoise on the bottom. It means "saves going both ways". Never redraw, recolor, rotate or separate the arrows from the card.
- **Not affiliated:** no Nintendo logos, fonts or artwork anywhere (§20.4).

## Color tokens

| Token | Hex | Source | Use |
|---|---|---|---|
| `navy` | `#141A3A` | logo sheet | Card fill, primary text on light, Wii app background |
| `turquoise` | `#2DD4BF` | logo sheet | Lower arrow; "up to date" state; primary accent on dark |
| `coral` | `#FF7A59` | logo sheet | Upper arrow; "conflict" state; attention |
| `indigo` | `#5560C9` | SVG | Card outline; "pending" states; focus ring |
| `indigo-light` | `#7C85D5` | sampled from PNG | Indigo on dark backgrounds |
| `contacts` | `turquoise` at 55 % opacity (≈ `#228083` on navy) | SVG | Contact pads only |
| `surface` | `#F1F3F8` | sampled from PNG | Light background |
| `base-tile` | `#E4EAFF` | SVG | Rounded base behind the icon on Linux and on the logo sheet |
| `muted` | `#8A8E9F` | sampled from PNG | Secondary text; "unverified" and "no cloud" states |

Values marked "SVG" or "logo sheet" are exact. Values marked "sampled" come from rendered pixels.

Contrast: turquoise and coral are **not** readable as text on `surface`. On light backgrounds use them only for icons and fills, with `navy` text next to them. On `navy`, all accents work as text.

## Per-game state styling (replaces the generic colors of §17.2)

| State | Icon | Token | Label (es / en) | Wii list (short, since 1.2.0) |
|---|---|---|---|---|
| Up to date | ✔ | `turquoise` | Al día / Up to date | icon only (Al día / Synced) |
| Pending upload | ↑ | `indigo` (`indigo-light` on dark) | Pendiente de subir / Pending upload | icon only (Subir / Upload) |
| Pending download | ↓ | `indigo` (`indigo-light` on dark) | Pendiente de bajar / Pending download | icon only (Bajar / Download) |
| Conflict | ⚠ | `coral` | Conflicto / Conflict | Conflicto / Conflict |
| Unverified | ? | `muted` | No verificado / Unverified | Sin revisar / Unchecked |
| No cloud | ☁✖ | `muted` | Sin nube / No cloud | Sin nube / No cloud |

Always show icon + color, never color alone, and text unless the icon defines itself: an icon whose meaning can't be mistaken without words (✔ done, ↑ up, ↓ down) may stand alone. Every state still has its text one point away (the Wii's row popover and hint bar). The Wii list has little room, so it uses the short column: a shown label is at most 11 characters in es and en (checked by `tests/test_ui.cpp`). The desktop has room and keeps the full labels. State icons are drawn as small PNG/SVG glyphs, not font characters, because libgui fonts may not include them.

## Typography

- The wordmark and the sheet text look like **Space Grotesk** (geometric grotesque, straight-tailed "y"). **Confirm with the designer.** If confirmed: it uses the SIL Open Font License, so it can be bundled as a TTF in both apps (libgui's font renderer and egui).
- Weights: Bold for the wordmark and headings, Regular for body text.

## App icons per platform

Two drawings of the mark:
- **Full:** with contact pads. Used at **48 px and above**.
- **Simplified:** no contact pads, thicker strokes. Used **below 48 px**.

| Platform | Variant | Sizes on the sheet | Notes |
|---|---|---|---|
| Windows `.ico`, tray | No base | 96, 64, 32, 16 | Also needs 24, 48 and 256 for a complete `.ico` (open question) |
| Linux launchers (`.desktop`, hicolor) | Rounded `base-tile` | 96, 64, 48, 32 | Plus `scalable/apps/syncsavemanager.svg` if a vector source exists |
| Linux tray | No base | 32, 16 | Same as the Windows tray |
| Homebrew Channel | Horizontal lockup: mark + two-line wordmark on `surface` | 128×48 (from a 4× master) | `apps/syncsavemanager/icon.png`. HBC requires exactly 128×48 |

Both base variants are shown on light and dark backgrounds on the sheet. The indigo outline keeps the card readable on dark backgrounds, so no separate dark-mode icon is needed.

## Wii UI (libgui) patterns

- **Canvas:** 640×480 (§19.6). App background `navy`, so accents and text read well on a TV.
- **Header:** small mark + "SyncSaveManager" + version on the left. Global cloud status bar (§17.1) on the right.
- **Focus:** a 3 px `indigo-light` ring on the focused element, required because every action must also work with the D-pad (§19.6).
- **Buttons:** primary button filled `turquoise` with `navy` text; secondary button with an `indigo-light` outline; destructive actions (overwrite a save) use `coral`. At most three actions per screen. Text on a `coral` or `turquoise` button is `navy`.
- **Wii pointer:** libgui's own `player1_point.png`…`player4_point.png` (copied into `syncsavemanager-wii/data/`), one per Wii Remote, drawn over every screen, centered on the cursor and turned with the remote, the way libgui's template does it.
- **Conflict screen:** two cards side by side. The Wii card has a `coral` top edge, the PC/cloud card a `turquoise` top edge. This echoes the two arrows of the mark without giving the colors a fixed meaning elsewhere.
- **Assets:** every UI image is a PNG in `syncsavemanager-wii/data/`. All of them are original art, none taken from the libgui template (§19.2), except the pointer hands above, which the owner chose to reuse.

## Desktop UI patterns

- Light theme on `surface` and dark theme on `navy`, following the OS theme.
- The window and tray use the icons from the table above. The tray uses the simplified mark.
- The same state table, labels and order as the Wii, so screenshots of the two match.

## Success criteria

- Every color in either UI comes from the token table. No other hex values appear in the code.
- Both UIs render the six states with the same icon, color and label.
- The packaged Wii app has a 128×48 `icon.png`. The Windows build has a `.ico`. Linux installs icons into hicolor.
- Every icon under 48 px uses the simplified mark.

## Open questions

1. The full mark and base are vector (`logo-base.svg`). Still missing: an official vector for the **simplified mark** (`mark-small.svg` is my estimate) and for the **HBC lockup** (which needs the font as outlines or embedded).
2. Is the font Space Grotesk?
3. What is the exact hex of the dark sheet background? (It isn't used by any token yet.)
4. Should the Windows `.ico` include 24, 48 and 256 px?
5. Is the English tagline acceptable?
