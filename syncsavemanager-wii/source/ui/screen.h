#pragma once

#include "app_state.h"
#include "ui/ui.h"

// One screen: rebuilt from the snapshot whenever it changes, polled every frame.
class Screen
{
public:
	virtual ~Screen() = default;
	void rebuild(const AppSnapshot& s)
	{
		window.removeAll();
		owned.clear();
		build(s);
	}
	virtual void tick(const AppSnapshot&) {} // per frame, after window.update()
	GuiWindow window{640, 480};

protected:
	virtual void build(const AppSnapshot& s) = 0;
	template <typename T, typename... A>
	T* add(A&&... args)
	{
		T* e = owned.make<T>(std::forward<A>(args)...);
		window.append(e);
		return e;
	}
	void addText(const std::string& msgid, int size, Rgba color, int x, int y) { window.append(text(owned, msgid, size, color, x, y)); }
	GuiButton* addButton(const char* msgid, const char* hint, int x, int y, int w)
	{
		GuiButton* b = button(owned, msgid, hint, x, y, w);
		window.append(b);
		return b;
	}
	Owned owned;
};

// Buttons pressed this frame on any controller.
uint32_t pressedButtons();

// UI-only navigation (main.cpp): screens that don't depend on the worker's phase.
void uiOpenIpPicker();
void uiOpenSettings();
void uiOpenConflicts();
void uiBack();
void uiDismissSummary(unsigned summaryId);
