#include "ui/state_style.h"

StateStyle styleFor(const std::string& s)
{
	if (s == "up_to_date")
		return {StateIcon::UpToDate, kTurquoise, "Up to date"};
	if (s == "pending_upload")
		return {StateIcon::PendingUpload, kIndigoLight, "Pending upload"};
	if (s == "pending_download")
		return {StateIcon::PendingDownload, kIndigoLight, "Pending download"};
	if (s == "conflict")
		return {StateIcon::Conflict, kCoral, "Conflict"};
	if (s == "no_cloud")
		return {StateIcon::NoCloud, kMuted, "No cloud"};
	return {StateIcon::Unverified, kMuted, "Unverified"};
}
