#pragma once

#include "ui/screen.h"

// Two cards, Wii vs PC, each with its "keep" button, plus Decide later and Back (§16.6).
// Shows the first conflict not passed over with Decide later.
class ConflictScreen : public Screen
{
public:
	void open() { skipped = 0; }
	void tick(const AppSnapshot& s) override;

protected:
	void build(const AppSnapshot& s) override;

private:
	size_t skipped = 0; // conflicts passed over with "Decide later" this visit
	GuiButton* keepWii = nullptr;
	GuiButton* keepPc = nullptr;
	GuiButton* later = nullptr;
	GuiButton* back = nullptr;
};
