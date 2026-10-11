#pragma once

// Client worker thread: network bring-up, discovery, session with the PC (spec/SPEC-wii-client.md).

void appStart(); // starts the worker; call once after platform init
void appRequestSync(); // button A: run the sync again
void appRequestPair(); // button 2: start pairing (after "pair" on the PC)
void appRequestRefresh(); // +: CHECK again without copying
void appRequestSettings(); // -: open the settings screen (T22)
