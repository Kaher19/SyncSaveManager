#pragma once

#include "ui/screen.h"

// Game list with state icon + color + label, and the three actions (spec/SPEC-wii-ui.md, "main").
class MainScreen : public Screen
{
public:
	void tick(const AppSnapshot& s) override;

protected:
	void build(const AppSnapshot& s) override;

private:
	static const int kRows = 6, kListY = 80, kRowH = 40;
	int first = 0; // first visible game
	GuiButton* sync = nullptr;
	GuiButton* refresh = nullptr;
	GuiButton* settings = nullptr;
	GuiButton* up = nullptr;
	GuiButton* down = nullptr;
	GuiButton* resolve = nullptr;
	GuiButton* install = nullptr;
	unsigned builtFor = 0;
};
