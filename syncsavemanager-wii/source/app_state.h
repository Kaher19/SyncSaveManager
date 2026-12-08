#pragma once

// What the worker publishes and the UI draws (spec/SPEC-wii-ui.md, "One worker, one snapshot").

#include <string>
#include <vector>

#include "sync/runner.h"

enum class Phase
{
	Starting,  // bringing the network up
	NoNetwork,
	NoSd,
	Searching, // looking for the PC
	Unpaired,  // PC found, this Wii isn't paired
	Pairing,   // code on screen, waiting for approval
	BadPc,     // the PC failed to prove the shared secret
	Checking,  // hashing + CHECK
	Syncing,   // copying
	Ready,     // main screen
};

struct GameRow
{
	std::string id, state, action, hash;
	std::string title, region, publisher, year; // title: PC (GameTDB) > cached > banner.bin > ""
	uint32_t files = 0;
	uint64_t bytes = 0;
};

struct ConflictInfo
{
	std::string id;
	uint32_t wiiFiles = 0, pcFiles = 0;
	uint64_t wiiBytes = 0, pcBytes = 0;
};

struct AppSnapshot
{
	unsigned version = 0; // bumped on every change
	Phase phase = Phase::Starting;
	std::string pcName, pcIp, wiiIp, mode, cloud, code, message, consoleId;
	std::string updateVersion; // newer Wii app offered by the PC, empty if none
	// Looking for the PC: the IP being tried ("" = broadcast only) and when the search started (gettime() ticks).
	// The UI turns the elapsed time into the countdown each frame (net/ip_memory.h searchClock).
	std::string searchIp;
	uint64_t searchSince = 0;
	bool pcConnected = false;     // AUTH OK in this session
	std::string mainIp, recentIpList; // state.txt main_ip / recent_ips, for the IP picker
	std::vector<GameRow> games;
	std::vector<ConflictInfo> conflicts; // still waiting for the user (§16.6)
	std::string currentGame;
	int done = 0, total = 0;
	bool haveSummary = false;
	unsigned summaryId = 0; // bumped after every sync run, so the UI shows each summary once
	bool cancelled = false;
	Summary summary;
};

AppSnapshot snapshot();

// Applies `edit` under the lock and bumps the version.
template <typename F>
void publish(F edit);

#include "drivers/Mutex.h"
// Built on first use, after platform->init(): a global Mutex would be constructed before the platform exists.
Mutex& snapshotLock();
extern AppSnapshot snapshotData;

template <typename F>
void publish(F edit)
{
	MutexLock guard(snapshotLock());
	edit(snapshotData);
	snapshotData.version++;
}
