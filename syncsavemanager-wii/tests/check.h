#pragma once
// Tiny assertion helpers for host tests: report every failure, exit non-zero at the end.
#include <iostream>

static int checkFailures = 0;

#define CHECK(cond) do { if (!(cond)) { checkFailures++; std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK(" #cond ") failed\n"; } } while (0)
#define CHECK_EQ(a, b) do { auto va = (a); auto vb = (b); if (!(va == vb)) { checkFailures++; std::cerr << __FILE__ << ":" << __LINE__ << ": " #a " == " #b " failed: [" << va << "] vs [" << vb << "]\n"; } } while (0)

static int checkReport(const char* name)
{
	std::cout << name << ": " << (checkFailures ? "FAILED" : "ok") << " (" << checkFailures << " failures)\n";
	return checkFailures ? 1 : 0;
}
