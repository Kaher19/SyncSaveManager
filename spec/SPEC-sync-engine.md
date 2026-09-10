# Spec: sync-engine — V1

Status: approved (autonomous run, review at end)
Depends on: save-hash, desktop-server, wii-client. Source: ecosystem doc §6, §15.6, §16.5–16.7, §17.

## Objective
Decide, per game, what state the three replicas (Wii, PC/Dolphin, cloud) are in and which copy is safe to make, using only content hashes and the hash of the last verified sync. The PC decides; the Wii only reports its hashes and runs the action it gets back.

## Model: one base per link
The PC is the hub, so there are two links, each with its own base (the content both ends last held at the same time, verified):

- **Wii–PC link:** `base_wii`, kept on the Wii (`state.txt`, key `base.<ID4>`) and sent in every `CHECK`.
- **PC–cloud link:** `base_cloud`, kept on the PC (`<appdata>/state.txt`, key `base_cloud.<ID4>`).

> Deviation for review: the doc has a single `H_base`. With one base, an offline cloud can't be told apart from a stale one. Example: Wii = PC = X after a copy, cloud still Z and offline; moving the base to X would later make "only the cloud differs" overwrite X with the old Z. Per-link bases keep the doc's table and golden rule and avoid this.

## State function (pure)
Inputs: `h_wii`, `h_pc` (each a hash or absent), `cloud` (`Disabled` | `Unavailable` | `Absent` | `Hash(h)`), `base_wii`, `base_cloud` (each a hash or absent). `h_wii` absent means the Wii is not taking part (the Wii is never a copy target for a game it doesn't have: it can't create a title's save dir).

1. **Each link gives one of:** `Eq` (both ends equal), `Left` (only the Wii/PC end changed since the base), `Right` (only the PC/cloud end changed), `Conflict` (both changed to different content, or no base and they differ), or `Off` (link not active).
   - An absent end that the other end can fill counts as unchanged: a present end always wins over an absent one. The Wii end is never filled.
   - The Wii–PC link is `Off` when `h_wii` is absent. The PC–cloud link is `Off` when the cloud is `Disabled` or `Unavailable`.
2. **Combine** (W = Wii–PC result, C = PC–cloud result):

   | W | C | Source of truth |
   |---|---|---|
   | Conflict | any | — conflict |
   | any | Conflict | — conflict |
   | Wii | Right (cloud) | Wii if `h_wii == h_cloud`, else conflict |
   | Wii | Eq / Left / Off | Wii |
   | PC (Right) | Right (cloud) | cloud (the PC was an intermediate) |
   | PC (Right) | Eq / Left / Off | PC |
   | Eq / Off | Left (PC) | PC |
   | Eq / Off | Right (cloud) | cloud |
   | Eq / Off | Eq / Off | none: in sync |

3. **Targets:** every active replica whose hash differs from the source's, plus an absent PC or cloud.
4. **State** (§17.2): conflict → `conflict`; source cloud → `pending_download`; source Wii or PC → `pending_upload`. With no source: `up_to_date` if the cloud is active and equal, `no_cloud` if the cloud is `Disabled`, and `unverified` if it is `Unavailable`.
5. **Never auto-resolve:** a conflict has no source and no targets.

## Bases move only on observed equality
After any action, the Wii runs `CHECK` again. Whenever a link's two ends are present and equal, that link's base becomes their hash: the PC stores `base_cloud`; the `CHECK` reply tells the Wii what to store as `base_wii`. Nothing else ever moves a base. An offline cloud therefore never advances `base_cloud`.

## Wii actions (CHECK reply)
`none` · `get` (the Wii copies PC → Wii) · `put` (Wii → PC) · `ask` (conflict: user picks) · `wait` (the source is the cloud; the PC must download it first, Phase 6).

## Modes (§16.7)
Set on the PC (`<appdata>/settings.txt`, `mode=automatic|ask|backup_only`). Reported by `STATUS`:
- `automatic`: the Wii runs `get` and `put` itself.
- `ask`: the Wii confirms each `get` and `put` first.
- `backup_only`: the PC answers `none` instead of `get` and `put` (it never writes the Wii or Dolphin).

## Protocol additions (docs/protocol.md)
- `STATUS` → `OK <mode> <cloud_state> <last_cloud_sync|->`, where `cloud_state` is `active|disabled|no_session|offline|error`. V1 before Phase 6: `disabled -`.
- `CHECK <ID4> <h_wii|-> <base_wii|->` → `OK <state> <action> <new_base_wii|->`.
- LIST stays as in desktop-server. The doc's extended fields (`hash_cloud`, `hash_base`) come with cloud-drive (deviation for review: the Wii doesn't need them, because CHECK carries the decision).

## Wii sync run (§16.5)
1. Hash every save under `/title/00010000/*/data` (progress on screen).
2. `CHECK` each NAND game. Games only on the PC aren't checked: there is nothing on the Wii to compare and nowhere to install them.
3. Run the actions the mode allows, then `CHECK` again and store `base_wii` from each reply.
4. Summary counts: up to date · uploaded · downloaded · conflicts · errors (§16.5).

## Structure
Desktop: `src/sync/{mod,state,store}.rs`, `CHECK`/`STATUS` in `src/server/`. Wii: `source/sync/runner.{h,cpp}` (pure planner: CHECK reply + mode → step), with ISFS/network glue in `source/app.cpp`.

## Testing
Table-driven tests for the state function (every row above, missing bases, absent replicas, cloud disabled/unavailable) and for the base-update rule. WT for CHECK/STATUS reply parsing and the runner's planner. No network/ISFS tests.

## Boundaries
- Always: back up before overwriting; move a base only after a verified, observed equality.
- Never: resolve a conflict automatically; write the Wii or Dolphin in `backup_only`.

## Success criteria
- §15.6 rows map to the table above, including "no H_base" (conflict when different) and "cloud unavailable" (Wii ↔ PC still works, upload stays pending).
- One changed game per side → one run → all `up_to_date`/`no_cloud`, and bases match on both sides.

## Open Questions
- (§18.3) How fresh must a verification be before the Wii shows "up to date" rather than "unverified"? Provisional: the state is recomputed on every CHECK, so it is never cached.
- `backup_only` and Wii changes: with Dolphin never written, a Wii change can't reach the cloud. Should the PC stage it outside Dolphin for upload?
- Hashing every NAND save at startup may take tens of seconds (ISFS reads are slow). Is caching by file size acceptable, or always rehash?
- More than one Wii: `base_wii` per console works as-is; does the PC need to know which Wii is talking (after pairing, Phase 4)?
