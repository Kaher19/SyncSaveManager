#pragma once

#include "ui/screen.h"

// Mark, name, version and the global status line (§17.1). Appends to `window`; 72 px tall.
void buildHeader(GuiWindow& window, Owned& owned, const AppSnapshot& s);

// English msgid for a sync mode ("automatic" -> "Automatic").
const char* modeLabel(const std::string& mode);
