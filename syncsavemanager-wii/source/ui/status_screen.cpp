#include "ui/status_screen.h"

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
	buildHeader(window, owned, s);
	addText(title(s.phase), 28, kSurface, 48, 140);
	if (!s.message.empty())
	{
		GuiText* m = text(owned, s.message, 18, kMuted, 48, 196);
		m->setWrap(true, 544);
		window.append(m);
	}
}
