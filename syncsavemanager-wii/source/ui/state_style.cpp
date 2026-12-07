#include "ui/state_style.h"

StateStyle styleFor(const std::string& s)
{
	if (s == "up_to_date")
		return {StateIcon::UpToDate, kTurquoise, "Up to date", "The Wii, the PC and the cloud have the same save."};
	if (s == "pending_upload")
		return {StateIcon::PendingUpload, kIndigoLight, "Pending upload", "This Wii has a newer save that hasn't been copied yet."};
	if (s == "pending_download")
		return {StateIcon::PendingDownload, kIndigoLight, "Pending download", "The PC has a newer save for this game."};
	if (s == "conflict")
		return {StateIcon::Conflict, kCoral, "Conflict", "The Wii and the PC have different saves: you choose which to keep."};
	if (s == "no_cloud")
		return {StateIcon::NoCloud, kMuted, "No cloud", "In sync with the PC. Google Drive is off."};
	return {StateIcon::Unverified, kMuted, "Unverified", "It couldn't be checked this time."};
}
