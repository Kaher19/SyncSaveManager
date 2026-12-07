# Delta spec: connection hints, pairing countdown, close prompt — V1.0.4

Status: implemented (pending user test)
Changes: SPEC-desktop-ui.md, SPEC-wii-ui.md. Source: first real-hardware test (the Wii kept "Looking for your PC...").

## Desktop
- **This PC's address** under the status line (the interface the OS would route internet traffic through; a connected UDP socket, nothing is sent), so it can be typed into the Wii's IP picker.
- **Last Wii contact:** the IP and "x ago" of the last discovery HELLO or TCP connection; "No Wii has contacted this PC yet" in coral otherwise, plus a hint: same network, firewall for private networks (UDP 48200, TCP 48201), or enter the address on the Wii.
- **Pairing countdown:** while the 2-minute window is open the button is disabled and reads "Allow new console (1:45)", next to "Waiting for a Wii: press 2 on it to pair."
- **Close prompt** (Windows/macOS, where the tray exists): the window's close button asks "Minimize to tray" / "Exit" / "Cancel". The tray's Quit still exits directly.

## Wii
- Unpaired: a focused **Pair** button with the **2** badge (button 2, pointer, or D-pad + A).
- Pairing messages name the desktop buttons ("Allow new console", "Approve") instead of the old console commands.
- While searching: "This Wii: <ip> · the PC window shows its own address."

## Open Questions
- Remember the close choice ("don't ask again")? Not in this change.
- Add a Windows Firewall rule from the app (needs admin)? For now only the hint.

## Discovery on real hardware
- The Wii binds its discovery socket before sending (the console's stack doesn't always deliver replies to an unbound socket) and sends HELLO to the subnet broadcast (x.y.z.255, assuming /24) as well as 255.255.255.255. Dolphin passes packets to the host's stack, which is why the old code only worked there.
