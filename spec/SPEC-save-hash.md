# Spec: save-hash — V1

Status: approved (autonomous run, review at end)
Module of `spec/capability-map.md`. Consumers: every other module.

## Objective

One shared definition of a Wii save on both sides (Rust desktop, C++ Wii), so that the same save always produces the same hash and the same validation verdict, whichever side computes it.

## Definitions

### Game ID (ID4)
- 4 ASCII characters, each `A`–`Z` or `0`–`9` (e.g. `RSPE`).
- Title directory name: the 4 bytes as 8 hex digits. Emitted as **lowercase** (`52535045`, `524d4345`); parsing accepts either case. Must decode to a valid ID4.
- Save directory: `title/00010000/<hex>/data/` (Dolphin: under `<user>/Wii/`; Wii: NAND root).

### Relative path (a file inside `data/`)
Valid when all of these hold:
- Components separated by `/`; no leading or trailing `/`; no empty components.
- No component is `.` or `..`.
- Each component is 1–12 bytes (the NAND name limit) of printable ASCII `0x20`–`0x7E`, excluding `/` and `\`.
- At most 8 components.

Anything else is rejected before touching the filesystem (security rule, ecosystem spec §9).

### Limits per save
- At most 256 files.
- At most 32 MiB total payload. (Real data: Super Smash Bros. Brawl, RSBE, is 16.7 MB.)

### Canonical content hash (`content_sha256`)
SHA-256 over this byte stream:

```
"SSM-HASH-1" 0x00                        (11 bytes, domain tag)
for each regular file, sorted by path bytes ascending:
    u32 big-endian  path length
    path bytes      (relative path, '/' separators)
    u64 big-endian  file size
    file bytes
```

- Directories contribute nothing on their own; only regular files count. An empty save hashes the tag alone.
- Output: 64 lowercase hex characters.
- Independent of timestamps, zip layout and filesystem order.

## Tech Stack
- Rust: `sha2`. C++: bundled SHA-256 (no libogc dependency, so it compiles on the host).

## Commands
```
cargo test --manifest-path syncsavemanager-desktop/Cargo.toml save::
make -C syncsavemanager-wii -f Makefile.host test
```

## Project Structure
- `syncsavemanager-desktop/src/save/{mod,id,path,hash}.rs`
- `syncsavemanager-wii/source/sync/{sha256,save}.{h,cpp}`
- `testdata/hash-vectors/<case>/…` fixture saves + `expected.txt` (`<case> <hash>` per line; expected values generated independently with Python's hashlib).

## Testing Strategy
Logic only: hash vectors, path accept/reject table, ID round trip. The same vectors and cases are used by both languages.

## Boundaries
- Always: validate paths and IDs before any filesystem access.
- Ask first: changing the hash encoding (it's frozen after Checkpoint 1; changing it invalidates every stored `H_base`).
- Never: follow symlinks or include non-regular files in a hash.

## Success Criteria
- Rust and C++ produce `expected.txt` for every vector.
- Both reject the same malicious paths and accept the same valid ones.

## Open Questions
- Do any real games use save file names that aren't printable ASCII? If so, the path rule needs widening. To check on hardware.
