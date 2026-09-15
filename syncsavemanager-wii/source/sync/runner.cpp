#include "sync/runner.h"

Step planStep(const CheckReply& r, const std::string& mode, Step& pending)
{
	pending = Step::None;
	Step s = r.action == "get"    ? Step::Get
	         : r.action == "put"  ? Step::Put
	         : r.action == "ask"  ? Step::Conflict
	         : r.action == "wait" ? Step::Wait
	                              : Step::None;
	if ((s == Step::Get || s == Step::Put) && mode == "ask")
	{
		pending = s;
		return Step::Confirm;
	}
	return s;
}

// shortcut: English only; moves to the UTF-8 string table (es/en) with wii-ui (T19).
std::string Summary::line() const
{
	std::string out = std::to_string(upToDate) + " up to date";
	auto add = [&](int n, const char* one, const char* many) {
		if (n > 0)
			out += " \xC2\xB7 " + std::to_string(n) + " " + (n == 1 ? one : many);
	};
	add(uploaded, "uploaded", "uploaded");
	add(downloaded, "downloaded", "downloaded");
	add(conflicts, "conflict", "conflicts");
	add(pending, "pending", "pending");
	add(errors, "error", "errors");
	return out;
}
