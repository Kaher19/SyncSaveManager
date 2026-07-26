// SyncSaveManager for Wii: app entry point.
// Boot/shutdown sequence follows libgui's template (third_party/libgui/source/demo.cpp).

#include "drivers/ogc/wii/WiiPlatform.h"
#include "drivers/InputController.h"
#include "drivers/Thread.h"
#include "drivers/ogc/wii/WiiNetwork.h"
#include "net/discovery.h"
#include "nand/isfs_spike.h"

static WiiPlatform platformInstance;
Platform* platform = &platformInstance;

// Tokens from spec/design-system.md; move to the generated theme in T19.
static const PixelColor kNavy = {0x14, 0x1A, 0x3A, 0xFF};
static const PixelColor kTurquoise = {0x2D, 0xD4, 0xBF, 0xFF};
static const PixelColor kIndigo = {0x55, 0x60, 0xC9, 0xFF};
static const PixelColor kCoral = {0xFF, 0x7A, 0x59, 0xFF};

static bool pressed(uint32_t button)
{
	for (InputController* c : controller)
		if (c && (c->getPadData().buttons_d & button))
			return true;
	return false;
}

int main(int, char**)
{
	PlatformConfig config;
	config.canvasWidth = 640;
	config.canvasHeight = 480;
	platform->init(config);
	platform->getVideo()->clearScreen(kNavy);
	WiiNetwork::notifyWhenUp([] {}); // starts the async bring-up

	// T3 spike: once the network is up the screen turns turquoise and a HELLO goes out every ~2 s.
	// shortcut: sends from the UI thread; moves to a worker thread in T9.
	unsigned frame = 0;
	bool netShown = false;
	while (!platform->shouldExit())
	{
		platform->getInput()->update();
		if (pressed(INPUT_BTN_HOME))
			platform->triggerExit();
		// T2 spike: button 1 probes NAND access. Indigo = write works, coral = failed. Log on SD.
		if (pressed(INPUT_BTN_1))
		{
			bool sd = platform->getFileSystem()->mountStorageDevice(DEVICE_SD) == MountResult::Success;
			platform->getVideo()->clearScreen(sd && runIsfsSpike() ? kIndigo : kCoral);
			netShown = true; // keep the result color on screen
		}
		if (WiiNetwork::isUp())
		{
			if (!netShown)
			{
				platform->getVideo()->clearScreen(kTurquoise);
				netShown = true;
			}
			if (frame % 120 == 0)
				discoveryBroadcastHello();
		}
		platform->getVideo()->render();
		frame++;
	}

	Thread::JoinAll();
	platform->requestExit();
}
