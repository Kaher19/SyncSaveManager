// Host tests for source/ui/state_style.cpp: the six states map to the design-system icon, token and label.
#include <string.h>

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
	}
	return checkReport("test_ui");
}
