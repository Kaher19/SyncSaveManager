# Spec: pairing — V1

Status: approved (autonomous run, review at end)
Depends on: desktop-server, wii-client. Source: ecosystem doc §9 (superseded), §16.3. Decision: X25519 + comparison code, Monocypher on the Wii (tasks/plan.md).

## Objective
Pair a Wii with the PC once, without typing, and make every later session prove both sides know the shared secret. Pairing must resist a third party on the LAN (§16.3).

## Pairing (commit, then reveal)
A short comparison code alone can be beaten: a man in the middle tries keys until both codes match. So the Wii commits to its key before it sees the PC's:

1. The user opens a 2-minute window on the PC (`pair` in `serve`; a button in desktop-ui later). Outside the window `PAIR1` gets `ERR 403`.
2. The Wii makes a fresh X25519 key pair and sends `PAIR1 <console_id> <commit>`, where `commit = SHA-256("SSM-PAIR-COMMIT-1" ‖ pk_wii)`. The PC makes its own key pair and replies `OK <pk_pc>`.
3. The Wii sends `PAIR2 <pk_wii>`. The PC checks the commitment and replies `OK`; otherwise `ERR 422` and the attempt is dropped.
4. Both compute `shared = X25519(own_sk, peer_pk)`, then:
   - `secret = SHA-256("SSM-PAIR-SECRET-1" ‖ shared ‖ pk_wii ‖ pk_pc)` (32 bytes)
   - `code = u32_be(SHA-256("SSM-PAIR-CODE-1" ‖ pk_wii ‖ pk_pc ‖ shared)[0..4]) mod 1 000 000`, shown as 6 digits.
5. Both screens show the code. The user checks that they match and approves on the PC (`approve`, or `reject`). The Wii polls with `PAIRWAIT` → `OK pending` | `OK approved` | `ERR 403 rejected`.
6. On approval, the PC stores the secret and the Wii writes it to SD. Unapproved attempts die with the window.

`console_id` = the Wii's MAC as 12 lowercase hex digits. The display name is `Wii <last 6 hex>`.

## Authentication (every session)
Mutual, so a rogue PC can't push saves to the Wii either:

1. Wii: `AUTH <console_id> <nonce_wii>` (16 random bytes, hex).
2. PC: `OK <nonce_pc> <proof_pc>` with `proof_pc = HMAC-SHA256(secret, "SSM-AUTH-PC-1" ‖ console_id ‖ nonce_wii ‖ nonce_pc)`; an unknown console gets `ERR 401`.
3. The Wii checks `proof_pc` (and drops the session if it's wrong), then sends `AUTHOK <proof_wii>` with the label `"SSM-AUTH-WII-1"` and the same fields.
4. PC: `OK`, or `ERR 401` and close.

Byte encoding for every `‖`: labels and `console_id` as ASCII, keys, `shared` and nonces as raw bytes (no separators; every field has a fixed length).

Until `AUTHOK` succeeds, only `AUTH`, `PAIR1`, `PAIR2`, `PAIRWAIT` and `BYE` are accepted; anything else gets `ERR 401` (the session stays open). Nonces, codes and proofs are lowercase hex in ASCII lines; HMAC comparison is constant-time.

## Storage
- **PC:** the secret goes in the OS keyring (service `SyncSaveManager`, user `console:<console_id>`). The console list is `<appdata>/consoles.txt` (`<console_id>=<name>`). Fallback where no keyring is available (e.g. WSL or headless Linux): `<appdata>/secrets.txt` with mode 0600, plus a warning.
- **Wii:** `sd:/apps/syncsavemanager/state.txt`, keys `console_id`, `pc_secret` (hex). The secret is per PC; V1 pairs with one PC.
- **Revoke:** `consoles` lists the paired consoles and `revoke <console_id>` deletes the secret and the entry; the next `AUTH` gets `ERR 401`.

## Wii randomness
libogc2 exposes no RNG. Keys and nonces come from an entropy pool: SHA-256 over timebase samples (`gettime()`, ~60 MHz) taken at variable-latency events (button presses, each network round trip, NAND reads), plus the MAC and the RTC. Each output re-hashes the pool with a counter.
> Known limitation for review: this is good against a LAN attacker who can't observe the console's timing, not a CSPRNG.

## Structure
Desktop: `src/pair/{mod,exchange,store}.rs` (derivations, window, keyring/file storage), auth in `src/server/`. Wii: `third_party/monocypher/` (vendored, CC0/BSD-2), `source/net/auth.{h,cpp}` (derivations, HMAC, entropy), pairing/auth glue in `source/app.cpp`.

## Testing
- A shared vector `testdata/pair-vectors.txt` built from the RFC 7748 X25519 keys: commit, shared, secret, code and both proofs for fixed nonces. Rust and C++ both check it.
- HMAC-SHA256 against RFC 4231 case 2 in C++.
- One Rust session test: unauthenticated LIST gets `ERR 401`; after pairing and AUTH it works. Window closed → `ERR 403`.
- No tests for keyring, entropy or the Wii screens.

## Boundaries
- Always: pairing only while the window is open and only with the user's approval on the PC; constant-time proof comparison.
- Never: send the secret over the network; accept any command other than the auth/pairing set before auth.

## Success criteria
- An unpaired client can't LIST, GET, PUT or CHECK.
- A Wii pairs once (code shown on both screens, approved on the PC), then authenticates silently every session.
- A revoked console gets `ERR 401`.

## Open Questions
- (§18.3) Code length and form: 6 digits now; the doc suggests 4 symbols or colors. Symbols need art (design-system) and fewer combinations.
- Traffic is still unencrypted after auth (doc §9 accepts this for v1), so a LAN attacker could hijack an authenticated session. Should we derive a session key and MAC every line?
- Entropy quality on the Wii (see above).
