#include "nand/isfs_spike.h"
#include "nand/isfs.h"

#include <gccore.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

static const char* kDir = "sd:/apps/syncsavemanager";
static FILE* logf = nullptr;

#define LOG(...) do { if (logf) { fprintf(logf, __VA_ARGS__); fputc('\n', logf); fflush(logf); } } while (0)

// ISFS needs 32-byte aligned buffers. Names in a dir listing are NUL-separated, max 12 chars each.
static int listDir(const char* path, char names[][13], int max)
{
	u32 num = 0;
	if (ISFS_ReadDir(path, nullptr, &num) < 0)
		return -1;
	if (num == 0)
		return 0;
	char* buf = (char*)memalign(32, num * 13 + 32);
	if (!buf || ISFS_ReadDir(path, buf, &num) < 0)
	{
		free(buf);
		return -1;
	}
	int n = 0;
	for (char* p = buf; n < (int)num && n < max; p += strlen(p) + 1)
		snprintf(names[n++], 13, "%s", p);
	free(buf);
	return n;
}

static void logAttr(const char* path)
{
	u32 owner = 0;
	u16 group = 0;
	u8 attr = 0, op = 0, gp = 0, xp = 0;
	s32 r = ISFS_GetAttr(path, &owner, &group, &attr, &op, &gp, &xp);
	LOG("  attr %s: ret=%d owner=%08x group=%04x attr=%u perms=%u/%u/%u", path, (int)r, (unsigned)owner, group, attr, op, gp, xp);
}

// Reads a whole NAND file; caller frees. Returns size or a negative ISFS error.
static s32 readFile(const char* path, u8** out)
{
	*out = nullptr;
	s32 fd = ISFS_Open(path, ISFS_OPEN_READ);
	if (fd < 0)
		return fd;
	fstats* st = (fstats*)memalign(32, sizeof(fstats));
	s32 r = st ? ISFS_GetFileStats(fd, st) : -1;
	s32 size = r < 0 ? r : (s32)st->file_length;
	free(st);
	if (size > 0)
	{
		*out = (u8*)memalign(32, (size + 31) & ~31);
		r = *out ? ISFS_Read(fd, *out, size) : -1;
		if (r != size)
		{
			size = r < 0 ? r : -1;
			free(*out);
			*out = nullptr;
		}
	}
	ISFS_Close(fd);
	return size;
}

// Backs up every top-level file of `dataDir` to SD. Returns false if any file failed.
static bool backup(const char* dataDir, const char* titleId, char names[][13], int n)
{
	char sdPath[256];
	snprintf(sdPath, sizeof(sdPath), "%s/backups", kDir); mkdir(sdPath, 0777);
	snprintf(sdPath, sizeof(sdPath), "%s/backups/%.12s", kDir, titleId); mkdir(sdPath, 0777);
	snprintf(sdPath, sizeof(sdPath), "%s/backups/%.12s/spike", kDir, titleId); mkdir(sdPath, 0777);

	bool ok = true;
	for (int i = 0; i < n; i++)
	{
		char nandPath[ISFS_MAXPATH];
		snprintf(nandPath, sizeof(nandPath), "%.31s/%.12s", dataDir, names[i]);
		u8* data;
		s32 size = readFile(nandPath, &data);
		if (size < 0)
		{
			LOG("  backup %s: not a readable file (ret=%d), maybe a subdir", names[i], (int)size);
			continue;
		}
		snprintf(sdPath, sizeof(sdPath), "%s/backups/%.12s/spike/%.12s", kDir, titleId, names[i]);
		FILE* f = fopen(sdPath, "wb");
		bool wrote = f && (size == 0 || fwrite(data, 1, size, f) == (size_t)size);
		if (f) fclose(f);
		free(data);
		LOG("  backup %s: %d bytes -> %s", names[i], (int)size, wrote ? "ok" : "FAILED");
		ok = ok && wrote;
	}
	return ok;
}

static bool markerRoundTrip(const char* dataDir)
{
	char path[ISFS_MAXPATH];
	snprintf(path, sizeof(path), "%.31s/ssmspike.tmp", dataDir);
	ISFS_Delete(path); // leftover from an interrupted earlier run

	s32 r = ISFS_CreateFile(path, 0, 3, 3, 3);
	LOG("create %s: ret=%d", path, (int)r);
	if (r < 0)
		return false;
	logAttr(path);

	u8* out = (u8*)memalign(32, 32);
	for (int i = 0; i < 32; i++) out[i] = (u8)(0xA0 + i);
	s32 fd = ISFS_Open(path, ISFS_OPEN_WRITE);
	s32 w = fd < 0 ? fd : ISFS_Write(fd, out, 32);
	if (fd >= 0) ISFS_Close(fd);
	LOG("write: open=%d write=%d", (int)fd, (int)w);

	u8* in;
	s32 size = readFile(path, &in);
	bool same = size == 32 && memcmp(in, out, 32) == 0;
	LOG("read back: size=%d match=%s", (int)size, same ? "yes" : "NO");
	free(in);
	free(out);

	r = ISFS_Delete(path);
	LOG("delete: ret=%d", (int)r);
	return w == 32 && same && r >= 0;
}

bool runIsfsSpike()
{
	mkdir("sd:/apps", 0777);
	mkdir(kDir, 0777);
	char logPath[128];
	snprintf(logPath, sizeof(logPath), "%s/isfs-spike.txt", kDir);
	logf = fopen(logPath, "w");

	LOG("SyncSaveManager ISFS spike");
	LOG("IOS %d rev %d, AHBPROT %s", (int)IOS_GetVersion(), (int)IOS_GetRevision(),
		*(vu32*)0xCD800064 == 0xFFFFFFFF ? "disabled (full access)" : "enabled");

	LOG("permission patch: %d", nandUnlock());
	s32 r = ISFS_Initialize();
	LOG("ISFS_Initialize: %d", (int)r);

	static char titles[128][13];
	int nt = r < 0 ? -1 : listDir("/title/00010000", titles, 128);
	LOG("/title/00010000: %d entries", nt);

	bool ok = false;
	for (int i = 0; i < nt && !ok; i++)
	{
		char dataDir[ISFS_MAXPATH];
		snprintf(dataDir, sizeof(dataDir), "/title/00010000/%.12s/data", titles[i]);
		static char files[64][13];
		int nf = listDir(dataDir, files, 64);
		LOG("%s: %d files", titles[i], nf);
		if (nf <= 0)
			continue;

		LOG("== testing with %s ==", titles[i]);
		logAttr(dataDir);
		for (int j = 0; j < nf; j++)
		{
			char p[ISFS_MAXPATH];
			snprintf(p, sizeof(p), "%.31s/%.12s", dataDir, files[j]);
			logAttr(p);
		}
		if (!backup(dataDir, titles[i], files, nf))
		{
			LOG("backup failed: not touching this save, stopping");
			break;
		}
		ok = markerRoundTrip(dataDir);
		LOG("existing save files were not modified (only a new marker file was created and deleted)");
	}

	LOG("RESULT: %s", ok ? "NAND write works" : "NAND write FAILED (see above)");
	ISFS_Deinitialize();
	if (logf) fclose(logf);
	logf = nullptr;
	return ok;
}
