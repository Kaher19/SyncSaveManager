#pragma once

// Sync-run planning (spec/SPEC-sync-engine.md, "Wii sync run"). Pure: host-tested in tests/test_runner.cpp.

#include <string>

#include "net/proto.h"

enum class Step
{
	None,     // nothing to do (in sync, or nothing the Wii can do)
	Get,      // copy PC -> Wii
	Put,      // copy Wii -> PC
	Confirm,  // "ask" mode: a Get/Put waiting for the user (see `pending`)
	Conflict, // user must choose
	Wait,     // the PC must fetch from the cloud first
};

// What to do for one game given the CHECK reply and the PC's mode. In "ask" mode a get/put
// becomes Confirm and `pending` says which one.
Step planStep(const CheckReply& r, const std::string& mode, Step& pending);

struct Summary
{
	int upToDate = 0, uploaded = 0, downloaded = 0, conflicts = 0, pending = 0, errors = 0;
	std::string line() const; // e.g. "3 up to date · 1 uploaded · 1 conflict" (zeros omitted, except up to date)
};
