#pragma once

// Per-game state styling from spec/design-system.md ("on dark" variants: the Wii background is navy).
// Pure: host-tested in tests/test_ui.cpp.

#include <string>

#include "ui/theme.h"

enum class StateIcon { UpToDate, PendingUpload, PendingDownload, Conflict, Unverified, NoCloud };

struct StateStyle
{
	StateIcon icon;
	Rgba color;
	const char* label;    // short name (≤11 chars in es and en), English msgid, translated by the string table
	const char* sentence; // what the state means, for the row popover (msgid)
	bool iconOnly;        // the icon defines itself (✓ ↑ ↓): the list shows no label (design-system, "States")
};

// For a CHECK state name; anything unknown shows as "Unchecked".
StateStyle styleFor(const std::string& state);
