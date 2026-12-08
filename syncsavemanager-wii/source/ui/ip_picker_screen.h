#pragma once

#include "ui/ip_pick.h"
#include "ui/screen.h"

// Last-resort PC address entry (§16.4): ↑/↓ buttons per number, no keyboard. Pointer or D-pad focus + A.
class IpPickerScreen : public Screen
{
public:
	void open(const AppSnapshot& s) { pick = ipPickFrom(!s.pcIp.empty() ? s.pcIp : !s.mainIp.empty() ? s.mainIp : s.wiiIp); }
	void tick(const AppSnapshot& s) override;

protected:
	void build(const AppSnapshot& s) override;

private:
	IpPick pick;
	int held = 0; // frames A has been held on an arrow, for auto-repeat
	GuiButton* up[4] = {};
	GuiButton* down[4] = {};
	GuiText* num[4] = {};
	GuiButton* connect = nullptr;
	GuiButton* back = nullptr;
	GuiButton* recent[2] = {};
	std::vector<std::string> recentShown; // the IPs on those buttons
	std::string recentHint[2];            // their hint text, kept alive for the hint bar
	void step(int field, int delta);
	std::vector<std::string> recentFor(const AppSnapshot& s) const;
};
