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
	static const int kRows = 6, kListY = 98, kRowH = 38;
	int first = 0; // first visible game
	int scrollHeld = 0; // frames A has been held on ▲/▼, for auto-repeat
	GuiButton* sync = nullptr;
	GuiButton* refresh = nullptr;
	GuiButton* settings = nullptr;
	GuiButton* up = nullptr;
	GuiButton* down = nullptr;
	GuiButton* resolve = nullptr;
	GuiButton* install = nullptr;
	unsigned builtFor = 0;
	std::vector<GuiButton*> rows; // invisible, one per visible row: pointer/focus on it opens the popover
	int hovered = -1;             // visible row index with the popover open
	GuiButton* changeIp = nullptr;
	GuiText* statusText = nullptr; // the PC status line; its countdown changes every second
	bool notFoundShown = false;
	std::string statusShown;
	std::string statusLine(const AppSnapshot& s) const;
	void popover(const GameRow& g, int rowY);
};
