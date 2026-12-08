#include "ui/ip_picker_screen.h"

#include <stdio.h>

#include "app.h"
#include "net/ip_memory.h"
#include "ui/header.h"

// SPEC-offline-home-sounds-ip-memory §4: the last IPs that worked, other than the one in the selector.
std::vector<std::string> IpPickerScreen::recentFor(const AppSnapshot& s) const
{
	return recentIps({{"recent_ips", s.recentIpList}}, pick.text());
}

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
	recentShown = recentFor(s);
	for (size_t i = 0; i < 2; i++)
	{
		recent[i] = nullptr;
		if (i >= recentShown.size())
			continue;
		if (i == 0)
			addText("Recent", 16, kMuted, 48, 350);
		recentHint[i] = TrFormat("Connect to the PC at %s now.", recentShown[i].c_str());
		int x = 140 + (int)i * 230;
		recent[i] = addButton(recentShown[i], recentHint[i].c_str(), x, 340, 214);
		GuiImage* icon = owned.make<GuiImage>(connectImage());
		icon->setAlignment(ALIGN_H::LEFT, ALIGN_V::MIDDLE);
		icon->setPosition(14, 0);
		recent[i]->setIcon(icon);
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

void IpPickerScreen::tick(const AppSnapshot& s)
{
	bool onArrow = false;
	GuiButton* focused = nullptr; // the arrow in use, to keep focus on it if the recent list changes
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
			if (b->getState() == STATE::SELECTED && (heldButtons() & INPUT_BTN_A))
				onArrow = true;
			if (repeatStep(b, held))
				step(i, d);
			if (b->getState() == STATE::SELECTED)
				focused = b;
		}
	}
	if (!onArrow)
		held = 0;
	for (int i = 0; i < 2; i++)
		if (clicked(recent[i]))
		{
			appSetPcIp(ipPickFrom(recentShown[i]).address()); // one click connects (§4)
			uiBack();
			return;
		}
	if (clicked(connect))
	{
		appSetPcIp(pick.address());
		uiBack();
		return;
	}
	if (clicked(back) || (pressedButtons() & INPUT_BTN_B))
	{
		uiBack();
		return;
	}
	if (recentFor(s) != recentShown) // the selector reached (or left) a recent IP
	{
		int arrow = -1;
		for (int i = 0; i < 8; i++)
			if ((i < 4 ? up[i] : down[i - 4]) == focused)
				arrow = i;
		rebuild(s);
		if (arrow >= 0)
		{
			connect->setState(STATE::DEFAULT);
			(arrow < 4 ? up[arrow] : down[arrow - 4])->setState(STATE::SELECTED);
		}
	}
}
