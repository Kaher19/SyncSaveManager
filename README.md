<div align="center">

<img src="assets/brand/mark.svg" alt="SyncSaveManager logo" width="96">

# SyncSaveManager

**Keep your Wii game saves in sync between a Homebrew Channel Wii, Dolphin on your PC, and Google Drive.**

![Version](https://img.shields.io/badge/version-1.2.1-2DD4BF?style=flat-square)
![Wii](https://img.shields.io/badge/Wii-Homebrew%20Channel-5560C9?style=flat-square)
![Windows](https://img.shields.io/badge/Windows-supported-5560C9?style=flat-square&logo=windows&logoColor=white)
![Linux](https://img.shields.io/badge/Linux-supported-5560C9?style=flat-square&logo=linux&logoColor=white)
<br>
![Rust](https://img.shields.io/badge/Rust-desktop-141A3A?style=flat-square&logo=rust&logoColor=white)
![C++](https://img.shields.io/badge/C%2B%2B-devkitPPC%20%2B%20libogc2-141A3A?style=flat-square&logo=cplusplus&logoColor=white)
![egui](https://img.shields.io/badge/UI-egui%20%2B%20libgui-141A3A?style=flat-square)
![Google Drive](https://img.shields.io/badge/cloud-Google%20Drive-141A3A?style=flat-square&logo=googledrive&logoColor=white)
![License](https://img.shields.io/badge/license-GPL%20(Wii%20app)-FF7A59?style=flat-square)

*Unofficial. Not affiliated with Nintendo or the Dolphin project.*

</div>

---

## ✨ Features

- 🔄 **Three-way sync**: Wii ↔ PC (Dolphin) ↔ Google Drive, decided by content hash, not by dates.
- 🛡️ **Safe by design**: every overwrite is backed up first, and conflicts are never resolved automatically.
- 🎮 **No typing on the Wii**: the console finds the PC by itself and pairs with a 6-digit code you just compare.
- 🖱️ **Point and click**: every action on the Wii is an on-screen button for the Wii Remote pointer (the D-pad works too), with a hint line that says what it does.
- 🏷️ **Game names, not codes**: titles and details from [GameTDB](https://www.gametdb.com), with the save's own banner as an offline fallback.
- 🔐 **Paired and authenticated**: X25519 pairing plus mutual HMAC authentication on every session.
- ☁️ **Your own Drive**: saves go to a visible `SyncSaveManager/` folder, with access only to files the app created (`drive.file`).
- ⬆️ **Self-updating Wii app**: the PC offers newer versions to the console, with a verified hash and rollback.
- 🌎 **English and Spanish**, following the system language on both sides.

## 🧩 How it works

```mermaid
flowchart LR
    W["🎮 Wii<br/>syncsavemanager-wii"] <-- "LAN · TCP 48201<br/>UDP 48200 discovery" --> P["💻 PC<br/>syncsavemanager-desktop"]
    P <-- "HTTPS · OAuth + PKCE" --> G["☁️ Google Drive<br/>SyncSaveManager/"]
    P --- D["🐬 Dolphin<br/>save folder"]
```

- 💻 **syncsavemanager-desktop** (Rust, Windows/Linux) is the hub and the only source of truth. It reads Dolphin's saves, talks to the Wii and to Google Drive, decides each game's state, and makes the backups.
- 🎮 **syncsavemanager-wii** (Homebrew Channel app) is a thin client. It hashes its own saves, shows the state the PC returns, and runs the copies. It never talks to the internet.

### 🚦 Save states

| | State | Meaning |
|:-:|---|---|
| <img src="assets/icons/state-up-to-date.svg" width="20"> | **Up to date** | Wii, PC and cloud hold the same save |
| <img src="assets/icons/state-pending-upload.svg" width="20"> | **Pending upload** | A local change hasn't reached the cloud yet |
| <img src="assets/icons/state-pending-download.svg" width="20"> | **Pending download** | The cloud has a newer version |
| <img src="assets/icons/state-conflict.svg" width="20"> | **Conflict** | Two different versions: you choose which one to keep |
| <img src="assets/icons/state-unverified.svg" width="20"> | **Unverified** | The cloud couldn't be checked right now |
| <img src="assets/icons/state-no-cloud.svg" width="20"> | **No cloud** | Google Drive is off; Wii ↔ PC only |

## 📦 Install

1. 🎮 **Wii:** copy `apps/syncsavemanager/` (from `dist/sd/`) to the root of your SD card.
2. 💻 **PC:** run `syncsavemanager-desktop`.
   - Windows: the `.exe` in `dist/windows/SyncSaveManager/`.
   - Linux: `dist/linux/packaging/install.sh`.

   Keep the `wii/` folder next to it: that's how the Wii app updates itself.

## 🚀 First run (no typing on the Wii)

1. ☁️ On the PC, click **Connect Google Drive** and sign in (optional; without it, saves sync Wii ↔ PC only).
2. 🤝 Click **Allow new console**, open SyncSaveManager on the Wii, and click **Pair**.
3. ✅ Check that both screens show the same 6-digit code, then click **Approve**.

After that, opening the app on the Wii syncs it. The sync mode (**Automatic**, **Ask first** or **Backup only**) is set on the PC.

## 💾 Backups and rollback

| Where | Backups |
|---|---|
| 💻 PC | `<app data>/SyncSaveManager/backups/<ID4>/<date>/` (Windows `%APPDATA%`, Linux `~/.local/share`) |
| 🎮 Wii | `apps/syncsavemanager/backups/<ID4>/<date>/` on the SD card |

> [!TIP]
> Wii app update gone wrong? On the SD card, rename `apps/syncsavemanager/boot.dol.bak` to `boot.dol`.

## 🛠️ Build

| Part | Command | Needs |
|---|---|---|
| 💻 Desktop | `cargo build --release` in `syncsavemanager-desktop/` | Rust |
| 🎮 Wii | `make -C syncsavemanager-wii -f Makefile.wii` | devkitPPC, libogc2, `msgfmt`; libgui is a submodule |
| 📦 Everything into `dist/` | `scripts/package.sh` | both of the above |
| 🎨 Icons and theme | `scripts/render-assets.sh`, `scripts/gen-theme.py` | resvg, Python 3 |

> [!IMPORTANT]
> Google Drive needs your own OAuth **Desktop app** client: copy `syncsavemanager-desktop/oauth.env.example` to `oauth.env` (git-ignored) and fill it in.

## 📄 License

- 🎮 The Wii app is **GPL** (it links libgui).
- 🔤 Space Grotesk is under the **SIL Open Font License** (`assets/brand/fonts/OFL.txt`).
