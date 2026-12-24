// ============================================================================
// core/share_text.h
// The pure rules of Settings > Share: what a pasted clipboard is,
// which file paths may be read, and what folder name an import gets. No
// Windows, no files: settings_share.cpp does the I/O and these decide it, so
// the rules are unit-tested on Linux (tests/unit/test_share_text.cpp).
//
// WHY EACH RULE IS STRICT. A share comes from a stranger: a Discord message, a
// forum post, a file they sent. The text itself is only ever read through the
// presets' allow-lists, but three things around it touch the disk, and each is
// held to the narrowest form that still does the job:
//   - a pasted PATH is read only when it is a local drive path (X:\...) to a
//     .txt or .ini. A UNC path (\\host\share) would open SMB to the stranger's
//     machine and hand it the player's NTLM hash; a device path (\\.\, \\?\)
//     reaches past the file system. Relative paths mean nothing in a game.
//   - the FOLDER an import is written to is built from the sharer's name, so it
//     is cut to [a-z0-9-], can never be a Windows reserved device name, and has
//     a fallback when nothing is left.
//   - the text is CAPPED (kMaxShareBytes) before anything parses it.
// ============================================================================
#pragma once

#include <cctype>
#include <cstddef>
#include <string>

namespace ShareText {

// Larger than any real share (a full layout of every HUD on four profiles is
// ~20 KB), small enough that a pasted novel is refused before it is parsed.
constexpr size_t kMaxShareBytes = 256 * 1024;

// The first section of every share, and how a paste is recognised as one.
constexpr const char* kSection = "Share";
// The share format's own version (the settings inside carry [Settings] version).
constexpr int kFormatVersion = 1;

inline std::string trim(const std::string& s) {
    size_t b = 0;
    size_t e = s.size();
    while (b < e && std::isspace(static_cast<unsigned char>(s[b]))) ++b;
    while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1]))) --e;
    return s.substr(b, e - b);
}

inline std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// What a forum or chat does to pasted text, undone: a ``` fence (with or
// without a language tag) around it, CRLF line ends. Anything else is left as
// it is; the INI reader skips what it does not know.
inline std::string unwrap(const std::string& pasted) {
    std::string t = trim(pasted);
    if (t.compare(0, 3, "```") == 0) {
        const size_t firstNl = t.find('\n');
        const size_t close = t.rfind("```");
        if (firstNl != std::string::npos && close != std::string::npos && close > firstNl) {
            t = t.substr(firstNl + 1, close - firstNl - 1);
        }
    }
    std::string out;
    out.reserve(t.size());
    for (char c : t) {
        if (c != '\r') out += c;
    }
    return trim(out);
}

// The text opens a share: a [Share] section line before any other section.
// Comment lines (;) and blank lines may come first.
inline bool isShareText(const std::string& text) {
    size_t at = 0;
    while (at < text.size()) {
        size_t nl = text.find('\n', at);
        if (nl == std::string::npos) nl = text.size();
        const std::string line = trim(text.substr(at, nl - at));
        at = nl + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#') continue;
        return line == std::string("[") + kSection + "]";
    }
    return false;
}

// A local file a pasted line may name: one line, X:\ or X:/ then a path, no
// ".." segment, ending in .txt or .ini. Everything else is refused, the forms
// that reach another machine or a device first of all.
inline bool isSafeImportPath(const std::string& raw) {
    std::string p = trim(raw);
    if (p.size() >= 2 && p.front() == '"' && p.back() == '"') p = p.substr(1, p.size() - 2);
    if (p.size() < 7 || p.size() > 260) return false;               // "C:\a.ini" is the shortest
    if (p.find('\n') != std::string::npos) return false;
    if (!std::isalpha(static_cast<unsigned char>(p[0])) || p[1] != ':') return false;
    if (p[2] != '\\' && p[2] != '/') return false;                  // "C:x.ini" is drive-relative
    for (char c : p) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || c == '*' || c == '?' || c == '<' || c == '>' || c == '|' || c == '"') return false;
    }
    if (p.find(':', 2) != std::string::npos) return false;          // an NTFS stream (a.txt:b)
    // No ".." segment, so the path names the file it shows.
    for (size_t start = 3; start <= p.size();) {
        size_t end = p.find_first_of("\\/", start);
        if (end == std::string::npos) end = p.size();
        if (end - start == 2 && p.compare(start, 2, "..") == 0) return false;
        start = end + 1;
    }
    const std::string ext = lower(p.substr(p.size() - 4));
    return ext == ".txt" || ext == ".ini";
}

// The pasted line as a path to open (quotes removed), for a line isSafeImportPath accepted.
inline std::string importPath(const std::string& raw) {
    std::string p = trim(raw);
    if (p.size() >= 2 && p.front() == '"' && p.back() == '"') p = p.substr(1, p.size() - 2);
    return p;
}

// Windows device names, which name a device in every folder whatever the
// extension: a folder called "con" cannot be made, and "nul" swallows writes.
inline bool isReservedName(const std::string& id) {
    static const char* const kNames[] = {"con", "prn", "aux", "nul"};
    for (const char* n : kNames) {
        if (id == n) return true;
    }
    if (id.size() == 4 && (id.compare(0, 3, "com") == 0 || id.compare(0, 3, "lpt") == 0) &&
        id[3] >= '0' && id[3] <= '9') {
        return true;
    }
    return false;
}

// The folder an import of `name` is written to: lower case a-z and 0-9, every
// other run of characters one '-', none at either end, at most 32 long; a
// reserved device name gets "-preset" after it; nothing left gives "shared".
inline std::string folderId(const std::string& name) {
    std::string id;
    bool dash = false;
    for (char c : name) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (std::isalnum(u) && u < 0x80) {
            if (dash && !id.empty()) id += '-';
            id += static_cast<char>(std::tolower(u));
            dash = false;
        } else {
            dash = true;
        }
        if (id.size() >= 32) break;
    }
    while (!id.empty() && (id.back() == '-' || id.back() == '.')) id.pop_back();
    if (id.empty()) return "shared";
    if (isReservedName(id)) id += "-preset";
    return id;
}

// The longest share name, here and in the menu's Name field.
constexpr size_t kMaxNameChars = 24;

// The shown name of a share, cut to what a dropdown entry and a [pack] name=
// line can hold: printable ASCII and Latin-1 only (the in-game font is CP1252),
// no ';' (it would start a comment in the INI), at most kMaxNameChars.
inline std::string displayName(const std::string& raw) {
    std::string out;
    for (char c : trim(raw)) {
        const unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7F || c == ';' || c == '[' || c == ']' || c == '=') continue;
        out += c;
        if (out.size() >= kMaxNameChars) break;
    }
    return trim(out);
}

}  // namespace ShareText
