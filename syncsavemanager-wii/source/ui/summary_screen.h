#pragma once

#include "ui/screen.h"

// After each sync run: the counts (§16.5). A continues to the main screen.
class SummaryScreen : public Screen
{
public:
	void tick(const AppSnapshot& s) override;

protected:
	void build(const AppSnapshot& s) override;

private:
	GuiButton* ok = nullptr;
};
