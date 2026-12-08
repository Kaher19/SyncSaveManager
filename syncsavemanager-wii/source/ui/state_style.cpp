#include "ui/state_style.h"

StateStyle styleFor(const std::string& s)
{
	if (s == "up_to_date")
		return {StateIcon::UpToDate, kTurquoise, "Synced", "The Wii, the PC and the cloud have the same save.", true};
	if (s == "pending_upload")
		return {StateIcon::PendingUpload, kIndigoLight, "Upload", "This Wii has a newer save that hasn't been copied yet.", true};
	if (s == "pending_download")
		return {StateIcon::PendingDownload, kIndigoLight, "Download", "The PC has a newer save for this game.", true};
	if (s == "conflict")
		return {StateIcon::Conflict, kCoral, "Conflict", "The Wii and the PC have different saves: you choose which to keep.", false};
	if (s == "no_cloud")
		return {StateIcon::NoCloud, kMuted, "No cloud", "In sync with the PC. Google Drive is off.", false};
	return {StateIcon::Unverified, kMuted, "Unchecked", "It hasn't been checked with the PC yet, or couldn't be this time.", false};
}
