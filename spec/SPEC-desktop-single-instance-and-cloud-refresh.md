# Delta spec: desktop single instance and cloud refresh — V1.0.1

Status: implemented
Changes: SPEC-desktop-ui.md, SPEC-cloud-drive.md. Source: user report after the first Google sign-in on Windows.

## Problem
1. After Google approved the sign-in, the window kept showing the old cloud state until the whole first pass (every upload) finished, so it looked like nothing happened.
2. Closing the window hides it to the tray. Opening the `.exe` again started a second copy, which failed with "address already in use" (os error 10048) on the discovery/TCP ports.

## Change
- **Single instance:** at startup the app binds `127.0.0.1:48202`. If the port is taken and accepts a connection, another copy is running: the new launch connects (which tells the running copy to show its window, restore and focus it) and exits with no window. Any other bind error is reported as before. Local-only, so no firewall prompt.
- **Cloud refresh:** right after `connect` succeeds the state is `active` and the window comes to the front (the browser is usually on top by then). Each pass publishes `active` and the cloud listing as soon as Drive answers, before transfers. While a transfer runs the status bar shows a spinner with "Uploading <ID4> to Google Drive..." / "Downloading <ID4> from Google Drive...". When the state is `error` the window shows the reason (it used to go only to the console, which release builds on Windows don't have).

## Testing
- Manual: second launch while the first runs exits at once with code 0 and the first window shows (checked on Linux; Windows by the user).
- Manual (Google, by the user): after sign-in the window says Active within seconds and shows per-game upload progress.

## Open Questions
- The serve console (`serve`) does not use the instance lock: running `serve` next to the GUI still fails on the ports. Fine for V1, `serve` is a developer mode.
