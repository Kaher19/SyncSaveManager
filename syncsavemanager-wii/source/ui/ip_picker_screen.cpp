#include "ui/ip_picker_screen.h"

#include <stdio.h>

#include "app.h"
#include "drivers/InputController.h"
#include "ui/header.h"

void IpPickerScreen::build(const AppSnapshot& s)
{
	buildHeader(window, owned, s);
	addText("Enter your PC's IP address", 26, kSurface, 48, 110);
	GuiText* hint = text(owned, "You can see it with ipconfig on the PC, or in your router.", 16, kMuted, 48, 150);
	hint->setWrap(true, 544);
	window.append(hint);
	for (int i = 0; i < 4; i++)
	{
		int x = 72 + i * 128;
		GuiShape* box = add<GuiShape>(104, 64);
		box->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
		box->setPosition(x, 210);
		box->setCorners(GuiCorners(12));
		GuiPaint paint = GuiPaint().color(px(kIndigo, 0x40));
		box->setPaint(i == pick.field ? paint.stroke(3, px(kTurquoise)) : paint.stroke(1, px(kIndigo)));
		char num[4];
		snprintf(num, sizeof(num), "%u", pick.octet[i]);
		GuiText* t = add<GuiText>(num, 30, px(kSurface));
		t->setAlignment(ALIGN_H::CENTRE, ALIGN_V::TOP);
		t->setPosition(x + 52 - 320, 224);
		if (i < 3)
			addText(".", 30, kMuted, x + 112, 228);
	}
	GuiText* keys = text(owned, "Up/Down: change  \xC2\xB7  Left/Right: move  \xC2\xB7  A: connect  \xC2\xB7  B: back", 16, kMuted, 48, 310);
	keys->setWrap(true, 544);
	window.append(keys);
}

void IpPickerScreen::tick(const AppSnapshot& s)
{
	uint32_t d = pressedButtons(), h = 0;
	for (InputController* c : controller)
		if (c)
			h |= c->getPadData().buttons_h;
	int step = 0;
	if (h & (INPUT_BTN_UP | INPUT_BTN_DOWN))
		held++;
	else
		held = 0;
	bool repeat = held > 20 && held % 4 == 0; // after ~1/3 s, 15 steps per second
	if ((d & INPUT_BTN_UP) || (repeat && (h & INPUT_BTN_UP)))
		step = 1;
	if ((d & INPUT_BTN_DOWN) || (repeat && (h & INPUT_BTN_DOWN)))
		step = -1;
	int move = (d & INPUT_BTN_RIGHT) ? 1 : (d & INPUT_BTN_LEFT) ? -1 : 0;
	if (step || move)
	{
		pick.step(step);
		pick.move(move);
		rebuild(s);
	}
	if (d & INPUT_BTN_A)
	{
		appSetPcIp(pick.address());
		uiBack();
	}
	else if (d & INPUT_BTN_B)
		uiBack();
}
