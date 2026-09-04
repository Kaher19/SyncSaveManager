#include "app.h"

#include <atomic>
#include <network.h>
#include <unistd.h>
#include <stdio.h>
#include <vector>

#include "debug/overlay.h"
#include "drivers/Platform.h"
#include "drivers/Thread.h"
#include "drivers/ogc/wii/WiiNetwork.h"
#include "nand/install.h"
#include "nand/upload.h"
#include "nand/isfs.h"
#include "net/client.h"
#include "net/discovery.h"
#include "net/proto.h"
#include "sync/save.h"
#include "sync/state_file.h"

static const char* kStatePath = "sd:/apps/syncsavemanager/state.txt";
static Thread worker;
enum Request { kNone, kGet, kPut };
static std::atomic<int> request(kNone);

static bool stopping() { return worker.stopRequested(); }

static StateMap loadState()
{
	StateMap s;
	FILE* f = fopen(kStatePath, "rb");
	if (!f)
		return s;
	std::string text;
	char buf[512];
	size_t n;
	while ((n = fread(buf, 1, sizeof(buf), f)) > 0)
		text.append(buf, n);
	fclose(f);
	return parseState(text);
}

static void saveState(const StateMap& s)
{
	FILE* f = fopen(kStatePath, "wb");
	if (!f)
		return;
	std::string text = formatState(s);
	fwrite(text.data(), 1, text.size(), f);
	fclose(f);
}

// LIST over an open session. Returns false on a protocol or connection error.
static bool listPc(Connection& c, std::vector<ListEntry>& out)
{
	std::string line;
	Reply st;
	if (!c.sendLine("LIST") || !c.readLine(line) || !parseReply(line, st) || !st.ok)
		return false;
	int n = atoi(st.rest.c_str());
	for (int i = 0; i < n; i++)
	{
		ListEntry e;
		if (!c.readLine(line) || !parseListEntry(line, e))
			return false;
		out.push_back(e);
	}
	return true;
}

static void* run(void*)
{
	overlayLog("SyncSaveManager - starting network...");
	if (!WiiNetwork::ensureUp(stopping))
	{
		overlayLog("Network not available. Check the Wii's connection settings.");
		return nullptr;
	}
	char ipStr[16];
	struct in_addr self = {net_gethostip()};
	overlayLog("Wii IP: %s", inet_ntoa_r(self, ipStr, sizeof(ipStr)));

	bool sd = platform->getFileSystem()->mountStorageDevice(DEVICE_SD) == MountResult::Success;
	if (!sd)
		overlayLog("No SD card: state and backups unavailable.");
	StateMap state = sd ? loadState() : StateMap();
	struct in_addr last = {0};
	inet_aton(state["last_ip"].c_str(), &last);

	int port = 0;
	std::string host;
	u32 pc = 0;
	bool hinted = false;
	while (!pc && !stopping())
	{
		pc = discoverPc(last.s_addr, 2000, port, host);
		if (!pc && !hinted)
		{
			overlayLog("Looking for the PC... open SyncSaveManager on your PC (same network).");
			hinted = true;
		}
	}
	if (!pc)
		return nullptr;
	struct in_addr pcAddr = {pc};
	inet_ntoa_r(pcAddr, ipStr, sizeof(ipStr));
	overlayLog("Found %s at %s:%d", host.c_str(), ipStr, port);
	if (sd && state["last_ip"] != ipStr)
	{
		state["last_ip"] = ipStr;
		saveState(state);
	}

	Connection c;
	std::vector<ListEntry> saves;
	if (!c.open(pc, port) || !listPc(c, saves))
	{
		overlayLog("Could not talk to the PC.");
		return nullptr;
	}
	overlayLog("PC has %d saves:", (int)saves.size());
	for (const ListEntry& e : saves)
		overlayLog("  %s  %u files  %llu bytes", e.id.c_str(), (unsigned)e.files, (unsigned long long)e.bytes);
	c.sendLine("BYE");
	c.close();

	// shortcut: debug trigger until the wii-ui screens (T19+) let the user pick a game.
	std::string pick;
	for (const ListEntry& e : saves)
	{
		NandAttr a;
		if (nandInit() && nandGetAttr("/title/00010000/" + idToHex(e.id) + "/data", a))
		{
			pick = e.id;
			break;
		}
	}
	if (pick.empty() || !sd)
	{
		overlayLog(sd ? "None of these games has a save on this Wii." : "Insert an SD card to copy saves.");
		return nullptr;
	}
	overlayLog("Press 2 to copy %s from the PC to this Wii (current save is backed up to SD).", pick.c_str());
	overlayLog("Press - to copy %s from this Wii to the PC.", pick.c_str());
	while (!stopping())
	{
		int req = request.exchange(kNone);
		if (req != kNone)
		{
			overlayLog("Copying %s... do not turn off the Wii.", pick.c_str());
			std::string e = !c.open(pc, port) ? "Could not talk to the PC."
			                : req == kGet     ? installFromPc(c, pick)
			                                  : uploadToPc(c, pick);
			c.sendLine("BYE");
			c.close(); // after an error the stream may be mid-file
			overlayLog("%s", e.empty() ? "Done: save copied and verified." : e.c_str());
		}
		usleep(50 * 1000);
	}
	return nullptr;
}

void appRequestGet()
{
	request = kGet;
}

void appRequestPut()
{
	request = kPut;
}

void appStart()
{
	worker.start(run, nullptr, 64 * 1024);
}
