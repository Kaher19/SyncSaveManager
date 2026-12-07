#pragma once

#include <gctypes.h>
#include <string>

// Client worker thread: network bring-up, discovery, session with the PC (spec/SPEC-wii-client.md).

void appStart(); // starts the worker; call once after platform init
void appRequestSync(); // button A: run the sync again
void appRequestPair(); // Pair button: start pairing (after "Allow new console" on the PC)
void appRequestRefresh(); // +: CHECK again without copying
void appSetPcIp(u32 ip); // IP picker: try this address (network byte order) next
void appRequestCancel(); // B during a run: stop before the next game (never mid-copy)
void appResolve(const std::string& id, bool useWii); // conflict screen: A (Wii) or B (PC)
bool appIsWritingNand(); // true while a save is being written to the NAND
void appRequestUpdate(); // Install update button: install the newer Wii app bundled with the PC app
