#include "nand/backup.h"

#include <sys/stat.h>
#include <time.h>
#include <vector>

#include "nand/isfs.h"

// mkdir -p for every parent of `path` (stdio paths like sd:/a/b/c).
static void makeParents(const std::string& path)
{
	for (size_t i = path.find('/', 4); i != std::string::npos; i = path.find('/', i + 1))
		mkdir(path.substr(0, i).c_str(), 0777);
}

std::string nandBackupToSd(const std::string& dataDir, const std::string& id)
{
	std::vector<std::string> files;
	if (!nandWalk(dataDir, files))
		return "";
	char stamp[32];
	time_t now = time(nullptr);
	strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", localtime(&now)); // Wii clock is local time
	std::string base = "sd:/apps/syncsavemanager/backups/" + id + "/" + stamp;
	struct stat st;
	for (int n = 1; stat(base.c_str(), &st) == 0; n++)
		base = "sd:/apps/syncsavemanager/backups/" + id + "/" + stamp + "-" + std::to_string(n);

	makeParents(base + "/");
	for (const std::string& f : files)
	{
		std::string to = base + "/" + f;
		makeParents(to);
		if (!nandCopyToSd(dataDir + "/" + f, to))
			return "";
	}
	return base;
}
