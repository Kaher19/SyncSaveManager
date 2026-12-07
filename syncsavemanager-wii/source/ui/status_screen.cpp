#include "ui/status_screen.h"

#include "app.h"
#include "ui/header.h"

static const char* title(Phase p)
{
	switch (p)
	{
	case Phase::Starting: return "Starting the network...";
	case Phase::NoNetwork: return "No network";
	case Phase::NoSd: return "Insert an SD card";
	case Phase::Searching: return "Looking for your PC...";
	case Phase::Unpaired: return "Pair this Wii";
	case Phase::Pairing: return "Compare the code";
	case Phase::BadPc: return "Could not verify the PC";
	case Phase::Checking: return "Checking your saves...";
	case Phase::Syncing: return "Copying...";
	case Phase::Ready: break;
	}
	return "";
}

void StatusScreen::build(const AppSnapshot& s)
{
	cancel = pair = enterIp = nullptr;
	buildHeader(window, owned, s);
	addText(title(s.phase), 28, kSurface, 48, 140);
	if (!s.message.empty())
	{
		GuiText* m = text(owned, s.message, 18, kMuted, 48, 196);
		m->setWrap(true, 544);
		window.append(m);
	}
	if (s.phase == Phase::Searching && !s.wiiIp.empty())
		addText(TrFormat("This Wii: %s  \xC2\xB7  the PC window shows its own address.", s.wiiIp.c_str()), 16, kMuted, 48, 260);
	if (s.phase == Phase::Searching && s.offerIpPicker)
	{
		addText("Not found yet? Enter the address the PC window shows.", 16, kTurquoise, 48, 300);
		enterIp = addButton("Enter the PC's IP", "Type the PC's address with on-screen arrows (shown as \"This PC\" in its window).", 48, 330, 280);
		enterIp->setState(STATE::SELECTED);
	}
	if (s.phase == Phase::Unpaired)
	{
		pair = addButton("Pair", "Start pairing with the PC. Click \"Allow new console\" there first.", 48, 300, 220);
		pair->setState(STATE::SELECTED);
	}
	if ((s.phase == Phase::Checking || s.phase == Phase::Syncing) && s.total > 0)
	{
		GuiShape* track = add<GuiShape>(544, 14);
		track->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
		track->setPosition(48, 260);
		track->setCapsule();
		track->setPaint(GuiPaint().color(px(kIndigo, 0x50)));
		int w = 544 * s.done / s.total;
		if (w > 14)
		{
			GuiShape* bar = add<GuiShape>(w, 14);
			bar->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
			bar->setPosition(48, 260);
			bar->setCapsule();
			bar->setPaint(GuiPaint().color(px(kTurquoise)));
		}
		addText(TrFormat("%s  (%d of %d)", s.currentGame.c_str(), s.done + 1, s.total), 16, kSurface, 48, 284);
		cancel = addButton("Cancel", "Stop after the current game. A copy in progress always finishes.", 24, kButtonsY, 180);
	}
	if (s.phase == Phase::Pairing)
	{
		GuiText* code = add<GuiText>(s.code.c_str(), 72, px(kTurquoise));
		code->setAlignment(ALIGN_H::CENTRE, ALIGN_V::TOP);
		code->setPosition(0, 270);
	}
}

void StatusScreen::tick(const AppSnapshot& s)
{
	bool running = s.phase == Phase::Checking || s.phase == Phase::Syncing;
	if (running && cancel && ((pressedButtons() & INPUT_BTN_B) || cancel->getState() == STATE::CLICKED))
	{
		cancel->resetState();
		appRequestCancel();
		publish([](AppSnapshot& m) { m.message = Tr("Stopping after this game..."); });
	}
	if (s.phase == Phase::Unpaired && pair && pair->getState() == STATE::CLICKED)
	{
		pair->resetState();
		appRequestPair();
	}
	if (s.phase == Phase::Searching && s.offerIpPicker && clicked(enterIp))
		uiOpenIpPicker();
}
