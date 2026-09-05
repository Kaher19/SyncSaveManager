# Capability Map: SyncSaveManager — DRAFT (awaiting approval)

Source: `docs/ecosystem-spec.es.md` (snapshot of the design Claude Doc). Section numbers (§) refer to it.

| Module id | Responsibility | Depends on |
|---|---|---|
| save-hash | Shared core contract: save layout (`title/00010000/<hex ID>/data/`), ID4 ↔ hex, canonical content hash, path-validation rules, size/count limits. Rust + C++ implementations that agree on shared test vectors. | — |
| desktop-server | Dolphin user-folder detection, UDP discovery, TCP framing + `LIST`/`GET`/`PUT`/`MANIFEST`/`BYE`/`ERR`, temp-write-then-verify, PC backups, Dolphin-running guard. **Owns the base wire protocol.** | save-hash |
| wii-client | libogc2 network (broadcast + last known IP + D-pad IP fallback), protocol client, ISFS read/write/create, SD state file and SD backups, worker threads. No GUI (log/console harness only). | save-hash, desktop-server |
| sync-engine | `H_base` per game, replica state table (§15.6), conflict rules, sync modes (§16.7), sync triggers (Dolphin exit, startup, after `PUT`, periodic). Owns protocol extensions `STATUS`, extended `LIST`, `CHECK`. Works Wii ↔ PC only; the cloud plugs in later as a third replica. | desktop-server |
| pairing | No-typing pairing (§16.3): a 2-minute approval window, key exchange, matching comparison code, shared secret (SD / OS keyring), HMAC-SHA256 `AUTH`, paired-console list/revoke. Both sides. | desktop-server, wii-client |
| wii-ui | libgui app: screens from §19.5, i18n string table (es/en), state icons, conflict resolution screen, cooperative shutdown during NAND writes. Built against mock data first. | wii-client, sync-engine, pairing |
| cloud-drive | Google Drive replica: desktop OAuth + PKCE, keyring token, `save.zip` + `manifest.json` + `appProperties`, MD5 transfer check, offline queue, backoff, optional encryption. | sync-engine |
| wii-self-update | `app_version`/`app_sha256` in the discovery reply, `GETAPP`, `boot.dol.new` → verify → `.bak` → replace → relaunch. | desktop-server, wii-client |
| desktop-ui | Tray + window: status bar (§17.1), per-game states, "Allow new console", "Connect Google Drive", mode switch, revoke. Earlier modules run as a CLI/service until this lands. | sync-engine, pairing, cloud-drive |

Build order:
save-hash → desktop-server → wii-client, sync-engine → pairing → wii-ui → cloud-drive, wii-self-update → desktop-ui

Specs will live at `spec/SPEC-<module-id>.md`, written in this order.

Cross-cutting: `spec/design-system.md` (brand, color tokens, state styling, icons). Binding on wii-ui and desktop-ui.

## Not modules (folded in or deferred)
- GameTDB names/covers (§7, §16.8): optional part of desktop-server; deferred if it slows v1.
- Signed Wii binaries (Ed25519), TLS, mDNS, SMB, Wii U GamePad: V2 backlog.
