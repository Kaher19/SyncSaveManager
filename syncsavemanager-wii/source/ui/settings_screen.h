#pragma once

#include "ui/screen.h"

// Settings (§19.5): mode, paired PC, versions, and Change PC IP. Back (or B) goes back.
class SettingsScreen : public Screen
{
public:
	void tick(const AppSnapshot& s) override;

protected:
	void build(const AppSnapshot& s) override;

private:
	GuiButton* changeIp = nullptr;
	GuiButton* nandTest = nullptr;
	GuiButton* back = nullptr;
};
