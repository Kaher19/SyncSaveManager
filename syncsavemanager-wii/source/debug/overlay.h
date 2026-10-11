#pragma once

// Worker status messages: shown as the snapshot's message line until T20 gives each phase its own screen.

void overlayLog(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
