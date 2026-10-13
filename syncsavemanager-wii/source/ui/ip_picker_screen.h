#pragma once

#include "ui/ip_pick.h"
#include "ui/screen.h"

// Last-resort PC address entry with the D-pad only (§16.4). No keyboard.
class IpPickerScreen : public Screen
{
public:
	void open(const AppSnapshot& s) { pick = ipPickFrom(s.pcIp.empty() ? s.wiiIp : s.pcIp); }
	void tick(const AppSnapshot& s) override;

protected:
	void build(const AppSnapshot& s) override;

private:
	IpPick pick;
	int held = 0; // frames ▲/▼ has been held, for auto-repeat
};
