// SyncSaveManager for Wii: app entry point and UI loop.
// Boot/shutdown sequence follows libgui's template (third_party/libgui/source/demo.cpp).

#include "drivers/ogc/wii/WiiPlatform.h"
#include "drivers/InputController.h"
#include "drivers/Thread.h"
#include "drivers/Logger.h"
#include "libgui/GuiTextRenderer.h"
#include "font_ttf.h"
#include "app.h"
#include "version.h"
#include "app_state.h"
#include "net/entropy.h"
#include "ui/conflict_screen.h"
#include "ui/ip_picker_screen.h"
#include "ui/settings_screen.h"
#include "ui/main_screen.h"
#include "ui/status_screen.h"
#include "ui/summary_screen.h"

static WiiPlatform platformInstance;
Platform* platform = &platformInstance;

enum class UiMode { Auto, IpPicker, Settings, Conflicts };
static UiMode uiMode = UiMode::Auto;
void uiOpenIpPicker() { uiMode = UiMode::IpPicker; }
void uiOpenSettings() { uiMode = UiMode::Settings; }
void uiOpenConflicts() { uiMode = UiMode::Conflicts; }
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
		const char* titles[] = {"Wii Sports", "Mario Kart Wii", "Super Mario Galaxy 2", "Super Smash Bros. Brawl", "Super Paper Mario",
		                        "The Legend of Zelda: Skyward Sword", "The Legend of Zelda: Twilight Princess",
		                        "New Super Mario Bros. Wii", "", "Xenoblade Chronicles"};
		for (int i = 0; i < 10; i++)
		{
			GameRow g;
			g.id = ids[i];
			g.state = states[i];
			g.action = "none";
			g.hash = "9db183e2b3f2616170d903a13c2699fc5e73c104717fa073f7838ed96d7a0d95";
			g.title = titles[i];
			g.region = "NTSC-U";
			g.publisher = i == 8 ? "" : "Nintendo";
			g.year = i == 8 ? "" : "2008";
			g.files = 2 + i;
			g.bytes = 16384u * (i + 1);
			s.games.push_back(g);
		}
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
	LOG("boot: platform up, version %s", SSM_VERSION);
	platform->getVideo()->clearScreen(px(kNavy));
	fontSystem = new GuiTextRenderer(font_ttf, font_ttf_size, platform->getVideo()->getGlyphRenderer(),
	                                 platform->getVideo()->getUIScale());
	LOG("boot: font loaded");
	uiInit();
	LOG("boot: ui assets loaded");
#ifdef SSM_MOCK_UI
	publishMock();
#else
	appStart();
	LOG("boot: worker started");
#endif

	MainScreen mainScreen;
	StatusScreen statusScreen;
	IpPickerScreen ipScreen;
	SummaryScreen summaryScreen;
	ConflictScreen conflictScreen;
	SettingsScreen settingsScreen;
	unsigned rumbledFor = 0;
	int rumbleFrames = 0;
	Screen* shown = nullptr;
	unsigned shownVersion = ~0u;
	while (!platform->shouldExit())
	{
		platform->getInput()->update();
		uint32_t b = pressedButtons();
		// HOME, Power and Reset all leave through JoinAll below, which waits for a NAND write to finish.
		if ((b & INPUT_BTN_HOME) || platform->getSystemEvent() == SystemEvent::ResetRequested)
			platform->triggerExit();
		entropyStir(); // frame timing and button presses feed the pool

		AppSnapshot snap = snapshot();
		if ((b & INPUT_BTN_2) && snap.phase == Phase::Unpaired)
			appRequestPair();
		else if ((b & INPUT_BTN_2) && snap.phase == Phase::Ready && !snap.updateVersion.empty() && uiMode == UiMode::Auto)
			appRequestUpdate();
		if (snap.summaryId != rumbledFor && (snap.summary.conflicts || snap.summary.errors))
		{
			rumbledFor = snap.summaryId;
			rumbleFrames = 18; // ~0.3 s, only for conflicts and errors (§19.6)
		}
		for (int ch = 0; ch < 4; ch++)
			platform->getInput()->setRumble(ch, rumbleFrames > 0);
		if (rumbleFrames > 0)
			rumbleFrames--;
		bool busy = snap.phase == Phase::Syncing || snap.phase == Phase::Checking;
		Screen* want = uiMode == UiMode::IpPicker ? (Screen*)&ipScreen
		               : uiMode == UiMode::Settings ? (Screen*)&settingsScreen
		               : uiMode == UiMode::Conflicts && !busy ? (Screen*)&conflictScreen
		               : snap.phase == Phase::Ready && snap.haveSummary && snap.summaryId != dismissedSummary ? (Screen*)&summaryScreen
		               : snap.phase == Phase::Ready ? (Screen*)&mainScreen
		                                            : (Screen*)&statusScreen;
		if (want == &ipScreen && shown != &ipScreen)
			ipScreen.open(snap);
		if (want == &conflictScreen && shown != &conflictScreen && shown != &statusScreen)
			conflictScreen.open();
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
		static unsigned frames = 0;
		if (++frames == 1 || frames == 300)
			LOG("ui: frame %u rendered", frames);
	}
	LOG("exit: leaving the main loop");

	for (int ch = 0; ch < 4; ch++)
		platform->getInput()->setRumble(ch, false);
	if (appIsWritingNand())
	{
		// One last frame so the wait in JoinAll isn't a frozen screen.
		publish([](AppSnapshot& s) {
			s.phase = Phase::Syncing;
			s.message = Tr("Finishing the copy before closing... do not turn off the Wii.");
		});
		AppSnapshot snap = snapshot();
		statusScreen.rebuild(snap);
		statusScreen.window.draw();
		platform->getVideo()->render();
	}
	Thread::JoinAll();
	platform->requestExit();
}
