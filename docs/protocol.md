# SyncSaveManager wire protocol — v1

Owned by `desktop-server` (spec/SPEC-desktop-server.md). Extended by sync-engine, pairing and wii-self-update; every change updates this file in the same commit. Designed so the C++ side only needs a line reader plus a byte-count reader.

## Discovery (UDP 48200)

| From | Datagram |
|---|---|
| Wii → broadcast `255.255.255.255:48200` | `SYNCSAVEMANAGER_HELLO v1\n` |
| PC → sender's address and port | `SYNCSAVEMANAGER_HERE v1 <tcp_port> <host_name>\n` |

The Wii takes the PC's IP from the reply's source address. Anything else is ignored. `<host_name>` is the rest of the line (it may contain spaces).

## Session (TCP 48201)

- The client sends **command lines**: ASCII, `\n`-terminated, at most 255 bytes, fields separated by one space.
- Every command gets exactly one **status line** first: `OK …` or `ERR <code> <message>`.
- Binary data travels only inside **file frames**:
  ```
  FILE <sha256> <size> <path>\n
  <size raw bytes>
  ```
  `<path>` is the rest of the line and must pass the path rules of spec/SPEC-save-hash.md. The receiver checks every frame's SHA-256 and the rules before using the data.
- `<hash>` / `<sha256>` are 64 lowercase hex characters; sizes are decimal.
- After `ERR` the session stays open (except for code 400 framing errors, after which the server closes it).

### Commands

| Command | Success response |
|---|---|
| `LIST` | `OK <n>` then n lines `<ID4> <hash> <files> <bytes>` |
| `MANIFEST <ID4>` | `OK <n>` then n lines `<sha256> <size> <path>` |
| `GET <ID4>` | `OK <n> <bytes> <hash>` then n file frames |
| `PUT <ID4> <n> <bytes> <hash>` | (client sends n file frames right after the command) then `OK <hash>` once the save is verified, backed up and replaced. Any PUT error closes the session (the stream may be mid-frame) |
| `STATUS` | `OK <mode> <cloud_state> <last_cloud_sync\|->`; mode `automatic\|ask\|backup_only`, cloud `active\|disabled\|no_session\|offline\|error`; last sync as UTC `YYYYMMDD-HHMMSS` |
| `APPINFO` | `OK <version> <sha256> <size>` for the Wii app bundled with the PC app, or `OK none` (spec/SPEC-wii-self-update.md) |
| `GETAPP` | `OK <size> <sha256>\n` then exactly `<size>` raw bytes of `boot.dol`; `ERR 404` when none is bundled |
| `CHECK <ID4> <hash_wii\|-> <base_wii\|->` | `OK <state> <action> <new_base_wii\|->` (spec/SPEC-sync-engine.md). state `up_to_date\|no_cloud\|unverified\|pending_upload\|pending_download\|conflict`; action `none\|get\|put\|ask\|wait`. The Wii stores `new_base_wii` when it isn't `-` |
| `TITLES <ID4> [<ID4> ...]` (1–40 IDs, since 1.1.0) | `OK <n>` then n lines `<ID4>\t<title>\t<region>\t<publisher>\t<year>`, in request order; UTF-8, `-` when unknown. Titles come from GameTDB, else the save's `banner.bin`, else the ID. A pre-1.1.0 PC answers `ERR 400` |
| `AUTH <console_id> <nonce_wii>` | `OK <nonce_pc> <proof_pc>`; `ERR 401` for an unknown (unpaired or revoked) console |
| `AUTHOK <proof_wii>` | `OK`, after which every command is allowed; `ERR 401` and close on a wrong proof |
| `PAIR1 <console_id> <commit>` | `OK <pk_pc>` while the PC's pairing window is open, else `ERR 403` (spec/SPEC-pairing.md) |
| `PAIR2 <pk_wii>` | `OK` once the commitment checks out (`ERR 422` otherwise); both sides now show the comparison code |
| `PAIRWAIT` | `OK pending` \| `OK approved`; `ERR 403` if rejected or the window closed |
| `BYE` | `OK`, then the server closes |

`<hash>` in LIST/GET/PUT is the canonical content hash of the whole save.

### Error codes

| Code | Meaning |
|---|---|
| 400 | Malformed command or frame (session closed) |
| 401 | Not authenticated: only AUTH, AUTHOK, PAIR1, PAIR2, PAIRWAIT and BYE are allowed before AUTHOK (spec/SPEC-pairing.md) |
| 403 | Pairing not open, rejected or expired |
| 404 | No such save |
| 409 | Busy: Dolphin is running, writes refused (retry later) |
| 413 | Over the per-save limits (256 files / 32 MiB) |
| 422 | Invalid path or ID, or a hash that doesn't match |
| 500 | Internal error on the PC (nothing was changed) |

## Example

```
> LIST
< OK 1
< RSPE 9db183e2… 1 10
> GET RSPE
< OK 1 10 9db183e2…
< FILE 4f9e1c7a… 10 data.bin
< <10 bytes>
> BYE
< OK
```
