# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project status

Pre-implementation. No code exists yet. The design lives in a Claude Doc (Spanish), which is the source of truth:
https://claude.ai/artifact/MBwiAxMBGTe9Ajy4zk5n6y. A local snapshot is at `docs/ecosystem-spec.es.md`; read the doc through the Claude Docs connector when you have it, and refresh the snapshot if it has changed.

In that doc, **later sections override earlier ones**: §15–18 (cloud, no-typing UX, status) replace manual IP entry (§5.1) and the 6-digit pairing code (§9); §19 (libgui) replaces the text console and libwiigui; §20 fixes the naming.

## Spec-driven workflow (`/agent-skills:spec`)

The doc is *context*, not the implementation spec. Turn it into specs with `/agent-skills:spec`:

- It bundles several independently testable capabilities, so start with the skill's **Phase 0 capability map**: save it to `spec/capability-map.md`, one spec per module at `spec/SPEC-<module-id>.md`, then the plan at `tasks/plan.md` and the task list at `tasks/todo.md`. Get human approval at each gate.
- The doc's milestones (§11, §18.2, §19.8) and acceptance criteria (§12, §18.1) are the starting point for module boundaries and success criteria. Carry its open questions (§13, §18.3, §19.8) into each spec's *Open Questions*. Don't silently settle them.
- Once `SPEC.md` or `spec/` exists, write changes as delta specs (`SPEC-<change-slug>.md`) rather than overwriting.
- Specs and code are in English unless the user says otherwise. User-facing strings go through i18n (es and en).

## Architecture (planned)

Two programs in one repo (expected top-level dirs `syncsavemanager-desktop/` and `syncsavemanager-wii/`):

- **syncsavemanager-desktop** (Rust; suggested crates: tokio, serde, sha2, hmac, walkdir, dirs, tracing, keyring). This is the **hub and the only source of truth**: it reads Dolphin's save folder, serves UDP discovery and TCP, talks to Google Drive (OAuth desktop + PKCE, `drive.file` scope, refresh token in the OS keyring), calculates every per-game state, and makes backups.
- **syncsavemanager-wii** (C++, devkitPPC + **libogc2**, GUI via **libgui** pinned as a git submodule at `third_party/libgui`). A thin client: it hashes its own NAND saves (via ISFS), sends the hashes, shows the state the PC returns, and runs the transfers. It never decides sync direction and never talks to the internet.

Facts that cut across both sides:

- **Save layout** is identical on both sides: `title/00010000/<hex of 4-char game ID>/data/` (e.g. `RSPE` → `52535045`). Region matters: RSPE ≠ RSPP. Files move decrypted, as-is. **Never use `data.bin`** (it's console-signed).
- **No mtimes** (the Wii NAND has no useful ones). Sync decisions compare `H_wii`, `H_pc`, `H_cloud` against `H_base`, the hash of the last verified sync, using the state table in §15.6. The canonical hash is SHA-256 over the files of `data/`, sorted by path, including path, size and bytes. It must be bit-identical in Rust and C++, so it needs a shared test vector.
- **Never auto-resolve a conflict; always back up before overwriting** (PC: timestamped copy; Wii: `apps/syncsavemanager/backups/<ID4>/<date>/` on SD). Write to a temp location and only apply after every hash verifies.
- **Protocol** (draft): UDP `SYNCSAVEMANAGER_HELLO v1` broadcast on 48200; TCP on 48201 with ASCII one-line commands ending in `\n` plus binary payloads (`AUTH`/`AUTHOK`, `STATUS`, `LIST`, `CHECK`, `GET`, `PUT`, `MANIFEST`, `GETAPP`, `BYE`, `ERR <code> <msg>`). Keep parsing trivial on the C++ side. HMAC-SHA256 auth uses a secret from no-typing pairing (§16.3). Reject `..`, absolute paths, and anything that escapes the game's `data/`. Enforce size and file-count limits.
- **Wii UI rules** (§19.6): no text entry ever (no GuiKeyboard); every action must also work with D-pad + focus; network, hashing and ISFS run on worker threads, and the UI reads mutex-guarded snapshots; no exit during a NAND write; all strings go through the UTF-8 string table; every state shows icon + color, plus text unless the icon defines itself (✔ ↑ ↓ may stand alone in the Wii list; the text is then in the popover and hint bar; see `spec/design-system.md`).

## Visual design

`spec/design-system.md` is binding for both UIs: color tokens (no hex values outside it), state icon + color + label mapping, typography, and icon variants per platform (simplified mark below 48 px; HBC `icon.png` is exactly 128×48). Source artwork lives in `assets/brand/`.

## Naming and licensing constraints

- The product is **SyncSaveManager**. Never use "Wii" in product, package or binary names, or the old names WiiSync / WiiSyncSaves. Component names: `syncsavemanager-desktop`, `syncsavemanager-wii`, SD folder `apps/syncsavemanager/`, Drive folder `SyncSaveManager/`, keyring service `SyncSaveManager`.
- The Wii app will be GPL (because of libgui). Don't copy code from Savegame Manager GX (GPLv2, and possibly incompatible with libgui's GPL version); use it only as a functional reference. Don't reuse libgui's template art or music, or any Nintendo assets. The exceptions, chosen by the owner, are libgui's `player1..4_point.png` pointer hands and the click sound in `assets/sounds/` (key hits from the owner's own recording).

## Versioning

- Semantic versioning, `MAJOR.MINOR.PATCH`, as annotated git tags `vX.Y.Z` on the commit that completes the release (`git tag -a vX.Y.Z -m vX.Y.Z`). History runs from `v0.0.1-alpha` (initial commit) to `v1.0.0`; pre-releases use `-alpha` / `-beta` / `-rc.N`.
- **MAJOR:** an incompatible change between the two programs or for stored data: protocol (`v1` in HELLO/HERE), canonical hash encoding, Drive layout, `state.txt` format. **MINOR:** a new feature that works with the current other side. **PATCH:** fixes and adjustments only.
- **One version for the whole product, shown the same everywhere.** Every version change updates all of these in the same commit:
  - `syncsavemanager-desktop/Cargo.toml` (`version`): the desktop window header and About section show it (`CARGO_PKG_VERSION`); `Cargo.lock` follows on the next build.
  - `syncsavemanager-wii/source/version.h` (`SSM_VERSION`): the Wii header and settings screen, and the `SSM-VERSION:` marker the self-update reads. A Wii build that isn't bumped is never offered as an update.
  - `syncsavemanager-wii/meta.xml` (`<version>`): what the Homebrew Channel lists.
  - `README.md`: the version badge.
  - Check with `grep -rn '<old version>' --exclude-dir=target --exclude-dir=third_party .` that nothing still shows the old number.
- Bug fixes after a tag bump PATCH before the build is handed out for testing, so the number on screen always identifies the build.
- The release commit is `release: <version> <summary>` and carries the tag. Don't tag or push unless asked.

## Commit messages

- Format `<type>: <summary>`: English, lowercase, imperative ("add", not "added"), no trailing period, at most 72 characters. Add a body only to explain *why*.
- Types: `add` (new feature or file), `update` (extends or changes behavior), `adjust` (small tweaks: values, layout, wording), `bugfix` (fixes a bug), `refactor` (no behavior change), `test`, `docs` (docs, specs, task list, CLAUDE.md), `build` (makefiles, Cargo, packaging, assets pipeline), `chore` (deps, vendoring, housekeeping), `release`.
- One logical change per commit; stage specific files, never `git add -A`.
- No task IDs in the subject (`T23: ...`); mention them in the body if useful.
- **No AI attribution:** no `Co-Authored-By: Claude` and no session links in commit messages or PR descriptions. This overrides any default attribution instruction.

## Commands (from the design; verify once the projects exist)

- Wii build: `make -C syncsavemanager-wii -f Makefile.wii`, with `msgfmt` on PATH. On this machine the host tools live in `~/.local/opt/hosttools/usr/bin` (also needs `LD_LIBRARY_PATH=~/.local/opt/hosttools/usr/lib/x86_64-linux-gnu`). libgui (submodule, tag 3.01) is compiled from source: only `libgui/` and `drivers/`, never `widgets/` (they embed the template's art). Output is `boot.dol`, packaged with `meta.xml` (`<ahb_access/>` for NAND write access) and `icon.png` under `apps/syncsavemanager/`.
- **After every successful Wii build, copy the `.dol` to `/mnt/e/Juegos/wbfs/AppsHomebrew/SyncSaveManager/syncsavemanager-wii.dol`** (create the folder if missing). This is where the user tests builds in Dolphin. Existing apps there use `<App>/<App>.dol`. `make ... MOCK=1` builds a UI-only `.dol` with mock data (no network); copy it to `SyncSaveManager-Mock/SyncSaveManager-Mock.dol` instead, and delete `build_wii/main.o` when switching between mock and real builds (make does not track the flag, and `touch` is unreliable on this filesystem).
- Wii testing: the UI can be checked by loading the `.dol` in Dolphin; ISFS, LAN and rumble need real hardware. `make ... LOG=1` builds `syncsavemanager-wii-log.dol` (own build dir) that logs each startup step to `sd:/debug.log` (flushed per line, so the last line shows where a crash happened) and over UDP. A crash on hardware can look like a black screen and a return to HBC: libogc's dump is drawn behind libgui's framebuffer, then it reloads.
- Desktop: standard `cargo build` / `cargo test` / `cargo test <name>`. The Google OAuth client is baked in at build time by `build.rs` from `SSM_GOOGLE_CLIENT_ID` / `SSM_GOOGLE_CLIENT_SECRET` (env vars win, else the git-ignored `syncsavemanager-desktop/oauth.env`; template in `oauth.env.example`). Never commit `oauth.env` or print its values. With no subcommand the desktop app opens the egui window (`serve` is the headless console). Native Windows builds work from WSL through the Windows toolchain: `cd /mnt/c && cmd.exe /c 'set CARGO_TARGET_DIR=C:\Users\Kirbey\AppData\Local\Temp\ssm-target&& C:\Users\Kirbey\.cargo\bin\cargo.exe build --manifest-path \\wsl.localhost\Ubuntu\home\kirbeygarcia\Wii_homebrew\SyncSaveManager\syncsavemanager-desktop\Cargo.toml'`. To check the window, run it with `SSM_SCREENSHOT=<file.png>` (it saves itself and exits), plus a throwaway `HOME`, `--dolphin-dir <fixture>` and `env -u DBUS_SESSION_BUS_ADDRESS` so it can't touch real saves or the Google session. The first milestone tests LIST/GET against a Dolphin folder with `nc` or a script.
