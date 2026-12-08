#include "ui/ui.h"

#include <ogc/conf.h>
#include <stdlib.h>

#include "click_hi_pcm.h"
#include "click_lo_pcm.h"
#include "click_pcm.h"
#include "es_mo.h"
#include "drivers/InputController.h"
#include "connect_png.h"
#include "mark_png.h"
#include "player1_point_png.h"
#include "player2_point_png.h"
#include "player3_point_png.h"
#include "player4_point_png.h"
#include "state_conflict_png.h"
#include "state_no_cloud_png.h"
#include "state_pending_download_png.h"
#include "state_pending_upload_png.h"
#include "state_unverified_png.h"
#include "state_up_to_date_png.h"

GuiTrigger trigA, trigB;
static GuiImageData* glyphs[6];
static GuiImageData* mark;
static GuiImageData* connectGlyph;
static GuiImageData* pointerData[4];
static GuiWindow* pointerLayer;
static GuiImage* pointers[4];
static GuiSound* clicks[3]; // the approved click, and -3% / +3% pitch for held repeats (scripts/gen-click.py)

void uiInit()
{
	const unsigned scratch = 256 * 256 * 4 + 256 * sizeof(void*); // our largest PNG is 128x48
	GuiImageData::setDecodeScratch(malloc(scratch), scratch);
	const uint8_t* pngs[6] = {state_up_to_date_png, state_pending_upload_png, state_pending_download_png,
	                          state_conflict_png, state_unverified_png, state_no_cloud_png};
	for (int i = 0; i < 6; i++)
		glyphs[i] = new GuiImageData(pngs[i]);
	mark = new GuiImageData(mark_png);
	connectGlyph = new GuiImageData(connect_png);
	const uint8_t* hands[4] = {player1_point_png, player2_point_png, player3_point_png, player4_point_png};
	pointerLayer = new GuiWindow(640, 480);
	for (int i = 0; i < 4; i++)
	{
		pointerData[i] = new GuiImageData(hands[i]);
		pointers[i] = new GuiImage(pointerData[i]);
		pointers[i]->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
		pointers[i]->setVisible(false);
		pointerLayer->append(pointers[i]);
	}
	platform->getAudio()->start();
	clicks[0] = new GuiSound(click_pcm, click_pcm_size, SOUND::PCM);
	clicks[1] = new GuiSound(click_lo_pcm, click_lo_pcm_size, SOUND::PCM);
	clicks[2] = new GuiSound(click_hi_pcm, click_hi_pcm_size, SOUND::PCM);
	GuiSound::setDefaultSounds(nullptr, clicks[0]); // every GuiButton clicks on press; none on hover
	if (CONF_GetLanguage() == CONF_LANG_SPANISH)
		textTranslator->loadLanguage(es_mo, es_mo_size);
	trigA.setPrimaryTrigger();
	trigB.setSecondaryTrigger();
}

GuiImageData* stateGlyph(StateIcon icon) { return glyphs[(int)icon]; }
GuiImageData* markImage() { return mark; }
GuiImageData* connectImage() { return connectGlyph; }

void playRepeatClick()
{
	// Like typing: each repeat a little higher or lower and 0-10% quieter (+10% would clip at 100).
	GuiSound* c = clicks[rand() % 3];
	c->setVolume(90 + rand() % 11);
	c->play();
}

void drawPointers()
{
	for (int i = 0; i < 4; i++)
	{
		const InputPadData* d = controller[i] ? &controller[i]->getPadData() : nullptr;
		bool on = d && d->validPointer && !d->isTouch;
		pointers[i]->setVisible(on);
		if (on) // libgui's player pointers: centered on the cursor and turned with the remote, as its template does
		{
			pointers[i]->setPosition((int)d->cursor_x - pointers[i]->getWidth() / 2, (int)d->cursor_y - pointers[i]->getHeight() / 2);
			pointers[i]->setAngle(d->cursor_angle);
		}
	}
	pointerLayer->draw();
}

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
	// Focus ring: turquoise, or surface on turquoise/coral buttons where turquoise wouldn't show.
	focus->setPaint(GuiPaint().color(px(fill)).stroke(3, px(fill.r == kIndigo.r && fill.g == kIndigo.g ? kTurquoise : kSurface)));
	// Coral and turquoise fills are light: navy text on them (spec/design-system.md, "Contrast").
	bool light = (fill.r == kCoral.r && fill.g == kCoral.g && fill.b == kCoral.b) ||
	             (fill.r == kTurquoise.r && fill.g == kTurquoise.g && fill.b == kTurquoise.b);
	GuiText* text = o.make<GuiText>(Tr(label.c_str()), 18, px(light ? kNavy : kSurface));
	GuiButton* b = o.make<GuiButton>(w, h);
	b->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	b->setPosition(x, y);
	b->setImage(bg);
	b->setImageOver(focus);
	b->setLabel(text);
	b->setTrigger(&trigA);
	return b;
}
