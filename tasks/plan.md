# Implementation Plan: offline home screen, click sounds, remembered PC IP (1.2.0)

Source spec: spec/SPEC-offline-home-sounds-ip-memory.md

## Overview

Wii only. A Wii that has synced before opens on its game list right away, while the connection runs in the background on a status line: main IP, a 12 s countdown, retries. The app remembers the IPs that worked: the main IP, plus recents shown in the picker, which connect on one click. The IP picker is never offered automatically; it opens from a "Change PC IP" button. State labels get shorter, and states whose icon defines itself show only the icon. Every button click plays an original soft keyboard "thock", repeated while a ▲/▼ is held. The sound is approved by the user before anything else starts.

## Architecture Decisions

- **The sound is synthesized by a checked-in script** (`scripts/gen-click.py`, Python stdlib only: `wave`, `math`, `random`), which writes WAVs for review and the raw PCM for the build. There is no sample source and no new dependency. It is played with libgui's `GuiSound(SOUND::PCM)`.
- **One place plays the click:** the `Screen` helper that already registers every button (`addButton`). A button going to `CLICKED`, or a hold-repeat step, calls `playClick()`. Screens don't play sounds themselves.
- **IP memory is pure logic in a new `source/net/ip_memory.cpp`** (no libogc calls), so it is host-tested: `last_ip` → `main_ip` migration, `recent_ips` push/dedupe/cap 3, the picker filter (≤2, ≠ selected), and the countdown/retry text from elapsed rounds.
- **"Connected" is a snapshot flag** (`pcConnected`), separate from `phase`. The offline home is `Phase::Ready` with `pcConnected = false`. Unpaired / Pairing / BadPc still switch the whole screen.
- **Offline rows reuse the existing NAND scan + hash code**, with state `unverified` ("Unchecked"). No sync logic changes: nothing is decided without the PC.
- **The connect icon** is a new original SVG in `assets/icons/`, rendered by `scripts/render-assets.sh` like the state glyphs.

## Dependency Graph

```
T1 sound gen ──(USER APPROVAL GATE)──► T2 click in app ──► T8 picker recents + scroll repeat
                                                        │
T3 ip_memory (host tests) ──► T4 worker: main_ip, probe, countdown ──► T5 offline home (worker)
                                                                          │
                                                       T6 main status line + disabled actions
                                                       T7 Change PC IP buttons (status, settings)
T9 state labels + rule text (independent of the others, after the gate)
T10 release 1.2.0 (last)
```

## Task List

See `tasks/todo.md` for acceptance criteria per task.

### Phase 0: sound (blocking gate)
- [x] T1: Click sound generator; WAVs for review; iterate until the user approves (approved, round 6)

### ⛔ Gate: the user approves the sound. No other task starts before this.

### Phase 1: click in the app, IP memory
- [x] T2: `click.pcm` in the build; click on every press; hold-repeat clicks in the IP picker
- [x] T3: `ip_memory` module + host tests
- [x] T4: Worker: `main_ip` after AUTH OK, TCP probe first, countdown/retry in the snapshot, no auto picker

### Checkpoint A: host tests, Wii build, the real app in Dolphin connects and stores `main_ip`

### Phase 2: offline home
- [x] T5: Worker publishes the offline list (Unchecked) before connecting, when `base.*` exists
- [x] T6: Main screen status line (connecting / countdown / retry / not found / connected); actions disabled while offline
- [x] T7: "Change PC IP" in Settings, on the first-time search screen, and on the status line

### Checkpoint B: mock `.dol` in Dolphin shows the offline home and the countdown; pointer-only and D-pad-only both work

### Phase 3: picker and labels
- [x] T8: Picker's recent IPs (one-click connect, connect icon, hint); list scroll ▲/▼ auto-repeat with clicks
- [x] T9: Short state labels; icon-only for Synced/Upload/Download; es.lang; rule text in CLAUDE.md and design-system

### Checkpoint C: everything in Dolphin (real + mock); user test on hardware

- [ ] T10: Release 1.2.0

## Risks and Mitigations

| Risk | Impact | Mitigation |
|---|---|---|
| The sound takes many iterations | Schedule | It is the gate by design; the other tasks wait, and nothing is half-built |
| ASND voice limits make rapid repeat clicks glitch | Medium | Restart the same voice instead of stacking; check in Dolphin, then on hardware |
| Hashing the NAND before the PC connects delays the first frame | Medium | Show the list with cached titles first; hashes fill in as they finish (worker-side) |
| A worker race between the offline list and the first CHECK result | Medium | One worker thread owns both, in order; the UI only reads snapshots |
| A `state.txt` from 1.1.0 | Low | Migrate `last_ip` → `main_ip` on load; host test |
| Icon-only states are less clear to new users | Low | The full sentence is always in the popover and the hint bar |

## Open Questions

- None blocking. The sound's character and volume are settled at the T1 gate.
