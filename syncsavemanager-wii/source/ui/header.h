#pragma once

#include "ui/screen.h"

// Mark, name, version and the global status line (§17.1). Appends to `window`; 72 px tall.
// showPc=false: the screen draws its own PC status in that slot (the main screen's status line).
void buildHeader(GuiWindow& window, Owned& owned, const AppSnapshot& s, bool showPc = true);

// English msgid for a sync mode ("automatic" -> "Automatic").
const char* modeLabel(const std::string& mode);
