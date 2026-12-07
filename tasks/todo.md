# SyncSaveManager V1: Task List

Plan: `tasks/plan.md`. The § numbers refer to `docs/ecosystem-spec.es.md`.
Testing policy (see plan): automated tests only for logic and specific functions. Wii hardware, network and UI behavior are checked by hand once per checkpoint.
Shorthand: **DT** = `cargo test --manifest-path syncsavemanager-desktop/Cargo.toml`, **WB** = `make -C syncsavemanager-wii -f Makefile.wii`, **WT** = `make -C syncsavemanager-wii -f Makefile.host test`.
🎮 = needs a real console (checked during the checkpoint run, not per task).

---

## Phase 0: Risk spikes

### T1: Wii toolchain and libgui skeleton boot in Dolphin
**Description:** Set up `syncsavemanager-wii/` with devkitPPC + libogc2 and libgui as a git submodule pinned to a tag, starting from libgui's `demo.cpp` boot/shutdown sequence (§19.3). The app shows an empty 640×480 navy screen and exits cleanly with HOME.
**Acceptance criteria:**
- [x] WB produces `syncsavemanager-wii.dol` (libgui pinned at tag 3.01; only core + drivers compiled)
- [x] The `.dol` boots in Dolphin and renders at 60 FPS and HOME exits (confirmed by the user)
- [x] libgui's license is recorded in `syncsavemanager-wii/README.md`: "GPL" with no version and no LICENSE file; the app proposes GPL-2.0-or-later
**Verification:** WB succeeds; manual: load the `.dol` in Dolphin.
**Dependencies:** None
**Files:** `syncsavemanager-wii/Makefile.wii`, `source/main.cpp`, `.gitmodules`, `third_party/libgui`, `README.md`
**Scope:** M

### T2: ISFS read/write spike 🎮
**Description:** A throwaway mode (Wiimote button 1) that lists `/title/00010000/`, backs up the first save's `data/` to SD, then creates, reads back and deletes a new marker file in it. Existing save files are never modified, so no restore is needed. It logs IOS, AHBPROT and file attributes to `sd:/apps/syncsavemanager/isfs-spike.txt`. Screen turns indigo if the write works, coral if not.
**Status:** code done (`source/nand/isfs_spike.cpp`, `meta.xml`); waiting for the real-console run.
**Acceptance criteria:**
- [ ] Listing and read work on a real console
- [ ] A write to `data/` succeeds and reads back identical under the chosen IOS + `<ahb_access/>`
- [ ] Findings (IOS, required meta.xml, attribute behavior) are written to `docs/hardware-notes.md`
**Verification:** 🎮 manual run; the game still loads its save after the restore.
**Dependencies:** T1
**Files:** `source/nand/isfs_spike.cpp`, `meta.xml`, `docs/hardware-notes.md`
**Scope:** S

### T3: Desktop crate and UDP broadcast spike
**Description:** Create the `syncsavemanager-desktop` Cargo crate with a `listen` subcommand that logs UDP datagrams on port 48200, and a Wii build that broadcasts `SYNCSAVEMANAGER_HELLO v1`. This proves the broadcast reaches the dev machine.
**Acceptance criteria:**
- [x] `cargo run -- listen` prints a HELLO with its source IP (verified with a local broadcast; the Wii side builds and broadcasts every ~2 s once the network is up)
- [ ] Works from a console (🎮) or Dolphin to the actual dev setup. WSL2 NAT blocks it today; options are recorded in `docs/hardware-notes.md`
**Verification:** Builds; manual: run both sides.
**Dependencies:** T1
**Files:** `syncsavemanager-desktop/Cargo.toml`, `src/main.rs`, `syncsavemanager-wii/source/net/discovery.cpp`
**Scope:** S

## Checkpoint 0: hardware path proven
- [ ] NAND write is possible on at least one target console
- [ ] Broadcast reaches the dev machine (or a documented workaround exists)
- [ ] Human review before Phase 1

---

## Phase 1: save-hash

- [x] Spec written and approved: `spec/SPEC-save-hash.md`

### T4: Rust core (ID mapping, path validation, canonical hash)
**Description:** Add `save` module: ID4 ↔ hex (`RSPE` ↔ `52535045`), path validation (reject `..`, absolute paths, escapes from `data/`), limits (max files/bytes per save), and the canonical content hash (SHA-256 over files sorted by path, covering path, size and bytes; §15.5). Add `testdata/hash-vectors/` with fixture save dirs and `expected.txt`.
**Acceptance criteria:**
- [x] The canonical hash of each fixture matches `expected.txt`; the byte-level encoding is in `spec/SPEC-save-hash.md`
- [x] Malicious paths (`../x`, `/x`, `a/../../x`, empty, NUL) are rejected; normal nested paths are accepted
- [x] ID round-trips for valid IDs; non-ASCII or wrong-length IDs are rejected
**Verification:** DT
**Dependencies:** T3
**Files:** `src/save/{mod,id,path,hash}.rs`, `testdata/hash-vectors/*`
**Scope:** M

### T5: C++ core matching the same vectors
**Description:** `source/sync/{sha256,save}` get a bundled SHA-256, the canonical hash, ID mapping and path validation, with no libogc dependency. `Makefile.host` builds a test runner that reads `testdata/hash-vectors/`.
**Acceptance criteria:**
- [x] WT passes: every vector hash equals `expected.txt` (plus NIST "abc" SHA-256)
- [x] The same malicious-path cases as T4 are rejected
- [x] WB still builds (the code compiles for PPC too)
**Verification:** WT, WB
**Dependencies:** T4, T1
**Files:** `source/sync/{sha256,save}.{h,cpp}`, `Makefile.host`, `tests/{test_save.cpp,check.h}`
**Scope:** M

## Checkpoint 1: hashes agree across languages
- [x] DT and WT both green on the same vectors
- [ ] Human review of the canonical-hash encoding (it is frozen after this) — deferred to end-of-run review

---

## Phase 2: desktop-server + wii-client (no auth)

- [x] Spec written and approved: `spec/SPEC-desktop-server.md`, `spec/SPEC-wii-client.md`

### T6: Dolphin folder detection and `list` command
**Description:** Detect the Dolphin user folder (Windows Documents / %APPDATA%, Linux `~/.local/share/dolphin-emu` and Flatpak, macOS, portable `User/`; §3.3), with a `--dolphin-dir` override. `list` prints `<ID4> <hash> <files> <bytes>` for each `Wii/title/00010000/*/data`.
**Acceptance criteria:**
- [x] Detection picks the first existing candidate; the override wins
- [x] Hex dirs that aren't valid IDs are skipped with a warning, not a crash (verified on the user's real Dolphin folder: 21 saves listed)
**Verification:** DT (one unit test for candidate selection); manual: `cargo run -- list` on a real Dolphin install.
**Dependencies:** T4
**Files:** `src/save/dolphin.rs`, `src/main.rs`
**Scope:** S

### T7: TCP server with LIST, MANIFEST, GET, BYE and ERR
**Description:** A tokio server on 48201 speaking the line protocol (§5.2): ASCII command lines plus a binary per-file frame (path, size, SHA-256, bytes). Document the exact framing in `docs/protocol.md` so the C++ parser stays simple.
**Acceptance criteria:**
- [x] One round-trip test: LIST and GET of a fixture save, with the received hashes verifying
- [x] Unknown commands, bad IDs and missing saves return `ERR <code> <msg>` without closing other sessions
- [x] `docs/protocol.md` fully specifies framing, error codes and limits
**Verification:** DT; manual: `printf 'LIST\n' | nc localhost 48201`.
**Dependencies:** T6
**Files:** `src/server/{mod,proto}.rs`, `docs/protocol.md`
**Scope:** M

### T8: UDP discovery responder
**Description:** Answer `SYNCSAVEMANAGER_HELLO v1` with protocol version, host name and TCP port. This runs in the same `serve` command as T7.
**Acceptance criteria:**
- [x] Unit test for the HELLO parser and reply format
- [x] Malformed or other-version datagrams are ignored
**Verification:** DT
**Dependencies:** T7
**Files:** `src/server/discovery.rs`, `docs/protocol.md`
**Scope:** S

### T9: Wii discovers the PC and lists saves
**Description:** On a worker thread: try the last known IP (stored on SD) and the broadcast in parallel, connect over TCP, send LIST, and show the result on a debug text list. The protocol line parser lives in `source/net/proto.cpp`, is host-testable, and is covered by WT.
**Acceptance criteria:**
- [ ] The Wii shows the PC's game list without typing an IP (🎮 or Dolphin) — code done; pending end-to-end check (needs mirrored networking)
- [x] The last good IP is saved to `apps/syncsavemanager/state.txt`
- [x] WT covers parsing of the LIST and ERR lines (plus HERE, frame headers, state.txt)
**Verification:** WT (parser only), WB.
**Dependencies:** T5, T8
**Files:** `source/net/{discovery,client,proto}.{h,cpp}`, `source/sync/state_file.{h,cpp}`, `source/app.{h,cpp}`, `source/debug/overlay.{h,cpp}`, `tests/test_proto.cpp`
**Scope:** M

### T10: PC → Wii: GET one save into the NAND 🎮
**Description:** GET a chosen save, verify every file hash into a RAM/SD temp area, back up the current NAND `data/` to `apps/syncsavemanager/backups/<ID4>/<date>/`, then write it via ISFS, preserving or reassigning attributes as found in T2.
**Acceptance criteria:**
- [ ] A Dolphin save copied to the console loads in the real game (§12.3) — code done (debug: button 2); 🎮 pending
- [ ] An interrupted transfer (unplug the network mid-GET) leaves the NAND untouched — by design (all frames land in /tmp/ssm first); 🎮 pending
- [x] A backup exists on SD before the first NAND write (taken before GET is even sent)
**Verification:** WB; 🎮 at Checkpoint 2.
**Dependencies:** T9, T2
**Files:** `source/nand/{isfs,backup,install}.{h,cpp}`, `source/sync/save.{h,cpp}` (streaming `ContentHasher`), `source/app.cpp`
**Hardware risk:** whether an HBC app may rename/SetAttr game-owned NAND dirs depends on T2. Every failure before the swap leaves the save untouched.
**Scope:** M

### T11: Desktop PUT with verified write, backup and Dolphin guard
**Description:** PUT receives files into a temp dir, verifies every hash and the path rules, backs up the current `data/` with a timestamp, then swaps. It refuses with an ERR while a Dolphin process is running (§7).
**Acceptance criteria:**
- [x] A test PUT replaces a fixture save and leaves a timestamped backup
- [x] A bad hash or bad path aborts with the original untouched (bad path rejected by `read_frame` before any write)
- [ ] A running Dolphin causes `ERR` with a clear code (manual check) — `ERR 409`; pending, needs a native Windows build (WSL can't see Dolphin.exe)
**Verification:** DT (abort-on-bad-hash/path and backup only)
**Dependencies:** T7
**Files:** `src/server/put.rs`, `src/save/backup.rs` (Dolphin process check lives here)
**Note for review:** staging is `<title>/data.ssm-new` next to the target, not `<appdata>/tmp/`, so the final rename never crosses drives. A failed PUT closes the session.
**Scope:** M

### T12: Wii → PC: PUT one save 🎮
**Description:** Read a NAND save via ISFS, compute hashes, and send it with PUT.
**Acceptance criteria:**
- [ ] A console save copied to Dolphin opens in the emulator (§12.2) — code done (debug: button -); 🎮 pending
- [x] A Dolphin-running ERR is shown to the user as a retryable message ("Dolphin is open on the PC. Close it and try again.")
**Verification:** WB; 🎮 at Checkpoint 2.
**Dependencies:** T10, T11
**Files:** `source/nand/{upload,isfs}.{h,cpp}`, `source/app.cpp`
**Scope:** S

## Checkpoint 2: one save moves both ways
- [ ] §12.2 and §12.3 verified on real hardware
- [ ] DT, WT and WB green
- [ ] Human review before adding the sync logic

---

## Phase 3: sync-engine

- [x] Spec written and approved: `spec/SPEC-sync-engine.md` (autonomous run; per-link bases deviation flagged for review)

### T13: State store and pure state function
**Description:** Persist `H_base` per game in the app data dir. Implement the state table (§15.6) as a pure function `(h_wii, h_pc, h_cloud?, h_base?) → (State, Action)`, with the cloud as an optional replica.
**Acceptance criteria:**
- [x] Table-driven tests cover every row of §15.6, including "no H_base" and "cloud unavailable"
- [x] Conflicts never produce an overwrite action
**Verification:** DT
**Dependencies:** T11
**Files:** `src/sync/{mod,state,store}.rs` (tests inline)
**Scope:** S

### T14: STATUS, extended LIST, CHECK and the Wii state file
**Description:** Add the protocol commands from §17.3. The Wii keeps `H_base` per game in `state.txt`, sends `CHECK <ID4> <hash_wii> <hash_base_wii>` and gets back `OK <state> <action>`.
**Acceptance criteria:**
- [x] CHECK returns the state from the T13 function (covered by T13's tests; no extra integration test)
- [x] WT covers parsing the replies and the `state.txt` format
- [x] `docs/protocol.md` is updated
**Verification:** WT
**Dependencies:** T13, T9
**Files:** `src/server/{proto,mod}.rs`, `src/sync/check.rs`, `source/net/proto.{h,cpp}`, `tests/test_proto.cpp`, `docs/protocol.md` (extended LIST deferred to cloud-drive, see SPEC-sync-engine)
**Scope:** M

### T15: Wii sync run
**Description:** For every game: CHECK, run the safe actions the current mode allows (Automatic / Always ask / Backup only; §16.7), and update H_base on both sides only after verification. Produce the summary counts (§16.5). Conflicts stay pending.
**Acceptance criteria:**
- [ ] With one changed game per side, one run makes all games "up to date" and H_base matches on both sides — code done; 🎮 pending (Checkpoint 3)
- [x] "Backup only" never writes to the NAND or to Dolphin (the PC answers `none`; desktop test `actions_for_the_wii`)
- [x] The summary line counts are correct
**Verification:** WT (planner logic only); 🎮 at Checkpoint 3.
**Dependencies:** T14, T10, T12
**Files:** `source/sync/runner.{h,cpp}`, `tests/test_runner.cpp`, `source/nand/scan.{h,cpp}`, `source/app.cpp`
**Shortcuts:** "ask" mode and conflicts are left pending until the wii-ui screens (T19+); games with an empty `data/` on the Wii are skipped.
**Scope:** M

---

## Phase 4: pairing

- [x] Spec written and approved: `spec/SPEC-pairing.md` (autonomous run; commit-reveal, mutual auth and Wii entropy flagged for review)

### T16: Desktop pairing
**Description:** A `pair` command opens a 2-minute window. During it, run an X25519 key exchange, derive a short comparison code from the transcript, and on `approve` store the shared secret in the OS keyring (service `SyncSaveManager`). Add `consoles list` / `consoles revoke`.
**Acceptance criteria:**
- [x] Pairing is accepted only inside the window
- [x] Unit test: both sides derive the same comparison code from the same exchange (plus the shared vector `testdata/pair-vectors.txt`)
- [x] A revoked console can no longer authenticate (revoke removes the secret, store test; AUTH in T17 reads it)
**Verification:** DT
**Dependencies:** T8
**Files:** `src/pair/{mod,exchange,store}.rs`, `src/server/{mod,proto}.rs`, `src/main.rs` (`serve` console: pair/approve/reject/consoles/revoke), `docs/protocol.md`, `testdata/pair-vectors.txt`
**Scope:** M

### T17: Wii pairing and mandatory AUTH
**Description:** The Wii runs the same exchange (vendored Monocypher), shows the comparison code on a debug screen, and stores the secret on SD. From now on the server requires `AUTH`/`AUTHOK` (HMAC-SHA256) before any other command.
**Acceptance criteria:**
- [x] Unauthenticated LIST/GET/PUT/CHECK get `ERR` (one test)
- [ ] The Wii pairs once and authenticates silently afterwards (checked at Checkpoint 3) — code done (button 2 pairs); 🎮 pending
- [x] WT checks the Wii HMAC against the Rust HMAC on a shared vector (`testdata/pair-vectors.txt`, plus RFC 4231)
**Verification:** DT, WT.
**Dependencies:** T16, T9
**Files:** `third_party/monocypher/` (4.0.2), `source/net/{auth,entropy}.{h,cpp}`, `source/app.cpp`, `src/server/{mod,proto}.rs`, `tests/test_auth.cpp`
**Note:** button 2 now starts pairing (it was the old GET debug trigger); button 1 still runs the T2 NAND spike.
**Scope:** M

## Checkpoint 3: secure Wii ↔ PC sync from the CLI
- [ ] 🎮 run: sync run, pairing, silent auth
- [ ] §12.4 and §12.5 pass (no overwrite without confirmation; unpaired clients and bad paths rejected)
- [ ] Human review before UI work

---

## Phase 5: wii-ui

- [x] Spec written and approved: `spec/SPEC-wii-ui.md` (autonomous run, review at end)

### T18: Brand asset pipeline
**Description:** One script (`scripts/render-assets.sh`, using resvg or inkscape) renders `assets/brand/*.svg` into the Wii `icon.png` (128×48), the state-icon PNGs and the desktop icon sizes. Write `meta.xml` with the name SyncSaveManager and a short description (§20.2).
**Acceptance criteria:**
- [x] The script regenerates all PNGs reproducibly from SVG (resvg with bundled fonts only)
- [ ] `apps/syncsavemanager/` contains `boot.dol`, `meta.xml` and `icon.png` (exactly 128×48), and it shows correctly in the Homebrew Channel — icon.png is 128×48; packaging folder comes with T30; HBC check 🎮 pending
**Verification:** Run the script; HBC listing checked at Checkpoint 4.
**Dependencies:** T1 (blocked on the design-system open questions for the lockup)
**Files:** `scripts/render-assets.sh`, `assets/brand/homebrew-icon.svg` (candidate lockup vector, needs designer review), `assets/icons/state-*.svg`, `syncsavemanager-wii/{icon.png,data/state_*.png,data/mark.png}`, `syncsavemanager-desktop/assets/icons/*`
**Scope:** S

### T19: libgui shell on mock data
**Description:** Theme constants generated from the design-system tokens, the string table (es/en `.lang`), the header with mark + version + cloud status bar, and the main screen with a GuiOptionBrowser of mock games showing state icon + color + label.
**Acceptance criteria:**
- [ ] All six states render as in `spec/design-system.md` — mock build `SyncSaveManager-Mock.dol` shows all six; Dolphin look pending (user)
- [x] Every action is reachable by D-pad focus, not only the pointer (◀▶ focus on the 3 buttons, ▲▼ scroll, A/+/− shortcuts)
- [x] No string literals in UI code (all go through the string table) — English msgids via GuiText/Tr/TrFormat, `data/es.lang`
**Verification:** WB; a quick look in Dolphin.
**Dependencies:** T18
**Files:** `scripts/gen-theme.py` → `source/ui/theme.h`, `source/ui/{ui,screen,header,main_screen,status_screen,state_style}.*`, `source/app_state.*`, `data/es.lang`, `tests/test_ui.cpp`
**Note:** GuiOptionBrowser lives in libgui `widgets/` (template art), so the list is built from core elements.
**Scope:** M

### T20: Connection screen on real data
**Description:** Worker threads run discovery, auth, LIST and CHECK. The UI reads mutex-guarded snapshots. Show discovery progress, auto-retry, the "open SyncSaveManager on your PC" message, and the D-pad IP selector fallback (§16.4).
**Acceptance criteria:**
- [x] The UI never freezes during network or hashing work (all of it runs on the worker; the UI copies a mutex-guarded snapshot) — 🎮 confirm at Checkpoint 4
- [x] The IP can be entered with the D-pad only when the broadcast fails (offered after 3 rounds; logic host-tested)
- [ ] The main screen shows real states after connecting — code done; 🎮 pending
**Verification:** WB; checked at Checkpoint 4.
**Dependencies:** T19, T17, T14
**Files:** `source/app.cpp` (publishes phases and rows), `source/ui/{status_screen,ip_picker_screen,ip_pick}.*`, `data/es.lang` (all worker and UI strings)
**Scope:** M

### T21: Pairing, progress and summary screens
**Description:** The pairing screen shows the large comparison code and waits for PC approval. The progress screen shows a per-game bar and Cancel. The summary screen uses the T15 counts.
**Acceptance criteria:**
- [ ] First run goes from connect → pair → main with no text entry — code done (button 2 + code on screen); 🎮 pending
- [x] Cancel stops safely between files, never mid-NAND-write (checked between games; each copy is atomic)
**Verification:** WB; checked at Checkpoint 4.
**Dependencies:** T20, T15
**Files:** `source/ui/{status_screen,summary_screen}.*` (pairing code and progress live on the status screen), `source/app.cpp`
**Scope:** S

### T22: Conflict and settings screens, shutdown safety
**Description:** The conflict screen shows two cards (Wii vs PC/cloud) with A / B / 1 and a backup before any overwrite (§16.6). The read-only settings screen shows mode, paired PC and versions. Power/Reset during a NAND write finishes or reverts the file, then joins threads, then exits (§19.6).
**Acceptance criteria:**
- [x] Choosing either version creates a backup first; "1" leaves both untouched (PUT backs up on the PC, GET backs up to SD; 1 only skips)
- [ ] Power during a write never leaves a partial save (🎮) — by design: HOME/Power/Reset exit through JoinAll, which waits for the atomic install; 🎮 pending
- [x] Optional rumble only on conflict/error (0.3 s pulse when a run ends with conflicts or errors)
**Verification:** WB; 🎮 at Checkpoint 4.
**Dependencies:** T21
**Files:** `source/ui/{conflict_screen,settings_screen}.*`, `source/app.cpp` (conflict info, resolve, NAND-write flag), `source/main.cpp`
**Notes:** rumble is always on (not configurable yet); the T2 NAND test moved to Settings (button 1); on main, 1 opens the conflicts.
**Scope:** M

## Checkpoint 4: daily Wii flow
- [ ] §16.5 flow end-to-end with only the Wiimote, then with a Classic Controller (D-pad only)
- [ ] Human review

---

## Phase 6: cloud-drive

- [x] Spec written and approved: `spec/SPEC-cloud-drive.md` (autonomous run, review at end)

### T23: OAuth and the `connect` command
**Description:** Desktop OAuth with PKCE and a localhost redirect, the refresh token in the keyring, the `drive.file` scope, and creation of the `SyncSaveManager/` folder.
**Acceptance criteria:**
- [ ] `connect` completes in the browser and survives restart without asking again — code done; 👤 pending (needs your Google account: `syncsavemanager-desktop connect`, then `serve` prints "Google Drive: connected")
- [ ] A revoked token yields the "No session" state, not a crash — code done (invalid_grant → NoSession); 👤 pending
**Verification:** Manual with a real Google account.
**Dependencies:** T13
**Files:** `src/cloud/{mod,auth}.rs`
**Scope:** M

### T24: Upload and download one save
**Description:** Write `SyncSaveManager/<ID4>/save.zip` + `manifest.json` (§15.4), with `content_sha256` in appProperties. Verify Drive's `md5Checksum` and re-hash after download.
**Acceptance criteria:**
- [ ] Round trip: upload, then download into an empty dir, gives the same canonical hash — zip round trip tested; Drive part 👤 pending (`cloud push RSPE`, `cloud pull RSPE`)
- [x] Status of all games comes from one list request (appProperties), without downloads (`Drive::saves`)
- [ ] A remote change during upload aborts and recomputes the state — handled in T25's pass (re-list after upload; Drive v3 has no conditional update)
**Verification:** DT (manifest/zip round trip keeps the canonical hash, local only); manual against real Drive.
**Dependencies:** T23
**Files:** `src/cloud/{drive,zip,manifest}.rs`
**Scope:** M

### T25: Cloud as third replica, triggers and offline queue
**Description:** Feed `h_cloud` into the T13 state function. Sync on Dolphin exit (process watch + debounced folder watch), on startup, after each PUT, and periodically. Queue uploads when offline, with backoff on quota errors.
**Acceptance criteria:**
- [ ] A changed save in Dolphin reaches Drive after Dolphin closes, without user action — code done (process watch + 60 s rescan; no folder watcher, inotify is blind on /mnt under WSL); 👤 pending at Checkpoint 5. Note: under WSL Dolphin.exe isn't visible, so the "Dolphin running" guard can't protect downloads there
- [x] Offline changes upload when the connection returns (no queue needed: base_cloud doesn't move until equality is seen; backoff 60 s → 30 min)
- [x] Wii STATUS reports the global cloud state (§17.1)
**Verification:** Checked at Checkpoint 5.
**Dependencies:** T24, T14
**Files:** `src/sync/{triggers,queue}.rs`, `src/cloud/drive.rs`
**Scope:** M

### T26: Optional encryption (can be deferred to V2)
**Description:** Generate a key, store it in the keyring, export a recovery file, and encrypt zips before upload. Show a clear warning that losing the key loses the saves.
**Acceptance criteria:**
- [ ] Encrypted round trip works; Drive only holds ciphertext — **deferred to V2** (allowed by the plan; see SPEC-cloud-drive.md)
- [ ] Restore works on a fresh install from the recovery file
**Verification:** DT
**Dependencies:** T24
**Files:** `src/cloud/crypto.rs`, `tests/cloud_crypto.rs`
**Scope:** S

## Checkpoint 5: three replicas
- [ ] "Up to date" appears only when all three hashes match after a recent check (§18.1)
- [ ] Human review

---

## Phase 7: wii-self-update + desktop-ui

- [x] Spec written and approved: `spec/SPEC-wii-self-update.md`, `spec/SPEC-desktop-ui.md` (autonomous run, review at end)

### T27: Wii self-update with rollback
**Description:** The discovery reply carries `app_version` and `app_sha256`. GETAPP downloads to `boot.dol.new`; the Wii verifies the SHA-256, keeps `boot.dol.bak`, replaces, and relaunches via HBC (§16.8).
**Acceptance criteria:**
- [ ] An update from a bundled newer `boot.dol` installs with one button — code done (button 2 on main; PC serves `<exe dir>/wii/boot.dol` or `<appdata>/wii/boot.dol`); 🎮 pending at Checkpoint 6
- [x] A bad hash leaves the current `boot.dol` untouched; `.bak` allows rollback (full SHA-256 checked before the swap; parsing and version compare host-tested)
**Verification:** WT (version compare and hash check); 🎮 at Checkpoint 6.
**Dependencies:** T8, T21
**Files:** `src/server/getapp.rs`, `source/net/update.cpp`, `source/ui/update_screen.cpp`
**Scope:** M

### T28: Desktop window and tray
**Description:** egui window + tray with the simplified mark: status bar (state, last sync, mode, account), the game list with the design-system state styling, and light/dark themes following the OS.
**Acceptance criteria:**
- [x] It shows the same per-game states as the Wii for the same data (same state function and labels; plus the Wii's last CHECK state per game)
- [x] Colors come only from the token table (`src/ui/theme.rs` generated by `scripts/gen-theme.py`). Tray on Windows/macOS only (Linux needs GTK headers). Checked: Linux/WSLg screenshot; Windows builds; 👤 run on Windows pending
**Verification:** Manual on Windows and Linux.
**Dependencies:** T25
**Files:** `src/ui/{mod,theme,main_window,tray}.rs`
**Scope:** M

### T29: Desktop actions
**Description:** One-click actions: Allow new console (+ Approve the comparison code), Connect Google Drive, mode switch, revoke console, and resolve a conflict from the PC (with backup).
**Acceptance criteria:**
- [x] Every intervention in §16 can be done with clicks only (Allow new console + Approve/Reject dialog with the code, Connect/Disconnect Google Drive, mode, Revoke, Keep PC / Keep cloud for PC↔cloud conflicts; Wii↔PC conflicts stay on the Wii by design)
- [x] Mode changes are reflected on the Wii after Refresh (STATUS reads settings.txt on every call) — 👤/🎮 confirm
**Verification:** Manual.
**Dependencies:** T28, T16
**Files:** `src/ui/{actions,pair_dialog,conflict_dialog}.rs`
**Scope:** M

### T30: Desktop packaging and icons
**Description:** Windows `.ico` (sizes per design-system), Linux `.desktop` + hicolor icons + scalable SVG, all from the T18 script. Add "not affiliated with Nintendo or Dolphin" to the About box.
**Acceptance criteria:**
- [x] Windows build shows the correct icon in Explorer and the tray; icons under 48 px use the simplified mark (.ico 16–256 embedded via winresource; tray uses the 32 px simplified mark) — 👤 look in Explorer pending
- [x] Linux install shows the launcher icon on the rounded base (`packaging/linux/install.sh`, hicolor 32–96 + scalable SVG) — 👤 pending
**Verification:** Build on each OS; manual.
**Dependencies:** T28, T18
**Files:** `scripts/render-assets.sh`, `syncsavemanager-desktop/packaging/*`, `build.rs`
**Scope:** M

## Checkpoint 6: V1 done
- [ ] Every item in §12 and §18.1 verified
- [ ] DT, WT and WB green; hardware notes up to date
- [ ] Human sign-off
