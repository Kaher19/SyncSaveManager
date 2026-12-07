// Host tests for source/ui/state_style.cpp: the six states map to the design-system icon, token and label.
#include <string.h>

#include "ui/ip_pick.h"
#include "ui/state_style.h"
#include "check.h"

static bool same(Rgba a, Rgba b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a; }

int main()
{
	struct Row { const char* state; StateIcon icon; Rgba color; const char* label; } rows[] = {
		{"up_to_date", StateIcon::UpToDate, kTurquoise, "Up to date"},
		{"pending_upload", StateIcon::PendingUpload, kIndigoLight, "Pending upload"},
		{"pending_download", StateIcon::PendingDownload, kIndigoLight, "Pending download"},
		{"conflict", StateIcon::Conflict, kCoral, "Conflict"},
		{"unverified", StateIcon::Unverified, kMuted, "Unverified"},
		{"no_cloud", StateIcon::NoCloud, kMuted, "No cloud"},
		{"something_new", StateIcon::Unverified, kMuted, "Unverified"},
	};
	for (const Row& r : rows)
	{
		StateStyle s = styleFor(r.state);
		CHECK(s.icon == r.icon && same(s.color, r.color) && strcmp(s.label, r.label) == 0);
		CHECK(s.sentence && *s.sentence);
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
