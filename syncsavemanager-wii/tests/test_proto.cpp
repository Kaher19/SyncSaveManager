// Host tests for source/net/proto.cpp and source/sync/state_file.cpp.
#include "net/proto.h"
#include "sync/state_file.h"
#include "check.h"

static const std::string H = std::string(64, 'a');

static void testReply()
{
	Reply s;
	CHECK(parseReply("OK", s) && s.ok && s.rest.empty());
	CHECK(parseReply("OK 3", s) && s.ok && s.rest == "3");
	CHECK(parseReply("ERR 404 no save for RMCE", s) && !s.ok && s.code == 404 && s.rest == "no save for RMCE");
	CHECK(parseReply("ERR 400", s) && s.code == 400);
	CHECK(!parseReply("ERR x", s));
	CHECK(!parseReply("OKAY", s));
	CHECK(!parseReply("", s));
}

static void testList()
{
	ListEntry e;
	CHECK(parseListEntry("RSPE " + H + " 2 160416", e) && e.id == "RSPE" && e.files == 2 && e.bytes == 160416);
	CHECK(!parseListEntry("rspe " + H + " 2 1", e));
	CHECK(!parseListEntry("RSPE abc 2 1", e));
	CHECK(!parseListEntry("RSPE " + H + " 999 1", e));
	CHECK(!parseListEntry("RSPE " + H + " 2", e));
	CHECK(!parseListEntry("RSPE " + H + " 2 1 extra", e));
}

static void testSaveHeader()
{
	uint32_t n;
	uint64_t b;
	std::string h;
	CHECK(parseSaveHeader("2 10 " + H, n, b, h) && n == 2 && b == 10 && h == H);
	CHECK(!parseSaveHeader("2 10 xyz", n, b, h));
	CHECK(!parseSaveHeader("2 99999999999 " + H, n, b, h));
}

static void testFrame()
{
	FrameHeader f;
	CHECK(parseFrameHeader("FILE " + H + " 5 sub/a.dat", f) && f.size == 5 && f.path == "sub/a.dat");
	CHECK(parseFrameHeader("FILE " + H + " 0 FILE 1.DAT", f) && f.path == "FILE 1.DAT");
	CHECK(!parseFrameHeader("FILE " + H + " 5 ../evil", f));
	CHECK(!parseFrameHeader("FILE " + H + " 5", f));
	CHECK(!parseFrameHeader("FILE xyz 5 a", f));
	CHECK(!parseFrameHeader("DATA " + H + " 5 a", f));
}

static void testHere()
{
	int port;
	std::string host;
	CHECK(parseHere("SYNCSAVEMANAGER_HERE v1 48201 My PC\n", port, host) && port == 48201 && host == "My PC");
	CHECK(!parseHere("SYNCSAVEMANAGER_HERE v1 48201 My PC", port, host));
	CHECK(!parseHere("SYNCSAVEMANAGER_HERE v2 48201 x\n", port, host));
	CHECK(!parseHere("SYNCSAVEMANAGER_HERE v1 0 x\n", port, host));
	CHECK(!parseHere("SYNCSAVEMANAGER_HERE v1 99999 x\n", port, host));
}

static void testCheckStatus()
{
	CheckReply c;
	StatusReply st0;
	CHECK(parseCheckReply("no_cloud none " + H, c) && c.state == "no_cloud" && c.action == "none" && c.newBase == H);
	CHECK(parseCheckReply("conflict ask -", c) && c.newBase.empty());
	CHECK(!parseCheckReply("conflict overwrite -", c));
	CHECK(!parseCheckReply("happy none -", c));
	CHECK(!parseCheckReply("", c));
	CHECK(!parseStatusReply("", st0));
	CHECK(!parseCheckReply("no_cloud none", c));
	CHECK(!parseCheckReply("no_cloud none - x", c));
	StatusReply st;
	CHECK(parseStatusReply("automatic disabled -", st) && st.mode == "automatic" && st.cloud == "disabled");
	CHECK(!parseStatusReply("sometimes disabled -", st));
	CHECK(!parseStatusReply("automatic disabled", st));

	AppInfo ai;
	CHECK(parseAppInfo("none", ai) && !ai.present);
	CHECK(parseAppInfo("0.0.2 " + H + " 1234", ai) && ai.present && ai.version == "0.0.2" && ai.size == 1234);
	CHECK(!parseAppInfo("0.0.2 " + H + " 99999999", ai)); // over 16 MiB
	CHECK(!parseAppInfo("0.0.2; " + H + " 12", ai));
	CHECK(!parseAppInfo("0.0.2 " + H, ai));
	uint64_t size;
	std::string sha;
	CHECK(parseGetApp("1234 " + H, size, sha) && size == 1234 && sha == H);
	CHECK(!parseGetApp("0 " + H, size, sha));
	CHECK(!parseGetApp("12 nothex", size, sha));
	CHECK(compareVersions("0.0.10", "0.0.9") > 0);
	CHECK(compareVersions("1.0", "1.0.0") == 0);
	CHECK(compareVersions("0.1", "0.0.99") > 0);
	CHECK(compareVersions("0.0.1", "0.0.2") < 0);
}

static void testState()
{
	StateMap m = parseState("last_ip=192.168.1.20\r\nbroken line\n=novalue\nbase.RSPE=" + H + "\n");
	CHECK_EQ(m.size(), (size_t)2);
	CHECK_EQ(m["last_ip"], "192.168.1.20");
	CHECK(parseState(formatState(m)) == m);
	StateMap bad{{"a=b", "x"}, {"ok", "line\nbreak"}, {"fine", "1"}};
	CHECK_EQ(formatState(bad), "fine=1\n");
}

static void testTitles()
{
	TitleEntry t;
	CHECK(parseTitleEntry("RSPE\tWii Sports\tNTSC-U\tNintendo\t2006", t) && t.id == "RSPE" && t.title == "Wii Sports" && t.region == "NTSC-U" &&
	      t.publisher == "Nintendo" && t.year == "2006");
	CHECK(parseTitleEntry("RZZE\tRZZE\t-\t-\t-", t) && t.title == "RZZE" && t.region.empty() && t.year.empty());
	CHECK(!parseTitleEntry("RSPE\tWii Sports\tNTSC-U\tNintendo", t));
	CHECK(!parseTitleEntry("RSPE\ta\tb\tc\td\te", t));
	CHECK(!parseTitleEntry("rspe\ta\tb\tc\td", t));
}

int main()
{
	testTitles();
	testReply();
	testList();
	testSaveHeader();
	testFrame();
	testHere();
	testCheckStatus();
	testState();
	return checkReport("test_proto");
}
