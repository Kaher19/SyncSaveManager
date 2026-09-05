# Implementation Plan: SyncSaveManager V1

Source spec: `spec/capability-map.md`, `spec/design-system.md` and `docs/ecosystem-spec.es.md` (§ numbers refer to it). The per-module `spec/SPEC-<module>.md` files are not written yet; see Open Questions.

## Overview

Two programs that sync Wii save data between a Homebrew Channel console, Dolphin on a PC, and Google Drive. `syncsavemanager-desktop` (Rust) is the hub and makes every decision. `syncsavemanager-wii` (C++, libogc2 + libgui) is a thin client that hashes, transfers and displays. The plan builds one end-to-end save transfer first (PC ↔ Wii, no auth), then adds the sync-state logic, pairing, the Wii GUI, cloud, self-update and the desktop GUI, in capability-map order.

## Architecture Decisions

- **Repo layout:** `syncsavemanager-desktop/` is one Cargo crate with modules (`save`, `server`, `sync`, `pair`, `cloud`, `ui`); split into a workspace only when compile times hurt. `syncsavemanager-wii/` follows §19.3 (`source/{ui,net,nand,sync,i18n}`, `third_party/libgui` submodule, `data/`). Shared fixtures go in `testdata/`.
- **One hash, two implementations, one truth:** `testdata/hash-vectors/` (fixture save dirs + expected hashes) is checked by both `cargo test` and a host-compiled C++ test (`Makefile.host`, plain g++), so Rust/C++ drift is caught without a Wii.
- **Testable C++ without hardware:** everything in `source/sync/` and the protocol parser in `source/net/` stays free of libogc, so it compiles on the host. Only ISFS, sockets and the GUI need Dolphin or a console.
- **Protocol contract** lives in `docs/protocol.md`, owned by `desktop-server` and extended by `sync-engine`, `pairing` and `wii-self-update`. Every change to a command updates that doc and its Rust integration test in the same task.
- **Risky hardware unknowns go first:** NAND write access (IOS/AHB), LAN broadcast from the dev machine (WSL2), and the libogc2 + libgui toolchain are proven in Phase 0 before anything is built on them.
- **The desktop runs headless (CLI/service) until Phase 7.** Every earlier phase is verified with CLI commands and integration tests.
- **Per-module specs:** each phase starts by writing its `spec/SPEC-<module>.md` (short, following the spec skill) and getting human approval before its first task.
- **Testing policy (minimal):** automated tests cover only logic and specific functions: hashing, ID/path validation, the state table, protocol parsing/formatting, HMAC/pairing derivation, and anything that prevents data loss (verify before write). No UI tests, no mocked network or Drive servers, no exhaustive suites. Wii code that can't be proven off-hardware (ISFS, sockets, GUI) gets no automated tests. It is checked by hand once per checkpoint, not per task.
- **Pairing:** X25519 key exchange plus a short on-screen comparison code derived from the exchange transcript (decided). The Wii side uses Monocypher (CC0/BSD-2, GPL-compatible), vendored in `third_party/monocypher/`. The secret never crosses the network.
- **Autonomous build run (approved 2026-12-06):** module specs are written at the start of each phase and the run continues, with the specs reviewed at the end. The run continues past hardware checkpoints and records 🎮 checks as pending for one console session. Approved dependencies: tokio, sha2, hmac, serde/serde_json, x25519-dalek, keyring, notify, sysinfo, zip, reqwest + oauth2, eframe/egui + tray-icon; Monocypher (vendored); Space Grotesk font (OFL); resvg (tooling).
- **Test hardware:** one original Nintendo Wii. Wii Mini and vWii are untested in V1.
- **Drive storage:** a visible `SyncSaveManager/` folder with the `drive.file` scope (decided).
- **Design tokens:** both UIs load the color/state table from `spec/design-system.md`. No hex values appear anywhere else. Icons are rendered from `assets/brand/*.svg` by one script.

## Commands (to be created in Phase 0; verify there)

```
Desktop tests:     cargo test --manifest-path syncsavemanager-desktop/Cargo.toml
Single test:       cargo test --manifest-path syncsavemanager-desktop/Cargo.toml <name>
Desktop run:       cargo run --manifest-path syncsavemanager-desktop/Cargo.toml -- <subcommand>
Wii build:         make -C syncsavemanager-wii -f Makefile.wii
Wii host tests:    make -C syncsavemanager-wii -f Makefile.host test
```

## Task List

Full task details are in `tasks/todo.md`.

### Phase 0: Risk spikes
- [ ] T1: Wii toolchain + libgui skeleton boots in Dolphin
- [ ] T2: ISFS read/write spike on a real console
- [ ] T3: Desktop crate + UDP broadcast spike from Wii to PC

### Checkpoint 0: hardware path proven (human review)

### Phase 1: save-hash
- [ ] T4: Rust core: ID4↔hex, path validation, canonical hash, test vectors
- [ ] T5: C++ core: SHA-256, canonical hash, path validation against the same vectors

### Checkpoint 1: hashes agree across languages

### Phase 2: desktop-server + wii-client (one save, both directions, no auth)
- [ ] T6: Desktop finds the Dolphin folder and lists saves (CLI)
- [ ] T7: TCP server: LIST / MANIFEST / GET / BYE / ERR + `docs/protocol.md`
- [ ] T8: UDP discovery responder
- [ ] T9: Wii discovers the PC and lists its saves
- [ ] T10: PC → Wii: GET one save into the NAND with SD backup
- [ ] T11: Desktop PUT: verified write with backup and a Dolphin-running guard
- [ ] T12: Wii → PC: PUT one save

### Checkpoint 2: acceptance criteria §12.2 and §12.3 pass on real hardware

### Phase 3: sync-engine
- [ ] T13: State store (H_base) + pure state-table function
- [ ] T14: STATUS / extended LIST / CHECK, plus the Wii state file
- [ ] T15: Wii sync run: safe actions by mode, H_base update, summary

### Phase 4: pairing
- [ ] T16: Desktop pairing: window, key exchange, comparison code, keyring, revoke
- [ ] T17: Wii pairing + mandatory HMAC AUTH on every session

### Checkpoint 3: security criteria (§12.5) pass; sync works Wii ↔ PC from the CLI

### Phase 5: wii-ui
- [ ] T18: Brand asset pipeline: icon.png, meta.xml, state icons from SVG
- [ ] T19: libgui shell: theme, string table, header, main screen on mock data
- [ ] T20: Connection screen wired to the real client on worker threads
- [ ] T21: Pairing, progress and summary screens
- [ ] T22: Conflict and settings screens + shutdown safety during NAND writes

### Checkpoint 4: daily flow (§16.5) works with only the Wiimote

### Phase 6: cloud-drive
- [ ] T23: OAuth desktop + PKCE, token in keyring, `connect` command
- [ ] T24: Upload/download one save: zip, manifest.json, appProperties, MD5
- [ ] T25: Cloud as third replica + triggers + offline queue
- [ ] T26: Optional encryption (can be deferred)

### Checkpoint 5: three-replica states agree (§18.1)

### Phase 7: wii-self-update + desktop-ui
- [ ] T27: Wii self-update via GETAPP with rollback
- [ ] T28: Desktop window + tray: status bar, game list, themes
- [ ] T29: Desktop actions: allow console, connect Drive, modes, revoke, conflicts
- [ ] T30: Desktop packaging: Windows .ico, Linux .desktop + hicolor icons

### Checkpoint 6: all V1 acceptance criteria (§12 and §18.1) pass

## Parallelization

- After Checkpoint 1: desktop tasks (T6–T8, T11) and Wii tasks (T9, T10, T12) can run in parallel once `docs/protocol.md` from T7 is fixed.
- T18–T19 (Wii UI on mock data) can start any time after T1.
- T23–T24 (cloud) only depend on T13 and can run alongside Phases 4–5.

## Risks and Mitigations

| Risk | Impact | Mitigation |
|---|---|---|
| No IOS gives stable NAND write access to `/title/00010000/` | High (kills PC → Wii) | T2 first; try IOS58 + `<ahb_access/>`; record which consoles were tested |
| ISFS owner/permissions wrong on new files, so games can't read the save | High | T2 checks attributes; T10 copies attributes from the existing save dir |
| WSL2's private network blocks the Wii's broadcast | Medium (dev only) | T3 tests it; fall back to mirrored networking or running on Windows directly |
| libgui 2.x API churn | Medium | Pin a tag in the submodule (T1); update deliberately |
| GPL incompatibility (libgui GPL version vs. other code) | Medium | Check libgui's LICENSE in T1; no Savegame Manager GX code; pick C crypto under CC0/BSD (e.g. Monocypher) |
| A half-written save corrupts a game | High | Temp + verify + backup before replace in T10/T11; no exit during NAND writes (T22) |
| Google OAuth verification needed to distribute | Low for personal use | `drive.file` scope; treat distribution as V2 |

## Open Questions

1. Design-system open questions (simplified mark, HBC lockup vector, font) block T18 and T30 only.
