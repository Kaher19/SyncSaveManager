#include "ui/conflict_screen.h"

#include "app.h"
#include "ui/header.h"

static void card(Owned& o, GuiWindow& w, int x, const char* title, uint32_t files, uint64_t bytes)
{
	GuiShape* bg = o.make<GuiShape>(268, 190);
	bg->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	bg->setPosition(x, 140);
	bg->setCorners(GuiCorners(16));
	bg->setPaint(GuiPaint().color(px(kIndigo, 0x40)).stroke(2, px(kIndigo)));
	w.append(bg);
	w.append(text(o, title, 22, kSurface, x + 20, 156));
	w.append(text(o, TrFormat(files == 1 ? "%u file" : "%u files", (unsigned)files), 16, kMuted, x + 20, 196));
	w.append(text(o, sizeText(bytes), 16, kMuted, x + 20, 220));
}

void ConflictScreen::build(const AppSnapshot& s)
{
	keepWii = keepPc = later = back = nullptr;
	buildHeader(window, owned, s);
	if (skipped >= s.conflicts.size())
		return; // tick() goes back to the main screen
	const ConflictInfo& c = s.conflicts[skipped];
	std::string name = c.id;
	for (const GameRow& g : s.games)
		if (g.id == c.id && !g.title.empty())
			name = g.title;
	StateStyle st = styleFor("conflict");
	GuiImage* icon = add<GuiImage>(stateGlyph(st.icon));
	icon->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	icon->setPosition(48, 88);
	window.append(fittedText(owned, name, 24, kSurface, 82, 84, 520));
	addText("Two different versions: choose the one to keep.", 16, kMuted, 82, 114);
	card(owned, window, 40, "This Wii", c.wiiFiles, c.wiiBytes);
	card(owned, window, 332, "PC", c.pcFiles, c.pcBytes);
	keepWii = addButton("Keep this Wii's", "Copy this Wii's save to the PC. The PC's version is backed up first.", 60, 270, 228, kCoral);
	keepPc = addButton("Keep the PC's", "Copy the PC's save to this Wii. This Wii's version is backed up first.", 352, 270, 228, kCoral);
	if (!s.message.empty())
		addText(s.message, 16, kCoral, 48, 344);
	later = addButton("Decide later", "Skip this game for now; it stays in conflict.", 24, kButtonsY, 220);
	back = addButton("Back", "Return to the list of games.", 412, kButtonsY, 180);
	later->setState(STATE::SELECTED); // the safe default: nothing is overwritten
}

void ConflictScreen::tick(const AppSnapshot& s)
{
	if (skipped >= s.conflicts.size() || clicked(back) || (pressedButtons() & INPUT_BTN_B))
	{
		uiBack();
		return;
	}
	const std::string& id = s.conflicts[skipped].id;
	if (clicked(keepWii))
		appResolve(id, true);
	else if (clicked(keepPc))
		appResolve(id, false);
	else if (clicked(later))
	{
		skipped++;
		rebuild(s);
	}
}
