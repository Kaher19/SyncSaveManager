#pragma once

#include <string>

// Copies the NAND dir `dataDir` to sd:/apps/syncsavemanager/backups/<id>/<YYYYMMDD-HHMMSS>/.
// Returns the backup folder, or "" if any file could not be copied.
std::string nandBackupToSd(const std::string& dataDir, const std::string& id);
