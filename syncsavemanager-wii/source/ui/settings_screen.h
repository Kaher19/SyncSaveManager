#pragma once

#include "ui/screen.h"

// Read-only settings (§19.5): mode, paired PC, versions. Back (or B) goes back.
class SettingsScreen : public Screen
{
public:
	void tick(const AppSnapshot& s) override;

protected:
	void build(const AppSnapshot& s) override;

private:
	GuiButton* nandTest = nullptr;
	GuiButton* back = nullptr;
};
