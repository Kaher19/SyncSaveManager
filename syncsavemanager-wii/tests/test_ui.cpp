// Host tests for source/ui/state_style.cpp: the six states map to the design-system icon, token and label.
#include <string.h>

#include <fstream>
#include <string>

#include "ui/ip_pick.h"
#include "ui/state_style.h"
#include "check.h"

static bool same(Rgba a, Rgba b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; }

// UTF-8 characters, not bytes ("Al día" is 6).
static size_t chars(const std::string& s)
{
	size_t n = 0;
	for (unsigned char c : s)
		n += (c & 0xC0) != 0x80;
	return n;
}

// The msgstr for `msgid` in data/es.lang ("" if missing). Run from syncsavemanager-wii/ (Makefile.host does).
static std::string spanish(const std::string& msgid)
{
	std::ifstream f("data/es.lang");
	std::string line, want = "msgid \"" + msgid + "\"";
	while (std::getline(f, line))
		if (line == want && std::getline(f, line) && line.rfind("msgstr \"", 0) == 0)
			return line.substr(8, line.size() - 9);
	return "";
}

int main()
{
	// SPEC-offline-home-sounds-ip-memory §5: short names; icon-only where the icon defines itself (✓ ↑ ↓).
	struct Row { const char* state; StateIcon icon; Rgba color; const char* label; bool iconOnly; } rows[] = {
		{"up_to_date", StateIcon::UpToDate, kTurquoise, "Synced", true},
		{"pending_upload", StateIcon::PendingUpload, kIndigoLight, "Upload", true},
		{"pending_download", StateIcon::PendingDownload, kIndigoLight, "Download", true},
		{"conflict", StateIcon::Conflict, kCoral, "Conflict", false},
		{"unverified", StateIcon::Unverified, kMuted, "Unchecked", false},
		{"no_cloud", StateIcon::NoCloud, kMuted, "No cloud", false},
		{"something_new", StateIcon::Unverified, kMuted, "Unchecked", false},
	};
	for (const Row& r : rows)
	{
		StateStyle s = styleFor(r.state);
		CHECK(s.icon == r.icon && same(s.color, r.color) && strcmp(s.label, r.label) == 0);
		CHECK(s.iconOnly == r.iconOnly);
		CHECK(s.sentence && *s.sentence);
		// A shown label fits the state column in both languages.
		CHECK(chars(s.label) <= 11);
		std::string es = spanish(s.label);
		CHECK(!es.empty());
		CHECK(chars(es) <= 11);
	}
	CHECK(strcmp(styleFor("conflict").sentence, styleFor("up_to_date").sentence) != 0);
	IpPick p = ipPickFrom("192.168.1.20");
	CHECK_EQ(p.text(), "192.168.1.20");
	p.step(-21);
	CHECK_EQ(p.text(), "192.168.1.255"); // wraps below 0
	p.step(1);
	CHECK_EQ(p.text(), "192.168.1.0");
	p.move(-1);
	p.step(10);
	CHECK_EQ(p.text(), "192.168.11.0");
	p.move(-9);
	CHECK(p.field == 0);
	p.move(9);
	CHECK(p.field == 3);
	CHECK(ipPickFrom("10.0.0.7").address() == 0x0A000007u);
	CHECK_EQ(ipPickFrom("junk").text(), "192.168.1.1");
	CHECK_EQ(ipPickFrom("1.2.3.4x").text(), "192.168.1.1");
	return checkReport("test_ui");
}
