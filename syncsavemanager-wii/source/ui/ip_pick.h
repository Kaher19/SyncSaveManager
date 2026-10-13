#pragma once

// D-pad IP entry logic (spec/SPEC-wii-ui.md, "ip_picker"). Pure: host-tested in tests/test_ui.cpp.

#include <stdint.h>
#include <string>

struct IpPick
{
	uint8_t octet[4] = {192, 168, 1, 1};
	int field = 3; // the last octet is the one that usually differs

	void step(int delta);   // ▲▼: change the focused octet, wrapping 0..255
	void move(int delta);   // ◀▶: focus another octet (clamped)
	std::string text() const;
	// The address as a big-endian u32 (network byte order on the Wii's big-endian CPU).
	uint32_t address() const;
};

// Starts from the Wii's own address (same subnet), falling back to 192.168.1.1.
IpPick ipPickFrom(const std::string& dotted);
