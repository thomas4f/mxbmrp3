// ============================================================================
// tests/unit/test_web_path.cpp
// Which request paths the overlay's static handler may look up under the web
// root (core/http_server_internal.h: isServableWebPath / isWindowsDeviceName).
//
// WHY THIS EXISTS. A path that names a Windows device opens the device, not a
// file, and under Wine nothing does, so http_test's device requests pass with
// or without the check. This pins the rule where it can fail: the reserved
// names in every spelling Windows honours, the superscript COM/LPT digits
// included (bytes 0xB9, 0xB2, 0xB3 to the ANSI file calls), and the ordinary
// names that only look like them.
// ============================================================================
#include "doctest.h"

#include "core/http_server_internal.h"

using http_server_detail::isServableWebPath;
using http_server_detail::isWindowsDeviceName;

TEST_CASE("web path: Windows device names are refused in every spelling") {
    for (const char* name : {"CON", "con", "Prn", "aux", "NUL", "nul.txt", "COM1", "com9.js", "LPT0",
                             "lpt9", "COM1 ", "CON .txt", "CONIN$", "conout$", "COM\xB9", "lpt\xB2.js",
                             "COM\xB3"}) {
        CAPTURE(name);
        CHECK(isWindowsDeviceName(name));
    }
    for (const char* name : {"CONFIG", "console.js", "COM", "COM10", "LPT", "com1x", "COM\xB4", "NULL",
                             "index.html", "aux_logo.png"}) {
        CAPTURE(name);
        CHECK_FALSE(isWindowsDeviceName(name));
    }
}

TEST_CASE("web path: a device anywhere in the path, a climb or a trimmed name is not served") {
    CHECK(isServableWebPath("/index.html"));
    CHECK(isServableWebPath("/js/overlay-config.js"));
    for (const char* path : {"/nul", "/js/com1.js", "/COM\xB9", "/fonts/CONOUT$", "/../index.html",
                             "/index.html.", "/index.html ", "/a\\b", "/c:x"}) {
        CAPTURE(path);
        CHECK_FALSE(isServableWebPath(path));
    }
}
