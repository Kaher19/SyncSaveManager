#pragma once

// The PC addresses this Wii remembers (spec/SPEC-offline-home-sounds-ip-memory.md §2), kept in state.txt:
// main_ip = the last IP that passed AUTH; recent_ips = up to 3 such IPs, newest first, comma-separated.
// Platform-free, so it is host-tested.

#include <string>
#include <vector>

#include "sync/state_file.h"

// Moves a 1.1.0 `last_ip` into `main_ip` and `recent_ips`. Returns true if the state changed.
bool migrateIp(StateMap& state);
// Call only after AUTH OK with `ip`: it becomes the main IP and the newest recent one.
void rememberIp(StateMap& state, const std::string& ip);
// The IP picker's list: the newest recent IPs other than `selected`, at most 2.
std::vector<std::string> recentIps(const StateMap& state, const std::string& selected);

// The status line's countdown while looking for the PC: 12 s per try, then "PC not found" and the next try.
struct SearchClock
{
	int secondsLeft; // 12 .. 1
	int retry;       // 1 = first try; the UI shows "retry n" from 2
	bool notFound;   // the first try ran out
};
SearchClock searchClock(int elapsedSeconds);
