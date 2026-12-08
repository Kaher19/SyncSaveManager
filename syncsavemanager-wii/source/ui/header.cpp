#include "ui/header.h"

#include "version.h"

const char* modeLabel(const std::string& m)
{
	return m == "ask" ? "Ask first" : m == "backup_only" ? "Backup only" : m == "automatic" ? "Automatic" : "-";
}

static const char* cloudLabel(const std::string& c)
{
	return c == "active" ? "Active" : c == "no_session" ? "Signed out" : c == "offline" ? "Offline" : c == "error" ? "Error" : "Off";
}

void buildHeader(GuiWindow& window, Owned& owned, const AppSnapshot& s, bool showPc)
{
	GuiImage* m = owned.make<GuiImage>(markImage());
	m->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	m->setPosition(24, 16);
	window.append(m);
	window.append(text(owned, "SyncSaveManager", 24, kSurface, 76, 14));
	window.append(text(owned, "v" SSM_VERSION, 14, kMuted, 78, 42));

	GuiText* status = owned.make<GuiText>(
	    TrFormat("Cloud: %s  \xC2\xB7  Mode: %s", Tr(cloudLabel(s.cloud)), Tr(modeLabel(s.mode))).c_str(), 14, px(kMuted));
	status->setAlignment(ALIGN_H::RIGHT, ALIGN_V::TOP);
	status->setPosition(-24, 20);
	window.append(status);
	if (showPc && !s.pcName.empty())
	{
		GuiText* pc = owned.make<GuiText>(TrFormat("PC: %s", s.pcName.c_str()).c_str(), 14, px(kMuted));
		pc->setAlignment(ALIGN_H::RIGHT, ALIGN_V::TOP);
		pc->setPosition(-24, 42);
		window.append(pc);
	}
	GuiShape* rule = owned.make<GuiShape>(592, 1);
	rule->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
	rule->setPosition(24, 70);
	rule->setPaint(GuiPaint().color(px(kIndigo)));
	window.append(rule);
}
