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
		hints.clear();
		hintShown = nullptr;
		build(s);
		hintBar = add<GuiText>(nullptr, 14, px(kMuted)); // not text(owned, ""): msgid "" is the .mo header
		hintBar->setAlignment(ALIGN_H::LEFT, ALIGN_V::TOP);
		hintBar->setPosition(24, kHintY);
	}
	// Per frame, after tick(): the hint bar describes the button under the pointer (or with D-pad focus).
	void updateHint()
	{
		const char* want = "";
		for (auto& h : hints)
			if (h.first->getState() == STATE::SELECTED || h.first->getState() == STATE::HELD)
				want = h.second;
		if (want != hintShown)
		{
			hintShown = want;
			if (*want)
				hintBar->setText(want);
			else
				hintBar->setRawText("");
		}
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
	// `hint` (a msgid) is what the hint bar says while this button is pointed at.
	GuiButton* addButton(const std::string& label, const char* hint, int x, int y, int w, Rgba fill = kIndigo)
	{
		GuiButton* b = button(owned, label, x, y, w, fill);
		window.append(b);
		hints.push_back({b, hint});
		return b;
	}
	Owned owned;

private:
	std::vector<std::pair<GuiButton*, const char*>> hints;
	GuiText* hintBar = nullptr;
	const char* hintShown = nullptr;
};

// True once per click (and re-arms the button).
inline bool clicked(GuiButton* b)
{
	if (!b || b->getState() != STATE::CLICKED)
		return false;
	b->resetState();
	return true;
}

// Buttons pressed this frame / held down, on any controller.
uint32_t pressedButtons();
uint32_t heldButtons();

// Hold-to-repeat for ▲/▼ buttons: true on the frames a held A should step again (after ~1/3 s, 15 per second),
// with a click each time. `held` counts frames; reset it to 0 when A is released or the button changes.
inline bool repeatStep(GuiButton* b, int& held)
{
	if (!b || b->getState() != STATE::SELECTED || !(heldButtons() & INPUT_BTN_A))
		return false;
	if (++held <= 20 || held % 4 != 0)
		return false;
	playRepeatClick();
	return true;
}

// UI-only navigation (main.cpp): screens that don't depend on the worker's phase.
void uiOpenIpPicker();
void uiOpenSettings();
void uiOpenConflicts();
void uiBack();
void uiDismissSummary(unsigned summaryId);
