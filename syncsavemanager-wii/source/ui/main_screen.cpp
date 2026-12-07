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
		int y = kListY + i * kRowH;
		if (i % 2 == 0)
		{
			GuiShape* band = add<GuiShape>(548, kRowH);
			band->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
			band->setPosition(24, y);
			band->setCorners(GuiCorners(8));
			band->setPaint(GuiPaint().color(px(kIndigo, 0x30)));
		}
		GuiImage* icon = add<GuiImage>(stateGlyph(st.icon));
		icon->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
		icon->setPosition(36, y + 8);
		addText(st.label, 16, st.color, 70, y + 11);
		window.append(fittedText(owned, g.title.empty() ? g.id : g.title, 18, kSurface, 206, y + 9, 280));
		addText(g.hash.substr(0, 8), 14, kMuted, 496, y + 12);
	}
	if (n == 0)
		addText(s.message.empty() ? "No saves on this Wii yet." : s.message, 16, kMuted, 36, kListY + 16);
	else
	{
		up = addButton("\xE2\x86\x91", "Scroll the list up.", 580, kListY, 40);
		down = addButton("\xE2\x86\x93", "Scroll the list down.", 580, kListY + (kRows - 1) * kRowH, 40);
		GuiText* range = owned.make<GuiText>(TrFormat("%d-%d of %d", first + 1, first + (n < kRows ? n : kRows), n).c_str(), 14, px(kMuted));
		range->setAlignment(ALIGN_H::RIGHT, ALIGN_V::TOP);
		range->setPosition(-24, kListY + kRows * kRowH + 6);
		window.append(range);
		std::string line = !s.message.empty() ? s.message : s.haveSummary ? summaryText(s.summary) : "";
		if (!line.empty())
			addText(line, 14, kMuted, 36, kListY + kRows * kRowH + 6);
	}
	resolve = install = nullptr;
	int x = 24;
	if (!s.conflicts.empty())
	{
		resolve = addButton(TrFormat("Resolve conflicts (%d)", (int)s.conflicts.size()), "Choose which version to keep for each game in conflict.", x, 350, 260, kCoral);
		x += 272;
	}
	if (!s.updateVersion.empty())
		install = addButton(TrFormat("Install update %s", s.updateVersion.c_str()), "Install the new version from the PC. The current one is kept as a backup.", x, 350, 280);
	sync = addButton("Sync all", "Check every game and copy the newer saves (by the PC's sync mode).", 24, kButtonsY, 190);
	refresh = addButton("Refresh", "Check every game again without copying anything.", 228, kButtonsY, 170);
	settings = addButton("Settings", "Paired PC, this Wii's address and the app version.", 412, kButtonsY, 180);
	sync->setState(STATE::SELECTED);
	builtFor = s.version;
}

// True once per click (and re-arms the button).
static bool clicked(GuiButton* b)
{
	if (!b || b->getState() != STATE::CLICKED)
		return false;
	b->resetState();
	return true;
}

void MainScreen::tick(const AppSnapshot& s)
{
	int n = (int)s.games.size();
	int before = first;
	if (clicked(down) && first + kRows < n)
		first++;
	if (clicked(up) && first > 0)
		first--;
	if (first != before)
	{
		rebuild(s);
		sync->setState(STATE::DEFAULT); // keep D-pad focus on the arrow that was clicked
		(first > before ? down : up)->setState(STATE::SELECTED);
	}
	if (clicked(sync))
		appRequestSync();
	if (clicked(refresh))
		appRequestRefresh();
	if (clicked(resolve))
		uiOpenConflicts();
	if (clicked(install))
		appRequestUpdate();
	if (clicked(settings))
		uiOpenSettings();
}
