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

// A focusable capsule button with a label. `hint` is the shortcut glyph shown before the label ("A", "+"...).
GuiButton* button(Owned& o, const char* msgid, const char* hint, int x, int y, int w);

extern GuiTrigger trigA, trigB;
