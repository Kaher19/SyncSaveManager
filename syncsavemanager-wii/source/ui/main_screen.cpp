#include "ui/main_screen.h"

#include "app.h"
#include "ui/header.h"

// The summary line through the string table (runner.cpp's Summary::line is the English, host-tested form).
static std::string summaryText(const Summary& m)
{
	std::string out = TrFormat("%d up to date", m.upToDate);
	auto add = [&](int n, const char* one, const char* many) {
		if (n > 0)
			out += "  \xC2\xB7  " + TrFormat(n == 1 ? one : many, n);
	};
	add(m.uploaded, "%d uploaded", "%d uploaded");
	add(m.downloaded, "%d downloaded", "%d downloaded");
	add(m.conflicts, "%d conflict", "%d conflicts");
	add(m.pending, "%d pending", "%d pending");
	add(m.errors, "%d error", "%d errors");
	return out;
}

void MainScreen::build(const AppSnapshot& s)
{
	buildHeader(window, owned, s);
	int n = (int)s.games.size();
	if (first > n - kRows)
		first = n > kRows ? n - kRows : 0;
	for (int i = 0; i < kRows && first + i < n; i++)
	{
		const GameRow& g = s.games[first + i];
		StateStyle st = styleFor(g.state);
		int y = 84 + i * 40;
		if (i % 2 == 0)
		{
			GuiShape* band = add<GuiShape>(592, 40);
			band->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
			band->setPosition(24, y);
			band->setCorners(GuiCorners(8));
			band->setPaint(GuiPaint().color(px(kIndigo, 0x30)));
		}
		GuiImage* icon = add<GuiImage>(stateGlyph(st.icon));
		icon->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
		icon->setPosition(36, y + 8);
		addText(st.label, 16, st.color, 70, y + 11);
		addText(g.id, 18, kSurface, 290, y + 9);
		addText(g.hash.substr(0, 8), 14, kMuted, 370, y + 12);
	}
	if (n == 0)
		addText(s.message.empty() ? "No saves on this Wii yet." : s.message, 16, kMuted, 36, 100);
	else
	{
		GuiText* range = owned.make<GuiText>(TrFormat("%d-%d of %d", first + 1, first + (n < kRows ? n : kRows), n).c_str(), 14, px(kMuted));
		range->setAlignment(ALIGN_H::RIGHT, ALIGN_V::TOP);
		range->setPosition(-24, 410);
		window.append(range);
		std::string line = !s.message.empty() ? s.message : s.haveSummary ? summaryText(s.summary) : "";
		if (!line.empty())
			addText(line, 14, kMuted, 36, 410);
	}
	if (!s.updateVersion.empty())
		addText(TrFormat("Update available: %s  \xC2\xB7  2: install", s.updateVersion.c_str()), 14, kTurquoise, 36, 392);
	if (!s.conflicts.empty())
	{
		GuiText* c = owned.make<GuiText>(TrFormat("1: resolve %d", (int)s.conflicts.size()).c_str(), 14, px(kCoral));
		c->setAlignment(ALIGN_H::RIGHT, ALIGN_V::TOP);
		c->setPosition(-24, 392);
		window.append(c);
	}
	sync = addButton("Sync all", "A", 24, 424, 190);
	refresh = addButton("Refresh", "+", 228, 424, 170);
	settings = addButton("Settings", "-", 412, 424, 180);
	sync->setState(STATE::SELECTED);
	builtFor = s.version;
}

void MainScreen::tick(const AppSnapshot& s)
{
	uint32_t b = pressedButtons();
	int n = (int)s.games.size();
	int before = first;
	if ((b & INPUT_BTN_DOWN) && first + kRows < n)
		first++;
	if ((b & INPUT_BTN_UP) && first > 0)
		first--;
	if (first != before)
		rebuild(s);
	if (sync && sync->getState() == STATE::CLICKED)
	{
		sync->resetState();
		appRequestSync();
	}
	if ((b & INPUT_BTN_PLUS) || (refresh && refresh->getState() == STATE::CLICKED))
	{
		if (refresh)
			refresh->resetState();
		appRequestRefresh();
	}
	if ((b & INPUT_BTN_1) && !s.conflicts.empty())
		uiOpenConflicts();
	if ((b & INPUT_BTN_MINUS) || (settings && settings->getState() == STATE::CLICKED))
	{
		if (settings)
			settings->resetState();
		uiOpenSettings();
	}
}
