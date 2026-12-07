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
	rows.clear();
	int n = (int)s.games.size();
	if (n > 0)
	{
		// Column header: fixed above the list (only the rows scroll).
		addText("State", 14, kMuted, 36, kListY - 20);
		addText("Game", 14, kMuted, 206, kListY - 20);
		addText("SHA-256", 14, kMuted, 496, kListY - 20);
	}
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
		icon->setPosition(36, y + 7);
		addText(st.label, 16, st.color, 70, y + 10);
		window.append(fittedText(owned, g.title.empty() ? g.id : g.title, 18, kSurface, 206, y + 8, 280));
		addText(g.hash.substr(0, 8), 14, kMuted, 496, y + 11);
		GuiButton* hit = add<GuiButton>(548, kRowH);
		hit->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
		hit->setPosition(24, y);
		rows.push_back(hit);
	}
	if (n == 0)
		addText(s.message.empty() ? "No saves on this Wii yet." : s.message, 16, kMuted, 36, kListY + 16);
	else
	{
		up = addButton("\xE2\x86\x91", "Scroll the list up.", 580, kListY, 40);
		down = addButton("\xE2\x86\x93", "Scroll the list down.", 580, kListY + (kRows - 1) * kRowH, 40);
		GuiText* range = owned.make<GuiText>(TrFormat("%d-%d of %d", first + 1, first + (n < kRows ? n : kRows), n).c_str(), 14, px(kMuted));
		range->setAlignment(ALIGN_H::RIGHT, ALIGN_V::TOP);
		range->setPosition(-24, kListY + kRows * kRowH + 4);
		window.append(range);
		std::string line = !s.message.empty() ? s.message : s.haveSummary ? summaryText(s.summary) : "";
		if (!line.empty())
			addText(line, 14, kMuted, 36, kListY + kRows * kRowH + 4);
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
	if (hovered >= 0 && hovered < (int)rows.size())
		popover(s.games[first + hovered], kListY + hovered * kRowH); // last, so it draws on top
	else
		sync->setState(STATE::SELECTED);
	builtFor = s.version;
}

// Details card for one game, over the list: below the row when it fits, else above. Never over the hint bar or buttons.
void MainScreen::popover(const GameRow& g, int rowY)
{
	const int w = 372, h = 150, x = 200;
	int y = rowY + kRowH + 4 + h <= 344 ? rowY + kRowH + 4 : rowY - h - 4;
	GuiShape* card = add<GuiShape>(w, h);
	card->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	card->setPosition(x, y);
	card->setCorners(GuiCorners(12));
	card->setPaint(GuiPaint().color(px(kNavy)).stroke(2, px(kIndigoLight)));
	StateStyle st = styleFor(g.state);
	window.append(fittedText(owned, g.title.empty() ? g.id : g.title, 18, kSurface, x + 16, y + 12, w - 32));
	std::string idLine = g.region.empty() ? g.id : g.id + "  \xC2\xB7  " + g.region;
	addText(idLine, 14, kMuted, x + 16, y + 38);
	std::string pub = g.publisher + (g.publisher.empty() || g.year.empty() ? "" : "  \xC2\xB7  ") + g.year;
	if (!pub.empty())
		window.append(fittedText(owned, pub, 14, kMuted, x + 16, y + 58, w - 32));
	GuiText* what = text(owned, st.sentence, 14, st.color, x + 16, y + 80);
	what->setWrap(true, w - 32);
	window.append(what);
	addText(TrFormat(g.files == 1 ? "%u file" : "%u files", (unsigned)g.files) + "  \xC2\xB7  " + sizeText(g.bytes), 14, kMuted, x + 16, y + 106);
	addText("SHA-256  " + g.hash.substr(0, 16), 14, kMuted, x + 16, y + 126);
}

void MainScreen::tick(const AppSnapshot& s)
{
	int over = -1;
	for (size_t i = 0; i < rows.size(); i++)
		if (rows[i]->getState() == STATE::SELECTED)
			over = (int)i;
	if (over != hovered)
	{
		hovered = over;
		rebuild(s);
		if (over >= 0)
			rows[over]->setState(STATE::SELECTED); // keep D-pad focus on the row
	}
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
