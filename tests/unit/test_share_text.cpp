// ============================================================================
// tests/unit/test_share_text.cpp
// The pure rules of Settings > Share (core/share_text.h): which
// pasted paths may be read, what folder an import is written to, and how a
// paste is recognised as a share.
//
// WHY THIS EXISTS. Every rule here stands between a stranger's text and the
// player's disk or network. The refused path forms are the point: a UNC path
// read by the plugin would open SMB to the sharer's machine and hand it the
// player's NTLM hash (plan review, 23 Dec), so each form is pinned by name.
// ============================================================================
#include <string>

#include "doctest.h"

#include "core/share_text.h"

using namespace ShareText;

TEST_CASE("share: a local drive path to a .txt or .ini is accepted") {
    CHECK(isSafeImportPath("C:\\Users\\me\\Downloads\\aiden.txt"));
    CHECK(isSafeImportPath("D:/shares/aiden.INI"));
    CHECK(isSafeImportPath("  \"C:\\Users\\me\\Downloads\\message.txt\"  "));
    CHECK(importPath("\"C:\\a\\b.txt\"") == "C:\\a\\b.txt");
}

TEST_CASE("share: paths that reach another machine or a device are refused") {
    CHECK_FALSE(isSafeImportPath("\\\\evil-host\\share\\aiden.txt"));       // UNC
    CHECK_FALSE(isSafeImportPath("//evil-host/share/aiden.txt"));           // UNC, forward slashes
    CHECK_FALSE(isSafeImportPath("\\\\?\\UNC\\evil-host\\share\\a.txt"));   // long-path UNC
    CHECK_FALSE(isSafeImportPath("\\\\?\\C:\\shares\\a.txt"));              // long-path prefix
    CHECK_FALSE(isSafeImportPath("\\\\.\\C:\\shares\\a.txt"));              // device namespace
    CHECK_FALSE(isSafeImportPath("\\\\.\\pipe\\x.txt"));                    // a named pipe
}

TEST_CASE("share: relative, odd and non-text paths are refused") {
    CHECK_FALSE(isSafeImportPath("aiden.txt"));                 // relative
    CHECK_FALSE(isSafeImportPath("..\\aiden.txt"));
    CHECK_FALSE(isSafeImportPath("C:aiden.txt"));               // drive-relative
    CHECK_FALSE(isSafeImportPath("C:\\a\\..\\b\\aiden.txt"));   // a ".." segment
    CHECK_FALSE(isSafeImportPath("C:\\a\\aiden.txt:stream"));   // an NTFS stream
    CHECK_FALSE(isSafeImportPath("C:\\a\\aiden.exe"));
    CHECK_FALSE(isSafeImportPath("C:\\a\\aiden.dlo"));
    CHECK_FALSE(isSafeImportPath("C:\\a\\b.txt\nC:\\c.txt"));   // two lines
    CHECK_FALSE(isSafeImportPath("https://example.com/aiden.txt"));
    CHECK_FALSE(isSafeImportPath(""));
    // ".." inside a name is a name, not a segment.
    CHECK(isSafeImportPath("C:\\a\\my..layout.txt"));
}

TEST_CASE("share: the folder id is safe whatever the name") {
    CHECK(folderId("Aiden") == "aiden");
    CHECK(folderId("Thomas4F") == "thomas4f");
    CHECK(folderId("  Big Air 2.0 ") == "big-air-2-0");
    CHECK(folderId("..\\..\\Windows") == "windows");
    CHECK(folderId("con") == "con-preset");
    CHECK(folderId("NUL") == "nul-preset");
    CHECK(folderId("com1") == "com1-preset");
    CHECK(folderId("LPT9") == "lpt9-preset");
    CHECK(folderId("console") == "console");                    // only the exact names
    CHECK(folderId("...") == "shared");
    CHECK(folderId("") == "shared");
    CHECK(folderId("\xe5\xe4\xf6") == "shared");               // nothing ASCII left
    CHECK(folderId(std::string(80, 'a')).size() == 32);
}

TEST_CASE("share: the shown name keeps letters, drops what would break the INI") {
    CHECK(displayName("  Aiden ") == "Aiden");
    CHECK(displayName("A;b") == "Ab");                          // ';' would start a comment
    CHECK(displayName("[x]=y") == "xy");
    CHECK(displayName("Sm\xf6ksta") == "Sm\xf6ksta");          // CP1252 letters stay
    CHECK(displayName(std::string(40, 'b')).size() == 24);
}

TEST_CASE("share: a paste is a share only when [Share] opens it") {
    CHECK(isShareText("[Share]\nname=a\n"));
    CHECK(isShareText("; MXBMRP3 share\n\n[Share]\n"));
    CHECK_FALSE(isShareText("[Rumble]\nenabled=1\n[Share]\n"));
    CHECK_FALSE(isShareText("hello"));
    CHECK_FALSE(isShareText(""));
}

TEST_CASE("share: chat fences and CRLF are undone") {
    CHECK(unwrap("```ini\r\n[Share]\r\nname=a\r\n```") == "[Share]\nname=a");
    CHECK(unwrap("```\n[Share]\n```") == "[Share]");
    CHECK(unwrap("  [Share]\r\n") == "[Share]");
    CHECK(isShareText(unwrap("```\n[Share]\nname=a\n```")));
}
