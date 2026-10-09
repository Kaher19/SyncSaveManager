#pragma once

#include "ui/screen.h"

// Everything before the main screen: starting, searching, unpaired, checking... (T20/T21 refine it).
class StatusScreen : public Screen
{
protected:
	void build(const AppSnapshot& s) override;
};
