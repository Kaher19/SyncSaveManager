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
#include "nand/scan.h"
#include "net/client.h"
#include "net/discovery.h"
#include "net/proto.h"
#include "sync/runner.h"
#include "sync/save.h"
#include "sync/state_file.h"

static const char* kStatePath = "sd:/apps/syncsavemanager/state.txt";
static Thread worker;
static std::atomic<bool> syncRequested(false);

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

// Disc games with a non-empty save on this Wii.
// shortcut: empty data/ dirs are skipped, so a game never saved on the Wii can't receive one yet.
static std::vector<std::string> nandGames()
{
	std::vector<std::string> names, out, files;
	if (!nandInit() || !nandListDir("/title/00010000", names))
		return out;
	for (const std::string& n : names)
	{
		std::string id = hexToId(n);
		if (!id.empty() && nandWalk("/title/00010000/" + n + "/data", files) && !files.empty())
			out.push_back(id);
	}
	return out;
}

static bool ask(Connection& c, const std::string& cmd, std::string& rest)
{
	std::string line;
	Reply rep;
	if (!c.sendLine(cmd) || !c.readLine(line) || !parseReply(line, rep) || !rep.ok)
		return false;
	rest = rep.rest;
	return true;
}

static bool check(Connection& c, const std::string& id, const std::string& hash, StateMap& state, CheckReply& r)
{
	auto it = state.find("base." + id);
	std::string base = it == state.end() || it->second.empty() ? "-" : it->second;
	std::string rest;
	if (!ask(c, "CHECK " + id + " " + hash + " " + base, rest) || !parseCheckReply(rest, r))
		return false;
	if (!r.newBase.empty() && r.newBase != base)
	{
		state["base." + id] = r.newBase;
		saveState(state);
	}
	return true;
}

// One sync run over every NAND game (spec/SPEC-sync-engine.md, "Wii sync run").
static void syncRun(u32 pc, int port, StateMap& state)
{
	Connection c;
	std::string rest;
	StatusReply st;
	if (!c.open(pc, port) || !ask(c, "STATUS", rest) || !parseStatusReply(rest, st))
	{
		overlayLog("Could not talk to the PC.");
		return;
	}
	std::vector<std::string> games = nandGames();
	overlayLog("Checking %d games (mode: %s)...", (int)games.size(), st.mode.c_str());
	Summary sum;
	for (const std::string& id : games)
	{
		if (stopping())
			break;
		std::vector<LocalFile> files;
		std::string hash;
		std::string e = scanNandSave(id, files, hash);
		CheckReply r;
		if (e.empty() && !check(c, id, hash, state, r))
			e = "Could not check this game with the PC.";
		Step pending, step = e.empty() ? planStep(r, st.mode, pending) : Step::None;
		if (step == Step::Get || step == Step::Put)
		{
			overlayLog("%s: copying %s... do not turn off the Wii.", id.c_str(), step == Step::Get ? "from the PC" : "to the PC");
			e = step == Step::Get ? installFromPc(c, id) : uploadToPc(c, id);
			if (e.empty() && step == Step::Get)
				e = scanNandSave(id, files, hash);
			if (e.empty() && !check(c, id, hash, state, r))
				e = "Copied, but could not confirm with the PC.";
		}
		if (!e.empty())
		{
			overlayLog("%s: %s", id.c_str(), e.c_str());
			sum.errors++;
			c.open(pc, port); // the stream may be mid-file after an error
			continue;
		}
		switch (step)
		{
		case Step::Get: sum.downloaded++; break;
		case Step::Put: sum.uploaded++; break;
		case Step::Conflict: sum.conflicts++; overlayLog("%s: conflict, choose a version (coming soon).", id.c_str()); break;
		// shortcut: no confirm screen until wii-ui (T19+); "ask" mode leaves copies pending.
		case Step::Confirm:
		case Step::Wait: sum.pending++; break;
		case Step::None: sum.upToDate++; break;
		}
	}
	c.sendLine("BYE");
	overlayLog("%s", sum.line().c_str());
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

	if (!sd)
	{
		overlayLog("Insert an SD card: it holds backups and the sync state.");
		return nullptr;
	}
	syncRun(pc, port, state);
	overlayLog("Press A to sync again.");
	while (!stopping())
	{
		if (syncRequested.exchange(false))
			syncRun(pc, port, state);
		usleep(50 * 1000);
	}
	return nullptr;
}

void appRequestSync()
{
	syncRequested = true;
}

void appStart()
{
	worker.start(run, nullptr, 64 * 1024);
}
