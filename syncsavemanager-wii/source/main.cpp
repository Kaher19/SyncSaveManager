// SyncSaveManager for Wii: app entry point and UI loop.
// Boot/shutdown sequence follows libgui's template (third_party/libgui/source/demo.cpp).

#include "drivers/ogc/wii/WiiPlatform.h"
#include "drivers/InputController.h"
#include "drivers/Thread.h"
#include "libgui/GuiTextRenderer.h"
#include "font_ttf.h"
#include "app.h"
#include "app_state.h"
#include "nand/isfs_spike.h"
#include "net/entropy.h"
#include "ui/ip_picker_screen.h"
#include "ui/main_screen.h"
#include "ui/status_screen.h"
#include "ui/summary_screen.h"

static WiiPlatform platformInstance;
Platform* platform = &platformInstance;

enum class UiMode { Auto, IpPicker, Settings };
static UiMode uiMode = UiMode::Auto;
void uiOpenIpPicker() { uiMode = UiMode::IpPicker; }
// shortcut: no settings screen until T22.
void uiOpenSettings() {}
void uiBack() { uiMode = UiMode::Auto; }
static unsigned dismissedSummary = 0;
void uiDismissSummary(unsigned id) { dismissedSummary = id; }

uint32_t pressedButtons()
{
	uint32_t b = 0;
	for (InputController* c : controller)
		if (c)
			b |= c->getPadData().buttons_d;
	return b;
}

#ifdef SSM_MOCK_UI
// MOCK=1 build: every state on screen, no network (for checking the UI in Dolphin).
static void publishMock()
{
	publish([](AppSnapshot& s) {
		s.phase = Phase::Ready;
		s.pcName = "DESKTOP-PC";
		s.mode = "automatic";
		s.cloud = "disabled";
		const char* states[] = {"up_to_date", "pending_upload", "pending_download", "conflict", "unverified", "no_cloud",
		                        "up_to_date", "no_cloud", "up_to_date", "conflict"};
		const char* ids[] = {"RSPE", "RMCE", "SB4E", "RSBE", "R8PE", "SOUE", "RZDE", "SMNE", "RHAE", "SX4E"};
		for (int i = 0; i < 10; i++)
			s.games.push_back({ids[i], states[i], "none", "9db183e2b3f2616170d903a13c2699fc5e73c104717fa073f7838ed96d7a0d95"});
		s.message = "3 up to date \xC2\xB7 1 uploaded \xC2\xB7 2 conflicts";
	});
}
#endif

int main(int, char**)
{
	PlatformConfig config;
	config.canvasWidth = 640;
	config.canvasHeight = 480;
	platform->init(config);
	platform->getVideo()->clearScreen(px(kNavy));
	fontSystem = new GuiTextRenderer(font_ttf, font_ttf_size, platform->getVideo()->getGlyphRenderer(),
	                                 platform->getVideo()->getUIScale());
	uiInit();
#ifdef SSM_MOCK_UI
	publishMock();
#else
	appStart();
#endif

	MainScreen mainScreen;
	StatusScreen statusScreen;
	IpPickerScreen ipScreen;
	SummaryScreen summaryScreen;
	Screen* shown = nullptr;
	unsigned shownVersion = ~0u;
	while (!platform->shouldExit())
	{
		platform->getInput()->update();
		uint32_t b = pressedButtons();
		if (b & INPUT_BTN_HOME)
			platform->triggerExit();
		// T2 spike: button 1 probes NAND access; the result is logged on SD (isfs-spike.txt).
		if (b & INPUT_BTN_1)
		{
			bool sd = platform->getFileSystem()->mountStorageDevice(DEVICE_SD) == MountResult::Success;
			bool ok = sd && runIsfsSpike();
			publish([&](AppSnapshot& s) { s.message = ok ? "NAND test: write works" : "NAND test failed (see isfs-spike.txt)"; });
		}
		if (b & INPUT_BTN_2)
			appRequestPair();
		entropyStir(); // frame timing and button presses feed the pool

		AppSnapshot snap = snapshot();
		Screen* want = uiMode == UiMode::IpPicker ? (Screen*)&ipScreen
		               : snap.phase == Phase::Ready && snap.haveSummary && snap.summaryId != dismissedSummary ? (Screen*)&summaryScreen
		               : snap.phase == Phase::Ready ? (Screen*)&mainScreen
		                                            : (Screen*)&statusScreen;
		if (want == &ipScreen && shown != &ipScreen)
			ipScreen.open(snap);
		if (want != shown || snap.version != shownVersion)
		{
			want->rebuild(snap);
			shown = want;
			shownVersion = snap.version;
		}
		for (int i = 3; i >= 0; i--)
			shown->window.update(controller[i]);
		shown->tick(snap);
		shown->window.draw();
		platform->getVideo()->render();
	}

	Thread::JoinAll();
	platform->requestExit();
}
