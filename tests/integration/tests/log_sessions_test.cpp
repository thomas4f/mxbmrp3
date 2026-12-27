// ============================================================================
// tests/integration/tests/log_sessions_test.cpp
// The log is ONE file that keeps earlier launches (logger.cpp, at
// SESSION_HEADER), so a player's report still holds the session before the one
// where they noticed something. Before this each launch started the file
// over, and the launch that showed the problem was gone by the time anyone
// asked for the log. Pins, through the real DLL and the real mxbmrp3_log.txt:
//
//   1. A second launch APPENDS under its own dated header; the first
//      launch's lines are still there, above it.
//   2. Past the cap, the oldest sessions are dropped WHOLE at launch: the file
//      then starts at a session header, the newest earlier sessions survive
//      byte for byte, and no temp file is left behind.
//   3. One earlier session bigger than the cap is dropped entirely rather
//      than cut mid-session.
//   4. A line that merely CONTAINS the header text is no session start: only
//      a header at the start of a line is.
//   5. A trim that cannot replace the file (something holds it open and
//      will not share deleting, as a scanner or an editor may) leaves the
//      log as it was, appends to it, and leaves no temp file behind.
// The sizes below follow the 2 MB cap in logger.cpp; a changed cap fails here.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "ini.h"

#include <windows.h>

#include <fstream>
#include <string>

namespace {
const std::string kSave = "Z:\\tmp\\mxbmrp3-tests\\log-sessions\\";
const std::string kLog = kSave + "mxbmrp3\\mxbmrp3_log.txt";
const char* const kHeader = "==== Session ";

// One made-up earlier session of about `bytes`: a header, then lines that
// carry `tag` so the test can tell which sessions are still in the file.
std::string session(const char* tag, size_t bytes, const char* date = "2026-01-01 10:00:00") {
    std::string s = std::string(kHeader) + date + " ====\r\n";
    const std::string line = std::string("[10:00:00.000] [INFO] ") + tag + " filler line of an earlier session\r\n";
    while (s.size() < bytes) s += line;
    return s + "\r\n";
}

void writeLog(const std::string& content) {
    CreateDirectoryA("Z:\\tmp\\mxbmrp3-tests", nullptr);
    CreateDirectoryA(kSave.c_str(), nullptr);
    CreateDirectoryA((kSave + "mxbmrp3").c_str(), nullptr);
    std::ofstream(kLog, std::ios::binary | std::ios::trunc) << content;
}

void launchOnce() {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(kSave.c_str());
    host.shutdown();   // flushes the log
}

size_t count(const std::string& hay, const std::string& needle) {
    size_t n = 0;
    for (size_t at = hay.find(needle); at != std::string::npos; at = hay.find(needle, at + 1)) ++n;
    return n;
}

// Session headers at the start of a line, the only place one counts.
size_t headers(const std::string& log) {
    return (log.rfind(kHeader, 0) == 0 ? 1 : 0) + count(log, std::string("\n") + kHeader);
}

bool exists(const std::string& path) { return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES; }
}  // namespace

TEST_CASE("log sessions: a second launch appends under its own dated header") {
    CreateDirectoryA("Z:\\tmp\\mxbmrp3-tests", nullptr);
    CreateDirectoryA(kSave.c_str(), nullptr);
    DeleteFileA(kLog.c_str());

    launchOnce();
    const std::string first = ini::readFile(kLog);
    REQUIRE_FALSE(first.empty());
    CHECK_MESSAGE(first.rfind(kHeader, 0) == 0, "a new file starts with the session header, no blank line");
    CHECK(headers(first) == 1);
    // "==== Session YYYY-MM-DD HH:MM:SS ====": the date the timestamps lack.
    const std::string head = first.substr(0, first.find("\r\n"));
    CHECK(head.size() == std::string(kHeader).size() + 19 + 5);
    CHECK(head[std::string(kHeader).size() + 4] == '-');
    CHECK(head.substr(head.size() - 5) == " ====");

    launchOnce();
    const std::string both = ini::readFile(kLog);
    CHECK_MESSAGE(both.compare(0, first.size(), first) == 0, "the first launch's lines were changed or lost");
    CHECK(headers(both) == 2);
    CHECK(count(both, "Logger initialized") == 2);
    CHECK(count(both, "Logger shutting down") == 2);
    // A blank line sets the second session off from the first.
    CHECK(both.find(std::string("\r\n\r\n") + kHeader, first.size() - 2) != std::string::npos);
}

TEST_CASE("log sessions: past the cap the oldest sessions go whole, the newest stay untouched") {
    // 0.9 MB each: 2.7 MB in all, and only the last two fit in 2 MB.
    const std::string a = session("AAAA", 900 * 1024);
    const std::string b = session("BBBB", 900 * 1024);
    const std::string c = session("CCCC", 900 * 1024);
    writeLog(a + b + c);

    launchOnce();
    const std::string log = ini::readFile(kLog);
    CHECK_MESSAGE(log.find("AAAA") == std::string::npos, "the oldest session was not dropped");
    CHECK_MESSAGE(log.compare(0, b.size() + c.size(), b + c) == 0,
                  "the kept sessions are not byte for byte what they were");
    CHECK(headers(log) == 3);   // B, C and this launch
    CHECK(count(log, "Logger initialized") == 1);
    CHECK_FALSE(exists(kLog + ".tmp"));

    // Under the cap now, so the next launch drops nothing.
    launchOnce();
    const std::string again = ini::readFile(kLog);
    CHECK(again.compare(0, log.size(), log) == 0);
    CHECK(headers(again) == 4);
}

TEST_CASE("log sessions: one earlier session past the cap is dropped, never cut in the middle") {
    writeLog(session("HUGE", 2200 * 1024));

    launchOnce();
    const std::string log = ini::readFile(kLog);
    CHECK(log.find("HUGE") == std::string::npos);
    CHECK(log.rfind(kHeader, 0) == 0);
    CHECK(headers(log) == 1);
    CHECK(count(log, "Logger initialized") == 1);
}

TEST_CASE("log sessions: header text inside a line is not a session start") {
    // The old session's lines QUOTE the header mid-line, all through the part
    // of the file a trim looks at; the only real header after the first is
    // KEEP's. A trim that matched the quoted text would keep half of OLD.
    std::string old = std::string(kHeader) + "2026-01-01 09:00:00 ====\r\n";
    const std::string quoting = std::string("[09:00:00.000] [INFO] OLD said ") + kHeader + "2026 ====\r\n";
    while (old.size() < 1900 * 1024) old += quoting;
    const std::string keep = session("KEEP", 300 * 1024);
    writeLog(old + "\r\n" + keep);

    launchOnce();
    const std::string log = ini::readFile(kLog);
    CHECK_MESSAGE(log.find("OLD said") == std::string::npos, "the trim cut inside a session");
    CHECK(log.compare(0, keep.size(), keep) == 0);
}

TEST_CASE("log sessions: a trim that cannot replace the file appends instead and leaves no temp") {
    const std::string a = session("AAAA", 900 * 1024);
    const std::string b = session("BBBB", 900 * 1024);
    const std::string c = session("CCCC", 900 * 1024);
    writeLog(a + b + c);

    // Shares reading and writing, so the plugin can read and append, but not
    // deleting, so nothing can be moved over the file.
    const HANDLE held = CreateFileA(kLog.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    REQUIRE(held != INVALID_HANDLE_VALUE);
    launchOnce();
    CloseHandle(held);

    const std::string log = ini::readFile(kLog);
    CHECK_MESSAGE(log.compare(0, a.size() + b.size() + c.size(), a + b + c) == 0,
                  "a failed trim changed what was in the log");
    CHECK(headers(log) == 4);
    CHECK(count(log, "Logger initialized") == 1);
    CHECK_FALSE(exists(kLog + ".tmp"));

    // Nothing holds it now: the next launch trims as usual.
    launchOnce();
    const std::string after = ini::readFile(kLog);
    CHECK(after.find("AAAA") == std::string::npos);
    CHECK(after.rfind(std::string(kHeader) + "2026-01-01", 0) == 0);
}
