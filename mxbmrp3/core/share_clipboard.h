// ============================================================================
// core/share_clipboard.h
// The Windows clipboard for Settings > Share: the whole share text
// out (Copy) and in (Paste). Separate from HotkeyManager's paste, which feeds
// one text field and keeps 256 printable characters; a share is many KB.
//
// TEXT IS UNICODE ON THE CLIPBOARD (CF_UNICODETEXT both ways), and CP1252 in the
// plugin: settings files and the in-game font are CP1252, so a rider name with
// an accent goes out as the right character and comes back as the same byte. A
// character CP1252 has no byte for arrives as '?'.
//
// Game thread only, on a click. The test build can stand a string in for the
// clipboard (MXBMRP3_Test_ShareClipboard), since a headless Wine run has none
// worth trusting.
// ============================================================================
#pragma once

#include <cstddef>
#include <string>

namespace ShareClipboard {

// The clipboard's text, cut at maxBytes + 1 (so the caller can tell "too big").
// False when there is no text on it.
bool readText(std::string& out, size_t maxBytes);
// Replaces the clipboard with `text`. False when the clipboard could not be opened.
bool writeText(const std::string& text);

#if defined(MXBMRP3_TEST_BUILD)
// While set, readText/writeText use this string instead of the clipboard.
void setTestClipboard(bool use, const std::string& text = std::string());
const std::string& testClipboard();
#endif

}  // namespace ShareClipboard
