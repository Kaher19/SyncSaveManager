#pragma once

// Shared UI helpers: theme colors, text, buttons, state glyphs (spec/SPEC-wii-ui.md).

#include <memory>
#include <string>
#include <vector>

#include "libgui/Gui.h"
#include "ui/state_style.h"
#include "ui/theme.h"

inline PixelColor px(Rgba c, uint8_t alpha = 0xFF) { return {c.r, c.g, c.b, alpha}; }

void uiInit();                      // decodes images, picks the language; call once after the font is up
GuiImageData* stateGlyph(StateIcon icon);
GuiImageData* markImage();
GuiImageData* connectImage(); // "connect now" glyph on the IP picker's recent IPs
// One click for a hold-to-repeat step (a plain press already clicks through libgui).
void playRepeatClick();
// The hand pointer for each Wii Remote pointing at the screen; call after the screen's draw().
void drawPointers();

// Owns every element a screen creates, so screens can rebuild freely.
struct Owned
{
	std::vector<std::unique_ptr<GuiElement>> items;
	template <typename T, typename... A>
	T* make(A&&... args)
	{
		T* p = new T(std::forward<A>(args)...);
		items.emplace_back(p);
		return p;
	}
	void clear() { items.clear(); }
};

// Text at (x, y), top-left anchored. `msgid` is English and goes through the string table.
GuiText* text(Owned& o, const std::string& msgid, int size, Rgba color, int x, int y);

// A focusable capsule button: point at it (or focus it with the D-pad) and press A. `label` goes through the string table.
GuiButton* button(Owned& o, const std::string& label, int x, int y, int w, Rgba fill = kIndigo);

// Text cut to `maxWidth` pixels with "…" (titles in the list). Not translated.
GuiText* fittedText(Owned& o, const std::string& raw, int size, Rgba color, int x, int y, int maxWidth);

// "12 KB" / "1.5 MB".
std::string sizeText(uint64_t bytes);

// Layout shared by every screen: hint bar line, then the action button row.
const int kHintY = 398, kButtonsY = 424;

extern GuiTrigger trigA, trigB;
