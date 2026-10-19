#pragma once

#include <gctypes.h>

// Client worker thread: network bring-up, discovery, session with the PC (spec/SPEC-wii-client.md).

void appStart(); // starts the worker; call once after platform init
void appRequestSync(); // button A: run the sync again
void appRequestPair(); // button 2: start pairing (after "pair" on the PC)
void appRequestRefresh(); // +: CHECK again without copying
void appSetPcIp(u32 ip); // IP picker: try this address (network byte order) next
void appRequestCancel(); // B during a run: stop before the next game (never mid-copy)
