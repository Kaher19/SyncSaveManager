// Host tests for source/sync/runner.cpp.
#include "sync/runner.h"
#include "check.h"

static Step plan(const char* action, const char* mode, Step& pending)
{
	CheckReply r;
	r.state = "pending_upload";
	r.action = action;
	return planStep(r, mode, pending);
}

int main()
{
	Step p;
	CHECK(plan("get", "automatic", p) == Step::Get && p == Step::None);
	CHECK(plan("put", "automatic", p) == Step::Put);
	CHECK(plan("put", "ask", p) == Step::Confirm && p == Step::Put);
	CHECK(plan("get", "ask", p) == Step::Confirm && p == Step::Get);
	CHECK(plan("ask", "automatic", p) == Step::Conflict);
	CHECK(plan("wait", "automatic", p) == Step::Wait);
	CHECK(plan("none", "backup_only", p) == Step::None);

	Summary s;
	s.upToDate = 3;
	CHECK_EQ(s.line(), "3 up to date");
	s.uploaded = 1;
	s.downloaded = 1;
	s.conflicts = 2;
	CHECK_EQ(s.line(), "3 up to date \xC2\xB7 1 uploaded \xC2\xB7 1 downloaded \xC2\xB7 2 conflicts");
	return checkReport("test_runner");
}
