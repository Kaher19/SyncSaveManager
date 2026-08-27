#include "debug/overlay.h"

#include <stdarg.h>
#include <stdio.h>
#include <string>

#include "drivers/Mutex.h"
#include "libgui/Gui.h"

static const int kLines = 18;
static const PixelColor kSurface = {0xF1, 0xF3, 0xF8, 0xFF}; // `surface` token, spec/design-system.md

static Mutex mutex;
static std::string lines[kLines];
static bool dirty = false;
static GuiText* texts[kLines];

void overlayInit()
{
	for (int i = 0; i < kLines; i++)
	{
		texts[i] = new GuiText("", 16, kSurface);
		texts[i]->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
		texts[i]->setPosition(24, 20 + i * 24);
	}
}

void overlayLog(const char* fmt, ...)
{
	char buf[160];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	MutexLock guard(mutex);
	for (int i = 0; i < kLines - 1; i++)
		lines[i] = lines[i + 1];
	lines[kLines - 1] = buf;
	dirty = true;
}

void overlayDraw()
{
	{
		MutexLock guard(mutex);
		if (dirty)
			for (int i = 0; i < kLines; i++)
				texts[i]->setText(lines[i].c_str());
		dirty = false;
	}
	for (GuiText* t : texts)
		t->draw();
}
