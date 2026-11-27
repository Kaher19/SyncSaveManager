# Spec: wii-self-update — V1

Status: approved (autonomous run, review at end)
Depends on: desktop-server, wii-client, wii-ui, pairing. Source: ecosystem doc §16.8.

## Objective
When the PC has a newer `boot.dol` bundled, the Wii offers "Update available" and installs it with one button, with a verified hash and a rollback copy.

## Where the version comes from
- The Wii app embeds the marker `SSM-VERSION:<version>\0` (from `source/version.h`). The PC finds the bundled `boot.dol` and reads the version by scanning its bytes for that marker, so no sidecar file can drift from the binary.
- Bundled location, first match wins: `<exe dir>/wii/boot.dol`, then `<appdata>/wii/boot.dol`. Size limit 16 MiB.
- Versions are dotted numbers (`0.0.1`); compared field by field as integers, missing fields are 0.

## Protocol (authenticated only)
Deviation for review: the doc puts `app_version`/`app_sha256` in the discovery reply. They go in an authenticated command instead, because the host name at the end of `HERE` can contain spaces (adding fields would break the parser), and only a paired PC should be able to advertise an executable.
- `APPINFO` → `OK <version> <sha256> <size>`, or `OK none` when nothing is bundled.
- `GETAPP` → `OK <size> <sha256>\n` followed by exactly `<size>` raw bytes; `ERR 404` when nothing is bundled.

## Wii flow
1. At the end of each sync run (after the CHECKs, so an older PC that answers `ERR` can't break the run), the Wii sends `APPINFO` and publishes `updateVersion` in the snapshot when the PC's version is newer than `SSM_VERSION`.
2. The main screen shows "Update available: <version>  ·  2: install". Button 2 on the main screen requests the update (no automatic install in V1).
3. The worker sends `GETAPP`, streams the bytes to `sd:/apps/syncsavemanager/boot.dol.new` while hashing, and compares the SHA-256 with both `GETAPP`'s and `APPINFO`'s. On any mismatch or short read, it deletes `boot.dol.new` and leaves `boot.dol` alone.
4. Swap: delete the old `boot.dol.bak`, rename `boot.dol` → `boot.dol.bak`, rename `boot.dol.new` → `boot.dol`. If the second rename fails, rename `.bak` back.
5. The app shows "Updated to <version>. Press HOME and open SyncSaveManager again." Relaunching means returning to the Homebrew Channel. shortcut: no in-place reload stub; one extra button press for the user.
- Rollback by hand: rename `boot.dol.bak` to `boot.dol` on the SD card (documented in the README, T30).

## Structure
Desktop: `src/server/app.rs` (find, version marker, APPINFO/GETAPP). Wii: version compare and APPINFO/GETAPP parsing in `source/net/proto.cpp` (pure, with the other reply parsers), the install glue in `source/app.cpp`, the main screen line.

## Testing
- Rust: version marker extraction; APPINFO with and without a bundled dol; GETAPP round trip in the session test.
- C++ (WT): version compare and APPINFO/GETAPP reply parsing.
- 🎮 at Checkpoint 6: a real update on the Wii.

## Boundaries
- Always: verify the full SHA-256 before touching `boot.dol`; keep `.bak`.
- Never: offer an update from an unauthenticated PC; downgrade.

## Success criteria
- An update from a bundled newer `boot.dol` installs with one button.
- A bad hash leaves the current `boot.dol` untouched; `.bak` allows rollback.

## Open Questions
- (§16.8) Sign the binary (Ed25519) so a compromised paired PC can't push code. Recommended for V2.
- Automatic install in `automatic` mode, as the doc allows: not in V1.
