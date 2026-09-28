// SyncSaveManager for Wii: app entry point.
// Boot/shutdown sequence follows libgui's template (third_party/libgui/source/demo.cpp).

#include "drivers/ogc/wii/WiiPlatform.h"
#include "drivers/InputController.h"
#include "drivers/Thread.h"
#include "libgui/GuiTextRenderer.h"
#include "font_ttf.h"
#include "app.h"
#include "net/entropy.h"
#include "debug/overlay.h"
#include "nand/isfs_spike.h"

static WiiPlatform platformInstance;
Platform* platform = &platformInstance;

// Tokens from spec/design-system.md; move to the generated theme in T19.
static const PixelColor kNavy = {0x14, 0x1A, 0x3A, 0xFF};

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
	fontSystem = new GuiTextRenderer(font_ttf, font_ttf_size, platform->getVideo()->getGlyphRenderer(),
	                                 platform->getVideo()->getUIScale());
	overlayInit();
	appStart();

	while (!platform->shouldExit())
	{
		platform->getInput()->update();
		if (pressed(INPUT_BTN_HOME))
			platform->triggerExit();
		// T2 spike: button 1 probes NAND access; result logged on screen and on SD.
		if (pressed(INPUT_BTN_1))
		{
			bool sd = platform->getFileSystem()->mountStorageDevice(DEVICE_SD) == MountResult::Success;
			overlayLog("NAND test: %s", !sd ? "no SD card" : runIsfsSpike() ? "write works" : "FAILED (see isfs-spike.txt)");
		}
		if (pressed(INPUT_BTN_A))
			appRequestSync();
		if (pressed(INPUT_BTN_2))
			appRequestPair();
		entropyStir(); // frame timing and button presses feed the pool
		overlayDraw();
		platform->getVideo()->render();
	}

	Thread::JoinAll();
	platform->requestExit();
}
