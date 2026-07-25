# Hardware and environment notes

Findings from the Phase 0 spikes. Update these as they're verified on hardware.

## LAN discovery from the dev machine (T3)

- The dev machine runs WSL2 in its default **NAT** networking mode (WSL `eth0` 172.28.89.79/20, no `.wslconfig`). LAN broadcasts from the Wii (or from Dolphin on Windows) reach Windows, not the WSL VM, so `syncsavemanager-desktop listen` inside WSL can't see them.
- Verified inside WSL: a local broadcast to 255.255.255.255:48200 reaches `listen`.
- Options, in order of preference:
  1. **Mirrored networking** (Windows 11 22H2+): `%UserProfile%\.wslconfig` containing
     ```
     [wsl2]
     networkingMode=mirrored
     ```
     then `wsl --shutdown`. WSL then shares the Windows network interfaces, so broadcasts arrive. Windows Firewall / Hyper-V firewall may still need inbound UDP 48200 and TCP 48201 allowed.
  2. Run the desktop app as a native Windows build (`cargo build --target x86_64-pc-windows-gnu` or Rust on Windows), with firewall rules for UDP 48200 and TCP 48201.
- Status: **not yet verified end to end** from the Wii or Dolphin.

## NAND access (T2)

Not yet run. To record: IOS used, `meta.xml` requirements (`<ahb_access/>`), whether file owner/group/permissions are kept on write.

Test console: one original Nintendo Wii.
