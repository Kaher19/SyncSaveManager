// SyncSaveManager for Wii: app entry point.
// Boot/shutdown sequence follows libgui's template (third_party/libgui/source/demo.cpp).

#include "drivers/ogc/wii/WiiPlatform.h"
#include "drivers/InputController.h"
#include "drivers/Thread.h"

static WiiPlatform platformInstance;
Platform* platform = &platformInstance;

// `navy` token from spec/design-system.md; moves to the generated theme in T19.
static const PixelColor kNavy = {0x14, 0x1A, 0x3A, 0xFF};

static bool homePressed()
{
	for (InputController* c : controller)
		if (c && (c->getPadData().buttons_d & INPUT_BTN_HOME))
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

	while (!platform->shouldExit())
	{
		platform->getInput()->update();
		if (homePressed())
			platform->triggerExit();
		platform->getVideo()->render();
	}

	Thread::JoinAll();
	platform->requestExit();
}
