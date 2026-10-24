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
		{"Paired PC", s.pcName.empty() ? "-" : s.pcName + "  (" + s.pcIp + ")"},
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
	addText("1: NAND write test (writes isfs-spike.txt on the SD)", 14, kMuted, 48, 400);
	if (!s.message.empty())
		addText(s.message, 14, kTurquoise, 48, 380);
	addText("B: back", 16, kTurquoise, 48, 430);
}

void SettingsScreen::tick(const AppSnapshot&)
{
	uint32_t b = pressedButtons();
	if (b & INPUT_BTN_B)
		uiBack();
	if (b & INPUT_BTN_1) // T2 spike, kept as a developer check until the hardware report is in
	{
		bool sd = platform->getFileSystem()->mountStorageDevice(DEVICE_SD) == MountResult::Success;
		bool ok = sd && runIsfsSpike();
		publish([&](AppSnapshot& m) { m.message = Tr(ok ? "NAND test: write works" : "NAND test failed (see isfs-spike.txt)"); });
	}
}
