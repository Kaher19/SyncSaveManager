#include "ui/settings_screen.h"

#include "drivers/Platform.h"
#include "nand/isfs_spike.h"
#include "ui/header.h"
#include "version.h"

void SettingsScreen::build(const AppSnapshot& s)
{
	buildHeader(window, owned, s);
	addText("Settings", 28, kSurface, 48, 96);
	struct { const char* label; std::string value; } rows[] = {
		{"Sync mode", Tr(modeLabel(s.mode))},
		{"Paired PC", !s.pcName.empty() ? s.pcName + "  (" + s.pcIp + ")" : !s.mainIp.empty() ? s.mainIp : "-"},
		{"This Wii", s.consoleId.empty() ? "-" : s.consoleId + "  (" + s.wiiIp + ")"},
		{"App version", SSM_VERSION},
	};
	int y = 150;
	for (auto& r : rows)
	{
		addText(r.label, 16, kMuted, 48, y);
		addText(r.value, 18, kSurface, 220, y - 1);
		y += 40;
	}
	addText("The sync mode is changed on the PC.", 16, kMuted, 48, y + 10);
	if (!s.message.empty())
		addText(s.message, 14, kTurquoise, 280, 362); // beside Change PC IP
	changeIp = addButton("Change PC IP", "Choose the PC's address yourself (shown as \"This PC\" in its window).", 24, 350, 240);
	nandTest = addButton("NAND write test", "Developer check: writes and deletes a test file in the Wii's memory; report in isfs-spike.txt on the SD.", 24, kButtonsY, 240);
	back = addButton("Back", "Return to the list of games.", 412, kButtonsY, 180);
	back->setState(STATE::SELECTED);
}

void SettingsScreen::tick(const AppSnapshot&)
{
	if (clicked(back) || (pressedButtons() & INPUT_BTN_B))
		uiBack();
	if (clicked(changeIp))
		uiOpenIpPicker();
	if (clicked(nandTest)) // T2 spike, kept as a developer check
	{
		bool sd = platform->getFileSystem()->mountStorageDevice(DEVICE_SD) == MountResult::Success;
		bool ok = sd && runIsfsSpike();
		publish([&](AppSnapshot& m) { m.message = Tr(ok ? "NAND test: write works" : "NAND test failed (see isfs-spike.txt)"); });
	}
}
