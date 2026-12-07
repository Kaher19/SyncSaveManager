#include "ui/ui.h"

#include <ogc/conf.h>
#include <stdlib.h>

#include "es_mo.h"
#include "mark_png.h"
#include "state_conflict_png.h"
#include "state_no_cloud_png.h"
#include "state_pending_download_png.h"
#include "state_pending_upload_png.h"
#include "state_unverified_png.h"
#include "state_up_to_date_png.h"

GuiTrigger trigA, trigB;
static GuiImageData* glyphs[6];
static GuiImageData* mark;

void uiInit()
{
	const unsigned scratch = 256 * 256 * 4 + 256 * sizeof(void*); // our largest PNG is 128x48
	GuiImageData::setDecodeScratch(malloc(scratch), scratch);
	const uint8_t* pngs[6] = {state_up_to_date_png, state_pending_upload_png, state_pending_download_png,
	                          state_conflict_png, state_unverified_png, state_no_cloud_png};
	for (int i = 0; i < 6; i++)
		glyphs[i] = new GuiImageData(pngs[i]);
	mark = new GuiImageData(mark_png);
	if (CONF_GetLanguage() == CONF_LANG_SPANISH)
		textTranslator->loadLanguage(es_mo, es_mo_size);
	trigA.setPrimaryTrigger();
	trigB.setSecondaryTrigger();
}

GuiImageData* stateGlyph(StateIcon icon) { return glyphs[(int)icon]; }
GuiImageData* markImage() { return mark; }

GuiText* text(Owned& o, const std::string& msgid, int size, Rgba color, int x, int y)
{
	GuiText* t = o.make<GuiText>(msgid.c_str(), size, px(color));
	t->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	t->setPosition(x, y);
	return t;
}

GuiText* fittedText(Owned& o, const std::string& raw, int size, Rgba color, int x, int y, int maxWidth)
{
	GuiText* t = o.make<GuiText>(nullptr, size, px(color));
	t->setRawText(raw.c_str());
	t->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	t->setPosition(x, y);
	std::string s = raw;
	while (!s.empty() && t->getTextWidth() > maxWidth)
	{
		while (!s.empty() && ((unsigned char)s.back() & 0xC0) == 0x80) // whole UTF-8 characters
			s.pop_back();
		if (!s.empty())
			s.pop_back();
		t->setRawText((s + "\xE2\x80\xA6").c_str());
	}
	return t;
}

std::string sizeText(uint64_t bytes)
{
	return bytes >= 1024 * 1024 ? TrFormat("%.1f MB", bytes / 1048576.0) : TrFormat("%u KB", (unsigned)((bytes + 1023) / 1024));
}

GuiButton* button(Owned& o, const std::string& label, int x, int y, int w, Rgba fill)
{
	const int h = 40;
	GuiShape* bg = o.make<GuiShape>(w, h);
	bg->setCapsule();
	bg->setPaint(GuiPaint().color(px(fill)));
	GuiShape* focus = o.make<GuiShape>(w, h);
	focus->setCapsule();
	focus->setPaint(GuiPaint().color(px(fill)).stroke(3, px(kTurquoise)));
	GuiText* text = o.make<GuiText>(Tr(label.c_str()), 18, px(kSurface));
	GuiButton* b = o.make<GuiButton>(w, h);
	b->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	b->setPosition(x, y);
	b->setImage(bg);
	b->setImageOver(focus);
	b->setLabel(text);
	b->setTrigger(&trigA);
	return b;
}
