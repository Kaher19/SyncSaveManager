#include "drivers/Logger.h"
#include "app.h"

#include <atomic>
#include <map>
#include <stdlib.h>
#include <network.h>
#include <ogc/lwp_watchdog.h>
#include <unistd.h>
#include <stdio.h>
#include <vector>

#include "app_state.h"
#include "libgui/GuiTextTranslator.h"
#include "drivers/Platform.h"
#include "drivers/Mutex.h"
#include "drivers/Thread.h"
#include "drivers/ogc/wii/WiiNetwork.h"
#include "nand/install.h"
#include "nand/upload.h"
#include "nand/isfs.h"
#include "nand/scan.h"
#include "monocypher.h"
#include "net/auth.h"
#include "net/client.h"
#include "net/entropy.h"
#include "net/ip_memory.h"
#include "net/discovery.h"
#include "net/proto.h"
#include "sync/runner.h"
#include "sync/save.h"
#include "sync/sha256.h"
#include "sync/state_file.h"
#include "version.h"

static const char* kStatePath = "sd:/apps/syncsavemanager/state.txt";
static const char* kDol = "sd:/apps/syncsavemanager/boot.dol";
static const char* kDolNew = "sd:/apps/syncsavemanager/boot.dol.new";
static const char* kDolBak = "sd:/apps/syncsavemanager/boot.dol.bak";
// The PC reads the bundled boot.dol's version from this marker (spec/SPEC-wii-self-update.md).
extern const char kVersionTag[];
const char kVersionTag[] __attribute__((used)) = "SSM-VERSION:" SSM_VERSION;
static const char* appVersion() { return kVersionTag + 12; }
static AppInfo pcApp; // worker thread only
static Thread worker;
static std::atomic<bool> syncRequested(false);
static std::atomic<bool> pairRequested(false);
static std::atomic<bool> refreshRequested(false);
static std::atomic<u32> manualIp(0);
static std::atomic<bool> cancelRequested(false);
static std::atomic<bool> updateRequested(false);
static std::atomic<bool> nandWriting(false);
// Built on first use (after platform->init); see snapshotLock().
static Mutex& resolveLock()
{
	static Mutex m;
	return m;
}
static std::string resolveId; // conflict choice from the UI, empty when none
static bool resolveUseWii = false;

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

// Mutual auth (spec/SPEC-pairing.md). Unpaired = this PC doesn't know us (or we have no secret).
enum class Auth { Ok, Unpaired, Failed };
static Auth authenticate(Connection& c, const StateMap& state)
{
	auto id = state.find("console_id"), sec = state.find("pc_secret");
	Key secret, proof, want;
	if (id == state.end() || sec == state.end() || !fromHex(sec->second, secret, 32))
		return Auth::Unpaired;
	Nonce nw, np;
	entropyBytes(nw, 16);
	std::string line, rest;
	Reply rep;
	if (!c.sendLine("AUTH " + id->second + " " + toHex(nw, 16)) || !c.readLine(line) || !parseReply(line, rep))
		return Auth::Failed;
	if (!rep.ok)
		return rep.code == 401 ? Auth::Unpaired : Auth::Failed;
	size_t sp = rep.rest.find(' ');
	if (sp == std::string::npos || !fromHex(rep.rest.substr(0, sp), np, 16) || !fromHex(rep.rest.substr(sp + 1), proof, 32))
		return Auth::Failed;
	authProof(secret, true, id->second, nw, np, want);
	if (!equal32(proof, want))
		return Auth::Failed; // not the PC we paired with
	authProof(secret, false, id->second, nw, np, want);
	crypto_wipe(secret, sizeof(secret));
	return ask(c, "AUTHOK " + toHex(want, 32), rest) ? Auth::Ok : Auth::Failed;
}

static bool openSession(Connection& c, u32 pc, int port, const StateMap& state)
{
	return c.open(pc, port) && authenticate(c, state) == Auth::Ok;
}

static void say(Phase p, const std::string& message)
{
	publish([&](AppSnapshot& s) {
		s.phase = p;
		s.message = message;
	});
}

static void waitFor(std::atomic<bool>& flag)
{
	while (!flag.exchange(false) && !stopping())
		usleep(50 * 1000);
}

// One pairing attempt (spec/SPEC-pairing.md). Returns true once the PC approved and the secret is on SD.
static bool pairOnce(u32 pc, int port, StateMap& state)
{
	Connection c;
	std::string rest;
	Key sk, pk, commit, pkPc, shared, secret;
	entropyBytes(sk, 32);
	x25519PublicKey(sk, pk);
	pairCommit(pk, commit);
	const std::string& id = state["console_id"];
	if (!c.open(pc, port) || !ask(c, "PAIR1 " + id + " " + toHex(commit, 32), rest) || !fromHex(rest, pkPc, 32))
	{
		say(Phase::Unpaired, Tr("Pairing isn't open on the PC. Click \"Allow new console\" there, then click Pair again."));
		return false;
	}
	if (!ask(c, "PAIR2 " + toHex(pk, 32), rest))
	{
		say(Phase::Unpaired, Tr("Pairing failed. Click Pair to try again."));
		return false;
	}
	pairShared(sk, pkPc, shared);
	crypto_wipe(sk, sizeof(sk));
	pairSecret(shared, pk, pkPc, secret);
	std::string code = pairCode(shared, pk, pkPc);
	crypto_wipe(shared, sizeof(shared));
	publish([&](AppSnapshot& s) {
		s.phase = Phase::Pairing;
		s.code = code;
		s.message = Tr("Check that the PC shows the same code, then click \"Approve\" there.");
	});
	while (!stopping())
	{
		usleep(1000 * 1000);
		if (!ask(c, "PAIRWAIT", rest))
		{
			say(Phase::Unpaired, Tr("Pairing was rejected or timed out. Click Pair to try again."));
			return false;
		}
		if (rest == "approved")
		{
			state["pc_secret"] = toHex(secret, 32);
			crypto_wipe(secret, sizeof(secret));
			saveState(state);
			c.sendLine("BYE");
			return true;
		}
	}
	return false;
}

static std::string installMarked(Connection& c, const std::string& id)
{
	nandWriting = true;
	std::string e = installFromPc(c, id);
	nandWriting = false;
	return e;
}

static bool listPc(Connection& c, std::map<std::string, ListEntry>& out)
{
	std::string rest, line;
	if (!ask(c, "LIST", rest))
		return false;
	int n = atoi(rest.c_str());
	for (int i = 0; i < n; i++)
	{
		ListEntry e;
		if (!c.readLine(line) || !parseListEntry(line, e))
			return false;
		out[e.id] = e;
	}
	return true;
}

static GameRow gameRow(const std::string& id, const std::string& state, const std::string& action, const std::string& hash,
                       const std::string& title, const std::vector<LocalFile>& files)
{
	GameRow g;
	g.id = id;
	g.state = state;
	g.action = action;
	g.hash = hash;
	g.title = title;
	g.files = (uint32_t)files.size();
	for (const LocalFile& f : files)
		g.bytes += f.size;
	return g;
}

// Titles for the list: the PC's (GameTDB) win, then the one cached in state.txt, then the save's banner.bin
// (already in g.title). Last in a session: a PC older than 1.1.0 answers ERR and closes it.
static void fetchTitles(Connection& c, std::vector<GameRow>& rows, StateMap& state)
{
	for (GameRow& g : rows)
	{
		auto it = state.find("title." + g.id);
		if (it != state.end() && !it->second.empty())
			g.title = it->second;
	}
	bool ok = true, changed = false;
	for (size_t at = 0; ok && at < rows.size(); at += kMaxTitles)
	{
		std::string cmd = "TITLES", rest, line;
		for (size_t i = at; i < rows.size() && i < at + kMaxTitles; i++)
			cmd += " " + rows[i].id;
		ok = ask(c, cmd, rest);
		int n = ok ? atoi(rest.c_str()) : 0;
		for (int i = 0; ok && i < n; i++)
		{
			TitleEntry t;
			ok = c.readLine(line) && parseTitleEntry(line, t);
			for (GameRow& g : rows)
			{
				if (!ok || g.id != t.id)
					continue;
				g.region = t.region;
				g.publisher = t.publisher;
				g.year = t.year;
				if (t.title.empty() || t.title == t.id)
					continue; // the PC doesn't know it either: keep the banner's
				g.title = t.title;
				std::string& cached = state["title." + g.id];
				changed |= cached != t.title;
				cached = t.title;
			}
		}
	}
	if (changed)
		saveState(state);
}

// One run over every NAND game (spec/SPEC-sync-engine.md, "Wii sync run"). With act=false it only
// checks (Refresh). Publishes progress and ends in Phase::Ready with every game's row.
static void syncRun(u32 pc, int port, StateMap& state, bool act)
{
	Connection c;
	std::string rest;
	StatusReply st;
	if (!openSession(c, pc, port, state) || !ask(c, "STATUS", rest) || !parseStatusReply(rest, st))
	{
		say(Phase::Ready, Tr("Could not talk to the PC. Click Refresh to retry."));
		return;
	}
	std::vector<std::string> games = nandGames();
	std::map<std::string, ListEntry> pcList;
	listPc(c, pcList);
	std::vector<ConflictInfo> conflicts;
	publish([&](AppSnapshot& s) {
		s.phase = Phase::Checking;
		s.mode = st.mode;
		s.cloud = st.cloud;
		s.done = 0;
		s.total = (int)games.size();
		s.message.clear();
		s.haveSummary = false;
	});
	std::vector<GameRow> rows;
	Summary sum;
	cancelRequested = false;
	bool cancelled = false;
	for (size_t gi = 0; gi < games.size() && !stopping(); gi++)
	{
		if (cancelRequested.exchange(false)) // only between games: a copy in progress always finishes
		{
			cancelled = true;
			break;
		}
		const std::string& id = games[gi];
		publish([&](AppSnapshot& s) {
			s.currentGame = id;
			s.done = (int)gi;
		});
		std::vector<LocalFile> files;
		std::string hash, banner;
		std::string e = scanNandSave(id, files, hash, &banner);
		CheckReply r;
		if (e.empty() && !check(c, id, hash, state, r))
			e = "Could not check this game with the PC.";
		Step pending, step = e.empty() ? planStep(r, st.mode, pending) : Step::None;
		if (!act && (step == Step::Get || step == Step::Put))
			step = Step::Confirm; // Refresh never copies
		if (step == Step::Get || step == Step::Put)
		{
			say(Phase::Syncing, Tr(step == Step::Get ? "Copying from the PC... do not turn off the Wii." : "Copying to the PC... do not turn off the Wii."));
			e = step == Step::Get ? installMarked(c, id) : uploadToPc(c, id);
			if (e.empty() && step == Step::Get)
				e = scanNandSave(id, files, hash);
			if (e.empty() && !check(c, id, hash, state, r))
				e = "Copied, but could not confirm with the PC.";
			publish([](AppSnapshot& s) { s.phase = Phase::Checking; });
		}
		if (!e.empty())
		{
			rows.push_back(gameRow(id, "unverified", "none", hash, banner, files));
			publish([&](AppSnapshot& s) { s.message = id + ": " + Tr(e.c_str()); });
			sum.errors++;
			openSession(c, pc, port, state); // the stream may be mid-file after an error
			continue;
		}
		rows.push_back(gameRow(id, r.state, r.action, hash, banner, files));
		switch (step)
		{
		case Step::Get: sum.downloaded++; break;
		case Step::Put: sum.uploaded++; break;
		case Step::Conflict:
		{
			sum.conflicts++;
			ConflictInfo ci;
			ci.id = id;
			ci.wiiFiles = (uint32_t)files.size();
			for (const LocalFile& f : files)
				ci.wiiBytes += f.size;
			auto pcIt = pcList.find(id);
			if (pcIt != pcList.end())
			{
				ci.pcFiles = pcIt->second.files;
				ci.pcBytes = pcIt->second.bytes;
			}
			conflicts.push_back(ci);
			break;
		}
		// shortcut: no confirm screen yet; "ask" mode and Refresh leave copies pending.
		case Step::Confirm:
		case Step::Wait: sum.pending++; break;
		case Step::None: sum.upToDate++; break;
		}
	}
	// Last, so a PC without APPINFO (ERR closes the session) can't break the run.
	AppInfo ai;
	bool newer = ask(c, "APPINFO", rest) && parseAppInfo(rest, ai) && ai.present && compareVersions(ai.version, appVersion()) > 0;
	pcApp = newer ? ai : AppInfo();
	fetchTitles(c, rows, state);
	c.sendLine("BYE");
	publish([&](AppSnapshot& s) {
		s.updateVersion = pcApp.version;
		s.phase = Phase::Ready;
		s.games = rows;
		s.conflicts = conflicts;
		s.summary = sum;
		s.haveSummary = act;
		s.cancelled = cancelled;
		if (act)
			s.summaryId++;
		s.message.clear(); // the main screen shows the translated summary
	});
}

// The user's choice for one conflict (§16.6): copy the chosen side over the other (each side backs up
// first), then CHECK again so both bases match.
static void resolve(u32 pc, int port, StateMap& state, const std::string& id, bool useWii)
{
	if (snapshot().mode == "backup_only")
	{
		publish([](AppSnapshot& s) { s.message = Tr("The PC is in \"Backup only\" mode: change it on the PC to resolve conflicts."); });
		return;
	}
	say(Phase::Syncing, Tr(useWii ? "Copying to the PC... do not turn off the Wii." : "Copying from the PC... do not turn off the Wii."));
	Connection c;
	std::vector<LocalFile> files;
	std::string hash;
	CheckReply r;
	std::string e = openSession(c, pc, port, state) ? "" : "Could not talk to the PC.";
	if (e.empty())
		e = useWii ? uploadToPc(c, id) : installMarked(c, id);
	if (e.empty())
		e = scanNandSave(id, files, hash);
	if (e.empty())
	{
		if (!check(c, id, hash, state, r))
			e = "Copied, but could not confirm with the PC.";
	}
	c.sendLine("BYE");
	publish([&](AppSnapshot& s) {
		s.phase = Phase::Ready;
		s.message = e.empty() ? "" : id + ": " + Tr(e.c_str());
		if (!e.empty())
			return;
		for (size_t i = 0; i < s.conflicts.size(); i++)
			if (s.conflicts[i].id == id)
				s.conflicts.erase(s.conflicts.begin() + i);
		for (GameRow& g : s.games)
			if (g.id == id)
			{
				g.state = r.state;
				g.action = r.action;
				g.hash = hash;
			}
	});
}

// GETAPP into boot.dol.new, verify, keep boot.dol.bak, swap (spec/SPEC-wii-self-update.md).
static std::string installUpdate(u32 pc, int port, StateMap& state)
{
	Connection c;
	std::string rest, sha;
	uint64_t size = 0;
	if (!pcApp.present)
		return "No update is available.";
	if (!openSession(c, pc, port, state) || !ask(c, "GETAPP", rest) || !parseGetApp(rest, size, sha))
		return "Could not get the update from the PC.";
	if (size != pcApp.size || sha != pcApp.sha256)
		return "The PC sent a different update than it announced.";
	FILE* f = fopen(kDolNew, "wb");
	if (!f)
		return "Could not write to the SD card.";
	Sha256 h;
	static uint8_t buf[16 * 1024];
	bool ok = true;
	for (uint64_t left = size; left > 0 && ok;)
	{
		size_t n = left < sizeof(buf) ? (size_t)left : sizeof(buf);
		ok = c.readExact(buf, n) && fwrite(buf, 1, n, f) == n;
		h.update(buf, n);
		left -= n;
	}
	ok = fclose(f) == 0 && ok;
	c.sendLine("BYE");
	uint8_t digest[32];
	h.finish(digest);
	if (!ok || toHex(digest, 32) != sha)
	{
		remove(kDolNew);
		return "The update arrived damaged. Nothing was changed.";
	}
	remove(kDolBak);
	FILE* cur = fopen(kDol, "rb");
	bool hadDol = cur != nullptr;
	if (cur)
		fclose(cur);
	if (hadDol && rename(kDol, kDolBak) != 0)
	{
		remove(kDolNew);
		return "Could not replace the app on the SD card. Nothing was changed.";
	}
	if (rename(kDolNew, kDol) != 0)
	{
		if (hadDol)
			rename(kDolBak, kDol);
		return "Could not replace the app on the SD card. Nothing was changed.";
	}
	return "";
}

// Finds the PC (SPEC-offline-home-sounds-ip-memory §2): every second a HELLO to the main IP (or the one picked
// in the IP picker) plus the broadcasts. Once per 12 s try, the main IP's TCP port is probed too, so a firewall
// that drops UDP doesn't hide the PC. A picked IP replaces the target for the rest of the session.
static u32 findPc(StateMap& state, int& port, std::string& host)
{
	struct in_addr target = {0};
	inet_aton(state["main_ip"].c_str(), &target);
	u64 since = gettime();
	publish([&](AppSnapshot& s) {
		s.phase = Phase::Searching;
		s.message = Tr("Open SyncSaveManager on your PC (same network).");
		s.searchIp = target.s_addr ? state["main_ip"] : "";
		s.searchSince = since;
	});
	int probedTry = 0;
	while (!stopping())
	{
		u32 manual = manualIp.exchange(0);
		if (manual)
		{
			target.s_addr = manual;
			since = gettime();
			probedTry = 0;
			std::string ip = inet_ntoa(target);
			publish([&](AppSnapshot& s) {
				s.searchIp = ip;
				s.searchSince = since;
			});
		}
		u32 pc = discoverPc(target.s_addr, 1000, port, host);
		if (pc)
			return pc;
		int tryNo = searchClock(diff_sec(since, gettime())).retry;
		if (!target.s_addr || tryNo == probedTry)
			continue;
		probedTry = tryNo;
		Connection probe;
		if (probe.open(target.s_addr, 48201))
		{
			LOG("worker: tcp probe answered");
			port = 48201;
			host = "";
			return target.s_addr;
		}
		LOG("worker: tcp probe did not answer");
	}
	return 0;
}

// The game list before the PC answers (SPEC-offline-home-sounds-ip-memory §1): every row Unchecked, with its
// cached title, then its local hash. Only for a Wii that has synced before; nothing here decides a sync.
static void publishOfflineList(const StateMap& state)
{
	std::vector<std::string> games = nandGames();
	std::vector<GameRow> rows;
	for (const std::string& id : games)
	{
		auto t = state.find("title." + id);
		rows.push_back(gameRow(id, "unverified", "none", "", t == state.end() ? "" : t->second, {}));
	}
	publish([&](AppSnapshot& s) {
		s.phase = Phase::Ready;
		s.games = rows;
	});
	for (GameRow& g : rows)
	{
		std::vector<LocalFile> files;
		std::string hash, banner;
		if (!scanNandSave(g.id, files, hash, &banner).empty())
			continue;
		g = gameRow(g.id, "unverified", "none", hash, g.title.empty() ? banner : g.title, files);
	}
	publish([&](AppSnapshot& s) { s.games = rows; });
}

static bool syncedBefore(const StateMap& state)
{
	for (auto it = state.lower_bound("base."); it != state.end() && it->first.compare(0, 5, "base.") == 0; ++it)
		if (!it->second.empty())
			return true;
	return false;
}

static void* run(void*)
{
	say(Phase::Starting, "");
	// SD before the network, so a Wii that has synced before shows its games even with no network.
	while (platform->getFileSystem()->mountStorageDevice(DEVICE_SD) != MountResult::Success)
	{
		say(Phase::NoSd, Tr("The SD card holds your backups and the sync state."));
		for (int i = 0; i < 40 && !stopping(); i++)
			usleep(50 * 1000);
		if (stopping())
			return nullptr;
	}
	LOG("worker: sd mounted");
	StateMap state = loadState();
	LOG("worker: state loaded");
	if (migrateIp(state))
		saveState(state);
	publish([&](AppSnapshot& s) {
		s.mainIp = state["main_ip"];
		s.recentIpList = state["recent_ips"];
	});
	if (syncedBefore(state))
	{
		publishOfflineList(state);
		LOG("worker: offline list shown");
		say(Phase::Starting, "");
	}

	LOG("worker: bringing the network up");
	if (!WiiNetwork::ensureUp(stopping))
	{
		LOG("worker: no network");
		say(Phase::NoNetwork, Tr("Check the Wii's connection settings, then restart the app."));
		return nullptr;
	}
	char ipStr[16];
	struct in_addr self = {net_gethostip()};
	inet_ntoa_r(self, ipStr, sizeof(ipStr));
	publish([&](AppSnapshot& s) { s.wiiIp = ipStr; });
	LOG("worker: network up, ip %s", ipStr);

	if (state["console_id"].empty())
	{
		u8 mac[6] = {0};
		net_get_mac_address(mac);
		state["console_id"] = toHex(mac, 6);
		saveState(state);
	}
	entropyAdd(state["console_id"].data(), state["console_id"].size());
	publish([&](AppSnapshot& s) { s.consoleId = state["console_id"]; });

	int port = 0;
	std::string host;
	LOG("worker: looking for the pc");
	u32 pc = findPc(state, port, host);
	LOG("worker: pc %s", pc ? "found" : "not found");
	if (!pc)
		return nullptr;
	struct in_addr pcAddr = {pc};
	inet_ntoa_r(pcAddr, ipStr, sizeof(ipStr));
	publish([&](AppSnapshot& s) {
		s.pcName = host;
		s.pcIp = ipStr;
	});

	for (;;)
	{
		Connection c;
		Auth a = c.open(pc, port) ? authenticate(c, state) : Auth::Failed;
		c.sendLine("BYE");
		if (a == Auth::Ok)
		{
			// Only a PC that proved the shared secret becomes the main IP (§2), never a mere discovery reply.
			StateMap before = state;
			rememberIp(state, ipStr);
			if (state != before)
				saveState(state);
			publish([&](AppSnapshot& s) {
				s.pcConnected = true;
				s.mainIp = state["main_ip"];
				s.recentIpList = state["recent_ips"];
			});
			break;
		}
		if (a == Auth::Failed)
		{
			say(Phase::BadPc, Tr("If you re-installed SyncSaveManager on the PC, delete pc_secret from state.txt on the SD card and pair again."));
			return nullptr;
		}
		say(Phase::Unpaired, Tr("On the PC, click \"Allow new console\" in SyncSaveManager, then click Pair here."));
		waitFor(pairRequested);
		if (stopping())
			return nullptr;
		pairOnce(pc, port, state);
	}

	syncRun(pc, port, state, true);
	while (!stopping())
	{
		if (syncRequested.exchange(false))
			syncRun(pc, port, state, true);
		else if (refreshRequested.exchange(false))
			syncRun(pc, port, state, false);
		else if (updateRequested.exchange(false))
		{
			say(Phase::Syncing, Tr("Installing the update... do not turn off the Wii."));
			std::string e = installUpdate(pc, port, state);
			std::string v = pcApp.version;
			publish([&](AppSnapshot& s) {
				s.phase = Phase::Ready;
				s.message = e.empty() ? TrFormat("Updated to %s. Press HOME and open SyncSaveManager again.", v.c_str()) : Tr(e.c_str());
				if (e.empty())
					s.updateVersion.clear();
			});
			if (e.empty())
				pcApp = AppInfo();
		}
		else
		{
			std::string id;
			bool useWii;
			{
				MutexLock guard(resolveLock());
				id.swap(resolveId);
				useWii = resolveUseWii;
			}
			if (!id.empty())
				resolve(pc, port, state, id, useWii);
		}
		usleep(50 * 1000);
	}
	return nullptr;
}

void appStart()
{
	// Create every lock here, on the UI thread, so the worker never races to construct one.
	snapshotLock();
	resolveLock();
	entropyStir();
	worker.start(run, nullptr, 64 * 1024);
}

void appRequestPair()
{
	pairRequested = true;
}

void appRequestSync()
{
	syncRequested = true;
}

void appRequestRefresh()
{
	refreshRequested = true;
}

void appRequestUpdate()
{
	updateRequested = true;
}

void appRequestCancel()
{
	cancelRequested = true;
}

void appResolve(const std::string& id, bool useWii)
{
	MutexLock guard(resolveLock());
	resolveId = id;
	resolveUseWii = useWii;
}

bool appIsWritingNand()
{
	return nandWriting;
}

void appSetPcIp(u32 ip)
{
	manualIp = ip;
}
