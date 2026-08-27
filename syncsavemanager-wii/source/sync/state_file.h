#pragma once

// sd:/apps/syncsavemanager/state.txt: "key=value" lines. Unknown or malformed lines are dropped.
// Pure string functions (host-tested); file I/O lives with the caller.

#include <map>
#include <string>

using StateMap = std::map<std::string, std::string>;

StateMap parseState(const std::string& text);
std::string formatState(const StateMap& state);
