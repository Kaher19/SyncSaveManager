# Spec: cloud-drive — V1

Status: approved (autonomous run, review at end)
Depends on: sync-engine, desktop-server. Source: ecosystem doc §15, §17.1. Decision: visible `SyncSaveManager/` folder with the `drive.file` scope (tasks/plan.md).

## Objective
Make Google Drive the third replica. Only the PC talks to Google; the Wii only sees the cloud through `STATUS` and the `CHECK` decision (§15.1).

## Auth (T23)
- OAuth "Desktop app" client baked in at build time (`build.rs`, `SSM_GOOGLE_CLIENT_ID` / `_SECRET` from env or the git-ignored `oauth.env`). With no client ID compiled in, the cloud is `disabled` and `connect` explains why.
- `connect` (CLI subcommand and `serve` console command): binds `127.0.0.1:<random port>`, opens the browser (best effort: `xdg-open`, `wslview`, `cmd.exe /c start`, `open`; the URL is always printed), runs the authorization-code flow with PKCE S256 and a random `state`, scope `https://www.googleapis.com/auth/drive.file`, `access_type=offline`, `prompt=consent`. The redirect handler accepts one request, checks `state`, and exchanges the code.
- The refresh token goes to the keyring (service `SyncSaveManager`, user `google:refresh`); fallback `<appdata>/secrets.txt` key `google_refresh` (0600) with a warning, same as pairing. The access token lives only in memory and is refreshed when it expires or on a 401.
- `disconnect` deletes the refresh token.
- Hand-rolled on `reqwest` (blocking, rustls) instead of the `oauth2` crate: the flow is ~60 lines and avoids version coupling between the two crates.

## Drive layout (T24, §15.2, §15.4)
- Root folder `SyncSaveManager/` (found by `appProperties ssm=root`, created if missing). Per game a folder `<ID4>/` (`appProperties ssm=game, game_id=<ID4>`) holding:
  - `save.zip`: the files of `data/` as-is (deflate), paths relative to `data/`. `appProperties`: `ssm=save`, `game_id`, `content_sha256`.
  - `manifest.json`: `schema_version` (1), `game_id`, `content_sha256`, `blob_sha256`, `size` (zip bytes), `file_count`, `updated_at` (UTC ISO 8601), `origin_device` (host name), `revision` (previous + 1).
- **Listing** every game's cloud hash is one request: `files.list` with `q = appProperties has {key='ssm' and value='save'} and trashed=false`, fields `id, appProperties, sha256Checksum, size`.
- **Integrity:** Drive reports `sha256Checksum` for binary files, so the zip is checked with SHA-256 (already a dependency) instead of MD5. Deviation for review: the doc says `blob_md5`; this is `blob_sha256`, which the doc allowed ("a verificar en la implementación").
- **Upload:** resumable upload (works for any size up to the 32 MiB limit): create or update `save.zip`, verify the returned `sha256Checksum` equals the local zip's, then write `manifest.json`. Content hash is set in the same request as the bytes, so the listing never shows a hash for other bytes.
- **Download:** fetch `save.zip`, check its SHA-256 against `sha256Checksum`, unzip in memory with the same path rules as `PUT` (no `..`, no absolute paths, file and byte limits), recompute the canonical hash and require it to equal `content_sha256`. Only then back up and swap into Dolphin (the existing `put::swap_in`).
- `save.zip` changed on Drive between listing and upload (§15.9): Drive v3 has no conditional update, so the PC re-lists after the upload; if the cloud hash isn't the one it uploaded, the game is recomputed on the next pass (and becomes a conflict if needed). shortcut: a narrow race window remains; acceptable for one user per Drive account.

## The cloud as a replica (T25)
- A **cloud worker** thread in `serve` keeps `CloudView` for every game (from the listing) and the global state: `active | disabled | no_session | offline | error`, plus the last verified sync time.
  - `disabled`: no client compiled in or no refresh token. `no_session`: Google refused the refresh token (`invalid_grant`). `offline`: network failure. `error`: anything else (quota, 5xx).
- **PC ↔ cloud pass**, per game with a PC or cloud copy: run the state function with `wii = None`, the PC hash, the cloud view and `base_cloud`.
  - source PC → upload. Source cloud → download into Dolphin, unless Dolphin is running (stays pending) or the mode is `backup_only` (never writes Dolphin). Conflict → nothing, shown as `conflict`.
  - After each action, list again and store `base_cloud` only where PC and cloud are equal (the existing rule).
- **CHECK** uses the worker's current cloud view: `Present(h)` when active, `Unavailable` when offline/error/no_session, `Disabled` when disabled. So a Wii change goes Wii → PC (`put`), then the PC uploads it; a cloud change makes the Wii `wait` until the PC has downloaded it.
- **STATUS** reports the real state: `OK <mode> <cloud_state> <last_sync|->` (last sync as UTC `YYYYMMDD-HHMMSS`).
- **Triggers (§15.7):** on startup; right after each successful `PUT`; when Dolphin goes from running to not running (process poll every 5 s); and every 60 s a rescan of the PC hashes. The rescan replaces a folder watcher: inotify doesn't see changes on WSL's `/mnt/*` drives, where this user's Dolphin folder lives. Deviation for review: no `notify` dependency.
- **Offline queue and backoff:** no separate queue. A change that couldn't upload leaves `base_cloud` where it was, so the next pass finds it pending again. After a failure the interval doubles (60 s → 30 min max) and resets on success.

## Encryption (T26)
Deferred to V2 (the plan allows it). Nothing in the format blocks adding it: an encrypted zip would carry `encryption` in the manifest.

## Structure
`src/cloud/{mod,auth,drive,archive,worker}.rs`. `mod.rs`: the baked-in client and `CloudState`. `auth.rs`: PKCE, browser flow, token storage and refresh. `drive.rs`: the Drive REST calls. `archive.rs`: zip + manifest (pure). `worker.rs`: the pass and triggers.

## Testing
- PKCE challenge against RFC 7636 appendix B; the authorization URL contains the required parameters.
- Zip round trip keeps the canonical hash; unzip rejects `..`, absolute paths and over-limit archives.
- The PC ↔ cloud pass planner (which action for which decision and mode) table-tested.
- No tests against Google: verified manually with a real account (T23, T24, Checkpoint 5).

## Boundaries
- Always: verify the blob and content hash before touching Dolphin; back up before overwriting; keep the refresh token out of logs and plain files when a keyring exists.
- Never: talk to Google from the Wii; resolve a conflict automatically; write Dolphin in `backup_only` or while Dolphin is running; print the OAuth client secret or tokens.

## Success criteria
- `connect` once; after a restart the cloud is `active` without asking again. A revoked token gives `no_session`, not a crash.
- A save changed in Dolphin reaches Drive within a minute of Dolphin closing; a save changed on Drive (from another PC) lands in Dolphin and then on the Wii.
- Offline changes upload when the connection returns.

## Open Questions
- (§18.3) Interval for the periodic pass: 60 s rescan provisional; configurable later in desktop-ui.
- Conflicts between PC and cloud can only be resolved from desktop-ui (T29); until then they stay `conflict`.
- (§15.8) Encryption is V2.
- Drive revision history (`keepRevisionForever`) could give free cloud-side backups; not used in V1.
