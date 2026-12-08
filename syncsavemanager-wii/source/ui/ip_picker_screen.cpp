#include "ui/ip_picker_screen.h"

#include <stdio.h>

#include "app.h"
#include "drivers/InputController.h"
#include "ui/header.h"

void IpPickerScreen::build(const AppSnapshot& s)
{
	buildHeader(window, owned, s);
	addText("Enter your PC's IP address", 26, kSurface, 48, 88);
	GuiText* hint = text(owned, "SyncSaveManager shows it in the PC window as \"This PC\".", 16, kMuted, 48, 124);
	hint->setWrap(true, 544);
	window.append(hint);
	for (int i = 0; i < 4; i++)
	{
		int x = 72 + i * 128;
		up[i] = addButton("\xE2\x86\x91", "Raise this number. Hold A to go faster.", x + 32, 160, 40);
		GuiShape* box = add<GuiShape>(104, 60);
		box->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
		box->setPosition(x, 206);
		box->setCorners(GuiCorners(12));
		box->setPaint(GuiPaint().color(px(kIndigo, 0x40)).stroke(1, px(kIndigo)));
		char n[4];
		snprintf(n, sizeof(n), "%u", pick.octet[i]);
		num[i] = add<GuiText>(nullptr, 30, px(kSurface));
		num[i]->setRawText(n);
		num[i]->setAlignment(ALIGN_H::CENTRE, ALIGN_V::TOP);
		num[i]->setPosition(x + 52 - 320, 218);
		if (i < 3)
			addText(".", 30, kMuted, x + 112, 222);
		down[i] = addButton("\xE2\x86\x93", "Lower this number. Hold A to go faster.", x + 32, 274, 40);
	}
	connect = addButton("Connect", "Look for SyncSaveManager at this address.", 24, kButtonsY, 220);
	back = addButton("Back", "Return without changing anything.", 412, kButtonsY, 180);
	connect->setState(STATE::SELECTED);
}

void IpPickerScreen::step(int field, int delta)
{
	pick.field = field;
	pick.step(delta);
	char n[4];
	snprintf(n, sizeof(n), "%u", pick.octet[field]);
	num[field]->setRawText(n); // no rebuild: keeps the pointer/D-pad focus where it is
}

void IpPickerScreen::tick(const AppSnapshot&)
{
	uint32_t h = 0;
	for (InputController* c : controller)
		if (c)
			h |= c->getPadData().buttons_h;
	bool onArrow = false;
	for (int i = 0; i < 4; i++)
	{
		for (int d : {1, -1})
		{
			GuiButton* b = d > 0 ? up[i] : down[i];
			if (clicked(b))
			{
				step(i, d);
				held = 0;
			}
			if (b->getState() == STATE::SELECTED && (h & INPUT_BTN_A))
			{
				onArrow = true;
				if (++held > 20 && held % 4 == 0) // after ~1/3 s, 15 steps per second
				{
					step(i, d);
					playRepeatClick();
				}
			}
		}
	}
	if (!onArrow)
		held = 0;
	if (clicked(connect))
	{
		appSetPcIp(pick.address());
		uiBack();
	}
	else if (clicked(back) || (pressedButtons() & INPUT_BTN_B))
		uiBack();
}
