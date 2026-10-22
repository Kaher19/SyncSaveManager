#pragma once

#include "ui/screen.h"

// Two cards, Wii vs PC, and A / B / 1 (§16.6). Shows the first conflict not skipped with 1.
class ConflictScreen : public Screen
{
public:
	void open() { skipped = 0; }
	void tick(const AppSnapshot& s) override;

protected:
	void build(const AppSnapshot& s) override;

private:
	size_t skipped = 0; // conflicts passed over with "decide later" this visit
};
