# Spec: wii-client — V1

Status: approved (autonomous run, review at end)
Depends on: save-hash, desktop-server (protocol in `docs/protocol.md`).

## Objective
On the Wii: find the PC, read and write NAND saves safely, and run LIST / GET / PUT. No GUI here (the screens come with wii-ui). A debug text overlay shows what's happening.

## Behavior
- **Discovery:** try the last known IP from `state.txt` first, and in parallel broadcast HELLO and wait for HERE. Retry every 2 s. The first answer wins.
- **SD layout** (`sd:/apps/syncsavemanager/`): `state.txt` (key=value lines, e.g. `last_ip=192.168.1.20`; H_base entries are added by sync-engine), `backups/<ID4>/<YYYYMMDD-HHMMSS>/`.
- **Reading a save:** list `/title/00010000/<hex>/data/` recursively with ISFS, read the files one at a time (limits from SPEC-save-hash) to compute the canonical hash and send them.
- **Writing a save (GET):**
  1. Stream each frame into `/tmp/ssm/fNNN` on the NAND (one file in RAM at a time, saves can reach 32 MiB), checking path rules, limits and the frame hash; then check the whole-save hash. Any failure: delete `/tmp/ssm`, title data untouched.
  2. Back up the current NAND `data/` to SD. Backup failure: abort, title data untouched.
  3. Swap: delete the old `data/` files, create the needed subdirectories, `ISFS_Rename` each temp file into place, then copy the owner/group/permissions of the `data/` directory onto each file with `ISFS_SetAttr`.
  4. Failure during the swap: restore from the SD backup and report the error.
- **Missing save on the Wii** (no `title/00010000/<hex>/data/`): refuse with a message to play and save once (§10). V1 doesn't create title directories.
- **Threads:** network and NAND work run on a worker thread; the UI thread only reads a mutex-guarded status snapshot.

## Tech Stack
devkitPPC + libogc2, libgui threads (`Thread`, `Mutex`), libogc ISFS and sockets, `source/sync/save.*` for hashing and rules.

## Commands
```
make -C syncsavemanager-wii -f Makefile.wii
make -C syncsavemanager-wii -f Makefile.host test
```

## Project Structure
`source/net/{discovery,client,proto}`, `source/nand/{isfs,backup}`, `source/sync/state_file`, `source/debug/overlay` (temporary text overlay until wii-ui).

## Testing Strategy
Host tests only for `proto` (status/list/frame header parsing) and `state_file`. Everything touching ISFS or sockets is checked on hardware at Checkpoint 2.

## Boundaries
- Always: verify before writing; back up before replacing; never exit mid-swap.
- Never: create or delete title directories; touch anything outside `/title/00010000/<hex>/data/` and `/tmp/ssm/`.

## Success Criteria
- §12.2 and §12.3: a save moves Wii → Dolphin and Dolphin → Wii and loads in the game.
- An interrupted GET leaves the NAND untouched.

## Open Questions (to settle with T2 results)
- Does `ISFS_Rename` from `/tmp` into a title's `data/` work under IOS58 + AHB, and does `ISFS_SetAttr` succeed? If not, an IOS permission patch is needed.
