# Delta spec: offline home screen, click sounds, remembered PC IP — V1.2.0

Status: implemented in 1.2.0; click replaced by the owner's recording in 1.2.1 (pending user test on Dolphin and hardware)

Changes `SPEC-wii-ui.md`, `SPEC-connection-hints-and-close-prompt.md` (Wii part) and `SPEC-game-titles-and-pointer-ui.md` (state labels), plus `spec/design-system.md` (state labels, sound). Wii only; the desktop and the protocol do not change. MINOR bump to 1.2.0: new features, compatible with a 1.1.0 PC.

## Objective

Once a Wii has synced at least once, opening the app should feel like opening a list of your games, not a connection screen. The connection work moves to the background, and the screen stops filling with long text.

1. **Game list first.** After the first successful sync, the app opens on the game list. Connecting to the PC is a secondary status line. A Wii that has never synced keeps today's full-screen "Looking for your PC..." flow.
2. **Remembered PC IP.** The first IP that connects successfully becomes the **main IP**. On later starts the status line reads "Connecting to PC at IP: x.x.x.x" and the app tries that IP first.
3. **IP picker as an option.** The picker no longer pops up on its own after 3 failed rounds. It is a button the user chooses.
4. **Recent IPs in the picker.** Below the IP selector (same size as today), a list shows the **2 most recently used IPs that differ from the one in the selector**.
5. **Shorter state labels, icon first.** The bottom hint bar already explains each button, so state labels on the list shrink and the icon carries the meaning.
6. **Click sounds.** A soft, "creamy" mechanical-keyboard click on every button press. While a hold-to-repeat button is held, the click repeats at the repeat rate, like typing continuously, and stops on release.

## Current behavior (1.1.0)

- `app.cpp:findPc` always shows `Phase::Searching` ("Looking for your PC...") full screen. It tries `state["last_ip"]` plus broadcast every 2 s. After round 3 it sets `offerIpPicker`, which shows "Not found yet?…" and a pre-focused "Enter the PC's IP" button, so pressing A opens the picker ("press A to select IP").
- `last_ip` is saved as soon as discovery finds a PC, before AUTH.
- The game list (`Phase::Ready`) appears only after AUTH and the first `CHECK` round with the PC.
- State labels: "Up to date / Pending upload / Pending download / Conflict / Unverified / No cloud" (es: "Al día / Pendiente de subir / Pendiente de bajar / Conflicto / No verificado / Sin nube").
- No sounds.

## New behavior

### 1. Home screen once synced

- **"Has synced before"** = `state.txt` holds at least one `base.<ID4>` entry (written only after a verified sync).
- If so, after SD mount the worker scans the NAND and publishes `Phase::Ready` right away, without waiting for the PC. Each row shows its cached title (`title.<ID4>`), its local hash and the **Unchecked** state until the PC answers. Nothing is verified yet, so nothing is guessed. Hashing runs on the worker as today. The UI only reads the snapshot.
- A **status line** sits under the header, above the list. It shows icon + color + text, like every other state:
  - Main IP known: "Connecting to PC at IP: 192.168.1.20" (spinner/indigo).
  - No main IP: "Looking for your PC..." (indigo).
  - Connected: "PC: <name> (<ip>)" (turquoise). This replaces today's header PC field.
  - While searching, a **countdown** of 12 s (6 discovery rounds of 2 s): "Connecting to PC at IP: 192.168.1.20 · 12 s", "· 11 s", …
  - When the countdown reaches 0: "PC not found" (coral) plus the **Change PC IP** button (§3). The search keeps going on its own. Each new 12 s cycle restarts the countdown and adds the retry number: "Connecting to PC at IP: 192.168.1.20 · retry 2 · 12 s". "PC not found" and the button stay visible during retries.
- **While not connected:** "Sync all", "Refresh" and conflict resolution are disabled (dimmed, with a hint-bar text saying why). Settings and Change PC IP still work.
- **Once AUTH succeeds:** the normal `CHECK` round runs and the rows update in place, with no screen switch. Unpaired / BadPc / Pairing still take over the full screen, because they need the user.
- **Never synced:** today's full-screen flow, unchanged except for §3.

### 2. Main IP and recent IPs (`state.txt`)

- `main_ip`: set (or replaced) only after **TCP connect + AUTH OK** with that IP. A discovery reply alone doesn't count. This replaces `last_ip`, and an existing `last_ip` is migrated to `main_ip` on first load.
- `recent_ips`: comma-separated, newest first, at most 3, no duplicates. Every IP that reaches AUTH OK is pushed to the front.
- **On start with `main_ip`:** every second, a HELLO to `main_ip` plus the broadcasts. Once per 12 s try, also a TCP probe of `main_ip`:48201 (as the manual-IP path does), so a firewall that drops UDP doesn't hide the PC. The probe comes after the first 1 s round, not before it: a TCP connect to a dead IP can block for many seconds. The status line keeps saying "Connecting to PC at IP: …" until a PC answers.
- An IP chosen in the picker is tried like today. It becomes `main_ip` only if AUTH succeeds.

### 3. IP picker becomes an option

- Remove the automatic offer (`offerIpPicker` after round 3) and its pre-focused button. Nothing appears on its own while connecting.
- A **"Change PC IP"** button is always reachable:
  - in Settings;
  - on the never-synced "Looking for your PC..." screen, as a normal (not pre-focused) button;
  - on the home status line when the PC isn't found.
- The picker opens pre-filled with `main_ip` (or this Wii's subnet if there is none).

### 4. Picker with recent IPs

- The IP selector keeps its current size and position (top part of the screen).
- Below it, a "Recent" list with up to **2** buttons: the newest entries of `recent_ips` that differ from the IP **currently shown in the selector**. The list updates as the selector changes, so it never offers the selected IP.
- Clicking a recent IP **connects to it immediately**, the same as filling the selector and clicking "Connect", with no extra click. Each recent-IP button carries a "connect" icon (a new original glyph: an arrow into a plug/link, `state_*` style, 24 px) next to the address. Its hint-bar text says what happens: "Connect to the PC at 192.168.1.20 now."
- With no qualifying entries, the list area is empty, with no placeholder text.
- Pointer and D-pad + focus both work (§19.6).

### 5. Shorter state labels

**Rule change (§19.6, `CLAUDE.md`, `spec/design-system.md`).** Today: "every state shows icon + color + text". New rule: **every state shows icon + color, and text unless the icon defines itself.** An icon defines itself when its meaning can't be mistaken without words (✓ done, ↑ up, ↓ down). Then the list shows icon + color only. Other icons keep a short label. Every state still has its full sentence in the row popover and in the hint bar, so the text is always one point away.

| State | Icon defines itself? | List shows (EN / ES) | Popover / hint bar |
|---|---|---|---|
| Up to date | yes (✓) | icon only | full sentence |
| Pending upload | yes (↑) | icon only | full sentence |
| Pending download | yes (↓) | icon only | full sentence |
| Conflict | no | Conflict / Conflicto | full sentence |
| Unverified | no | Unchecked / Sin revisar | full sentence |
| No cloud | no | No cloud / Sin nube | full sentence |

- A label that is shown is at most **11 characters** in both languages (10 was the first draft; "Sin revisar" from the approved table is 11). The icon comes first and is the largest element in the state column.
- The popover and the settings legend use the short names too: Synced / Al día, Upload / Subir, Download / Bajar.
- The same short labels apply to summary counts ("%d synced", "%d uploaded", …) only if those overflow (check on screen; don't rename on principle).

### 6. Click sounds

- **The sound** (changed after 1.2.0, by review): real key hits cut from the owner's creamy-keyboard recording by `scripts/gen-click.py --cut`, kept in `assets/sounds/click{,2,3}.wav` (40 ms each, mono, peak 0.7) and shipped as `syncsavemanager-wii/data/click{,2,3}.pcm`. `click` is the press sound the owner picked; `click2`/`click3` are two other hits from the same recording. The synthesized click of 1.2.0 (rounds 1–8) is in git history.
- Plays **on press** (the A-down / click that activates a button), for every button, from both the pointer and D-pad + A. No sound on hover or on focus moves.
- **Hold-to-repeat buttons** (the IP picker's ▲/▼ today, the list scroll ▲/▼): each repeat step plays the click again (today's rate: ~15 steps/s after ~1/3 s). Each repeat plays a random one of the three hits, 0–10% quieter (a 10% boost would clip at full volume) so it sounds like real typing rather than a machine gun. It stops the moment the button is released.
- Playback never blocks the UI thread. If a click is still playing, the next one restarts it or overlaps it, whichever ASND allows without glitches.
- Hold-to-repeat applies to the IP picker's ▲/▼ **and** the list's scroll ▲/▼ (the scroll arrows gain auto-repeat in this change).
- Volume: one fixed moderate level.

**Approval gate.** The sound is the **first task**, and it blocks every other task. I render the click (single and a held-repeat burst) as WAV files you can play on the PC. You listen, ask for changes, and I iterate until you approve it. Only then does it go into `data/click.pcm`, and only then does the rest of this spec start.

## Success criteria

1. A Wii with ≥1 `base.*` entry opens on the game list within the time the NAND scan takes, with no network needed, every row Unchecked. With the PC off, the status line counts 12 → 0 s, then shows coral "PC not found" + Change PC IP, and keeps retrying with "retry 2", "retry 3", ….
2. With `main_ip` set and the PC on, the line reads "Connecting to PC at IP: <main_ip>" and then "PC: <name> (<ip>)", and the rows update without a screen switch.
3. A Wii with no `base.*` behaves exactly as 1.1.0, minus the auto-offered picker.
4. No picker pops up by itself while connecting. The picker opens only from "Change PC IP".
5. `main_ip` changes only after AUTH OK. Discovery of an unpaired PC doesn't change it. A 1.1.0 `state.txt` with `last_ip` keeps working (migrated).
6. The picker's recent list never shows the IP in the selector, never shows more than 2 entries, and updates when the selector changes. One click on a recent IP starts connecting to it; its button shows the connect icon and its hint text says so.
7. Synced / Upload / Download rows show icon + color only. Conflict / Unchecked / No cloud show icon + color + a label of ≤11 characters in es and en. Every state's full sentence is reachable (popover / hint bar). The rule text is updated in `CLAUDE.md` and `spec/design-system.md`.
8. You have approved the click sound (gate) before any other task starts. Every button press clicks once. Holding any ▲/▼ (picker and list scroll) repeats the action and the click at the repeat rate, and stops on release. No sound on hover. No audible glitch in Dolphin.
9. Sync all / Refresh / resolve are disabled while not connected, and their hint text says so.
10. Host tests for `recent_ips` (push, dedupe, cap at 3, filter-by-selected → at most 2), the `last_ip` → `main_ip` migration, and the countdown/retry text (seconds left and retry number from elapsed rounds).
11. Unchanged: the protocol, the desktop, hashing, the backup-before-overwrite rule, no exit during a NAND write.

## Boundaries (deltas)

- Always: the click comes only from the owner's recording, cut by the checked-in script; new strings in `es.lang`; the offline list never lets the user start a transfer.
- Ask first: adding a sound-volume/mute option; making the offline rows show a guessed state rather than "Unchecked"; making any other state icon-only.
- Never: use libgui template sounds (`button_over.pcm`, `button_click.pcm`, …) or any Nintendo sound; save `main_ip` from a discovery reply alone.

## Out of scope (deferred)

- A mute or volume setting (not requested; one fixed level for now).
- Hover sounds.
- Forgetting or deleting entries from the recent-IP list.
- A desktop-side change or showing the Wii's saved IP on the PC.

## Decisions (from review, 2026-12-08)

1. Offline rows show **Unchecked** until the PC answers.
2. Rule: text may be dropped only where the icon defines itself (§5).
3. "PC not found" after a **12 s countdown**; automatic retries show "retry n".
4. A recent IP **connects on one click**, with a connect icon and hint text.
5. The click sound is a **blocking approval gate**: first task, iterated with you until approved.
6. List scroll ▲/▼ also auto-repeat (and click) while held.

## Open questions

- None blocking. To confirm at the sound gate: the character of the click and its fixed volume.
