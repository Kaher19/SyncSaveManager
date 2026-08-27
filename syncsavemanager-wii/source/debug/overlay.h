#pragma once

// Temporary on-screen log (until wii-ui, T19+). overlayLog is thread-safe; draw from the UI thread.
// shortcut: plain text lines, no layout; replaced by the real screens in Phase 5.

void overlayInit();
void overlayLog(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void overlayDraw();
