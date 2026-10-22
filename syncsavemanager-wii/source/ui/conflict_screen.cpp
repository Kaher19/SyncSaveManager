#include "ui/conflict_screen.h"

#include "app.h"
#include "ui/header.h"

static std::string size(uint64_t bytes)
{
	return bytes >= 1024 * 1024 ? TrFormat("%.1f MB", bytes / 1048576.0) : TrFormat("%u KB", (unsigned)((bytes + 1023) / 1024));
}

static void card(Owned& o, GuiWindow& w, int x, const char* title, uint32_t files, uint64_t bytes, const char* key, const char* action)
{
	GuiShape* bg = o.make<GuiShape>(268, 190);
	bg->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	bg->setPosition(x, 150);
	bg->setCorners(GuiCorners(16));
	bg->setPaint(GuiPaint().color(px(kIndigo, 0x40)).stroke(2, px(kIndigo)));
	w.append(bg);
	w.append(text(o, title, 22, kSurface, x + 20, 166));
	w.append(text(o, TrFormat(files == 1 ? "%u file" : "%u files", (unsigned)files), 16, kMuted, x + 20, 208));
	w.append(text(o, size(bytes), 16, kMuted, x + 20, 234));
	w.append(text(o, std::string(key) + "  " + Tr(action), 18, kTurquoise, x + 20, 296));
}

void ConflictScreen::build(const AppSnapshot& s)
{
	buildHeader(window, owned, s);
	if (skipped >= s.conflicts.size())
		return; // tick() goes back to the main screen
	const ConflictInfo& c = s.conflicts[skipped];
	StateStyle st = styleFor("conflict");
	GuiImage* icon = add<GuiImage>(stateGlyph(st.icon));
	icon->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	icon->setPosition(48, 98);
	addText(TrFormat("%s: two different versions", c.id.c_str()), 24, kSurface, 82, 96);
	card(owned, window, 40, "This Wii", c.wiiFiles, c.wiiBytes, "A", "Use this one");
	card(owned, window, 332, "PC", c.pcFiles, c.pcBytes, "B", "Use this one");
	GuiText* note = text(owned, "The version you replace is backed up first.  1: decide later", 16, kMuted, 48, 360);
	note->setWrap(true, 544);
	window.append(note);
	if (!s.message.empty())
		addText(s.message, 16, kCoral, 48, 400);
}

void ConflictScreen::tick(const AppSnapshot& s)
{
	if (skipped >= s.conflicts.size())
	{
		uiBack();
		return;
	}
	uint32_t b = pressedButtons();
	const std::string& id = s.conflicts[skipped].id;
	if (b & INPUT_BTN_A)
		appResolve(id, true);
	else if (b & INPUT_BTN_B)
		appResolve(id, false);
	else if (b & INPUT_BTN_1)
	{
		skipped++;
		rebuild(s);
	}
}
