#include "ui/summary_screen.h"

#include "ui/header.h"

static void row(Owned& o, GuiWindow& w, StateIcon icon, Rgba color, const std::string& line, int y)
{
	GuiImage* img = o.make<GuiImage>(stateGlyph(icon));
	img->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	img->setPosition(64, y);
	w.append(img);
	w.append(text(o, line, 20, color, 100, y + 1));
}

void SummaryScreen::build(const AppSnapshot& s)
{
	buildHeader(window, owned, s);
	addText(s.cancelled ? "Sync stopped" : "Sync finished", 28, kSurface, 48, 96);
	const Summary& m = s.summary;
	int y = 150;
	auto line = [&](int n, StateIcon icon, Rgba color, const char* one, const char* many) {
		if (n == 0)
			return;
		row(owned, window, icon, color, TrFormat(n == 1 ? one : many, n), y);
		y += 40;
	};
	line(m.upToDate, StateIcon::UpToDate, kTurquoise, "%d up to date", "%d up to date");
	line(m.uploaded, StateIcon::PendingUpload, kIndigoLight, "%d uploaded", "%d uploaded");
	line(m.downloaded, StateIcon::PendingDownload, kIndigoLight, "%d downloaded", "%d downloaded");
	line(m.conflicts, StateIcon::Conflict, kCoral, "%d conflict", "%d conflicts");
	line(m.pending, StateIcon::Unverified, kMuted, "%d pending", "%d pending");
	line(m.errors, StateIcon::Unverified, kCoral, "%d error", "%d errors");
	if (y == 150)
		addText("No saves on this Wii yet.", 18, kMuted, 64, 150);
	ok = addButton(m.conflicts > 0 ? "Resolve conflicts" : "Continue",
	               m.conflicts > 0 ? "Choose which version to keep for each game in conflict." : "Go to the list of games.", 24, kButtonsY, 240);
	ok->setState(STATE::SELECTED);
}

void SummaryScreen::tick(const AppSnapshot& s)
{
	if (ok && ok->getState() == STATE::CLICKED)
	{
		ok->resetState();
		uiDismissSummary(s.summaryId);
		if (!s.conflicts.empty())
			uiOpenConflicts();
	}
}
