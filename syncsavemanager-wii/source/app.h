#pragma once

// Client worker thread: network bring-up, discovery, session with the PC (spec/SPEC-wii-client.md).

void appStart(); // starts the worker; call once after platform init
void appRequestGet(); // debug: button 2 copies the offered save from the PC (until T19)
void appRequestPut(); // debug: button - copies the offered save to the PC (until T19)
