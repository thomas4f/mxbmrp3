// ============================================================================
// core/plugin_utils.h
// Utility functions for formatting, string conversion, and calculations
// ============================================================================
#pragma once

#include <cctype>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <sstream>
#include <iomanip>

// Signed distance from `behind` to `ahead` along the racing line, as a
// fraction of a lap in (-0.5, 0.5]. Track positions are normalised 0..1 and
// wrap at start/finish, so a plain subtraction says 0.8 of a lap where the
// truth is 0.2 the other way — which is the difference between "on your tail"
// and "most of a lap back".
//
// Eight sites wrote these three lines themselves, in two flavours nobody would
// notice going wrong: the SIGNED form, which answers "who is ahead" (teleport
// detection, the spotter's rider-behind/alongside scan), and the UNSIGNED one,
// which answers "how far apart" (the radar's proximity ring and its parallel-
// straight fade, the segment timer's split snapping and loop closure). The
// second is fabs() of the first, so one primitive covers both. Multiply by
// trackLength for metres.
inline float alongTrackDelta(float ahead, float behind) {
    float d = ahead - behind;
    if (d > 0.5f) d -= 1.0f;    // wrapped backward through start/finish
    if (d < -0.5f) d += 1.0f;   // wrapped forward through start/finish
    return d;
}

// How far apart two points are along the lap, 0..0.5, direction discarded.
inline float trackSeparation(float a, float b) {
    const float d = alongTrackDelta(a, b);
    return d < 0.0f ? -d : d;
}

class PluginUtils {
public:
    static void formatTimeMinutesSeconds(int milliseconds, char* buffer, size_t bufferSize);

    // Session clock text: the MM:SS countdown normally, or a time+lap race's
    // overtime label when lapsToGo >= 0 (see PluginData::getLeaderLapsToGo):
    // ">1" -> "N TO GO", 1 -> "FINAL LAP", 0 -> "CHECKERED". lapsAfterClock > 0
    // (SessionData::lapsAfterClock) appends the laps still to come to the
    // countdown: "12:34 + 2 laps", "00:00 + 1 lap". Every session clock the
    // plugin shows goes through here, in-game and on the web, so all match;
    // each feeds it PluginData::getSessionClockTime() (full length on the grid).
    // SESSION_CLOCK_CHARS sizes the buffer for the longest result.
    // `shown`: the HUDs' copy, its labels in the language shown (the web JSON
    // and Steam status keep English). `compact`: a time+laps race's laps as
    // "+ 2L", for a deck's narrow line.
    static constexpr size_t SESSION_CLOCK_CHARS = 24;
    static void formatSessionClock(int lapsToGo, int sessionTimeMs, int lapsAfterClock,
                                   char* buffer, size_t bufferSize, bool shown = false, bool compact = false);

    // Session length/format string: "8:00" (time only), "6L" (laps only),
    // "8:00 + 6L" (both), or "" (neither). The compact code for what is read
    // outside the game: Discord, the Steam status (and so the Friends HUD) and
    // the web overlay's JSON - English, like the clock there.
    static void formatSessionFormat(int sessionLengthMs, int numLaps, char* buffer, size_t bufferSize);
    // The same, with the laps spelled out ("10 laps", "8:00 + 1 lap"): the HUDs'
    // Session line and Timing Format row, where it sits beside the session clock's
    // "12:34 + 2 laps", and the Event Log's session start, which is a sentence
    // ("Race 1 started: 10 laps"). `shown` as for formatSessionClock: the HUDs'
    // copy, in the language shown (the Event Log stores English).
    static void formatSessionFormatWords(int sessionLengthMs, int numLaps, char* buffer, size_t bufferSize,
                                         bool shown = false);

    // Format lap time as "M:SS.mmm" (or "MM:SS.mmm" for times >= 10 minutes)
    // Compact mode (global setting): drops leading "0:" for times under 1 minute → "SS.mmm"
    static void formatLapTime(int lapTimeMs, char* buffer, size_t bufferSize);

    // Format time difference/gap as "+/-M:SS.mmm" (or "+/-MM:SS.mmm" for >= 10 minutes)
    // Compact mode (global setting): drops leading "0:" for gaps under 1 minute → "+/-SS.mmm"
    // tenths: the same with the last TIME_DIFF_TENTHS_HIDDEN digits left off (cut, not
    // rounded, so it is the start of the thousandths form): a live gap, which would
    // flicker in thousandths. Drawn where those digits would end, it does not move.
    static void formatTimeDiff(char* buffer, size_t bufferSize, int diffMs, bool tenths = false);
    static constexpr int TIME_DIFF_TENTHS_HIDDEN = 2;

    // Format lap time with tenths of seconds (M:SS.s format) for pitboard display
    // Compact mode (global setting): drops leading "0:" for times under 1 minute → "SS.s"
    static void formatLapTimeTenths(int lapTimeMs, char* buffer, size_t bufferSize);

    // Format gap as compact string: "+13.3" for <1min, "+1:13.3" for >=1min
    // Single decimal (tenths) for cleaner pitboard-style display
    static void formatGapCompact(char* buffer, size_t bufferSize, int diffMs);

    // Format duration as "Xh XXm" for hours, "M:SS" for minutes, "0:00" for zero
    static void formatDuration(int64_t totalMs, char* buffer, size_t bufferSize);

    // Format distance with appropriate units: "X,XXX km" for >=1000km, "X km" for >=1km,
    // "X m" for <1km. `miles` (the Speed unit is mph): the same in mi, and feet under 0.1 mi.
    // Header-only so tests/unit/test_plugin_utils.cpp can pin it.
    static void formatDistance(double meters, char* buffer, size_t bufferSize, bool miles) {
        if (bufferSize < 10) {  // Need space for at least "1,234 km\0"
            if (bufferSize > 0) buffer[0] = '\0';
            return;
        }
        // Metric: metres under 1 km. Miles: feet under a tenth of a mile (528 ft),
        // the way a US trip meter reads, then tenths and hundredths of a mile.
        const char* longUnit = miles ? "mi" : "km";
        const char* shortUnit = miles ? "ft" : "m";
        if (meters <= 0.0) {
            snprintf(buffer, bufferSize, "0 %s", shortUnit);
            return;
        }
        const double big = miles ? meters / 1609.344 : meters / 1000.0;
        if (big >= 1000.0) {
            // Use comma-separated thousands for large distances (no decimals)
            char raw[32];
            snprintf(raw, sizeof(raw), "%.0f", big);
            int len = static_cast<int>(strlen(raw));
            // Insert commas into buffer with bounds checking
            char* out = buffer;
            size_t remaining = bufferSize;
            for (int i = 0; i < len; ++i) {
                if (i > 0 && (len - i) % 3 == 0) {
                    if (remaining < 2) break;  // Need room for comma + more
                    *out++ = ',';
                    remaining--;
                }
                if (remaining < 2) break;  // Need room for char + null
                *out++ = raw[i];
                remaining--;
            }
            // Append the unit suffix with safe bounds
            snprintf(out, remaining, " %s", longUnit);
        } else if (big >= 100.0) {
            snprintf(buffer, bufferSize, "%.1f %s", big, longUnit);   // 100-999: 1 decimal
        } else if (big >= (miles ? 0.1 : 1.0)) {
            snprintf(buffer, bufferSize, "%.2f %s", big, longUnit);   // up to 99: 2 decimals
        } else {
            // Not "small": <windows.h> (rpcndr.h) #defines small as char, so MSVC
            // reads "const double char" (the mingw cross-build doesn't see it).
            const double shortDistance = miles ? meters * 3.28084 : meters;
            snprintf(buffer, bufferSize, "%d %s", static_cast<int>(shortDistance), shortUnit);
        }
    }

    static const char* getEventTypeString(int eventType);
    static const char* getSessionString(int eventType, int session, bool brief = false);
    // Server "where you are" label shared by the SessionHud server row, Discord and
    // Steam presence: the reported name; "Testing" for a known-offline/solo session
    // (serverType == 0). When serverType is unknown (< 0: GP Bikes / KRP don't expose
    // it, MX Bikes leaves it so while spectating), it's "Online" if the session has
    // >1 rider (these games have no AI, so multiple riders means real opponents) and
    // "Unknown" otherwise. riderCount defaults to 0 (-> "Unknown") for callers that
    // don't have it. Uses DisplayStrings::ServerLabel.
    static const char* serverLabel(int serverType, const char* serverName, int riderCount = 0);
    // serverLabel as a HUD draws it: "Testing"/"Online"/"Unknown" translated, a
    // server's own name never. The web overlay and Steam status keep English.
    static const char* shownServerLabel(int serverType, const char* serverName, int riderCount = 0);
    static const char* getSessionStateString(int sessionState);
    static const char* getRiderStateAbbreviation(int riderState);
    static const char* getConditionsString(int conditions);
    static const char* getCommunicationTypeString(int commType);
    static const char* getReasonString(int reason);
    static const char* getOffenceString(int offence);

    static const char* getBikeAbbreviationPtr(const char* bikeName);
    static unsigned long getBikeBrandColor(const char* bikeName);
    static const char* getBikeBrandName(const char* bikeName);
    static float calculateMonospaceTextWidth(int numChars, float fontSize);

    // Match rider names, handling server-forced rating prefixes (e.g., "B1 | Thomas" matches "Thomas")
    // entryName: name from RaceAddEntry (may have prefix)
    // playerName: name from EventInit (original name)
    // maxEntryLen: maximum length for entry name comparison (handles game truncation)
    // Returns true if names match (exact or with prefix stripped)
    static bool matchRiderName(const char* entryName, const char* playerName, size_t maxEntryLen);

    // Sanitize an untrusted string for safe display/logging - e.g. a friend's
    // Steam rich presence, which is fully attacker-controlled (a forked/spoofed
    // plugin can publish arbitrary bytes). Strips C0 control characters and DEL
    // (kills newline/log-injection and renderer-breaking bytes) and clamps to
    // maxChars code points, appending "..." if truncated. Multibyte UTF-8 is
    // preserved (so international names survive) and truncation lands on a code
    // point boundary. NOTE: this does not guarantee *valid* UTF-8 output, so a
    // caller that forwards the result into a UTF-8-validating sink (e.g. the
    // web overlay JSON via nlohmann) must still guard that boundary.
    static std::string sanitizeUntrusted(const char* s, size_t maxChars = 256);

    // ASCII-lowercase in place, for the case-insensitive matches the parsers do
    // (an ini section header, a release asset's filename). Header-inline because
    // it is three lines and every caller is a parse loop.
    //
    // THE CAST IS THE POINT. std::tolower takes an int that must be EOF or
    // representable as unsigned char, and char is signed on MSVC - so any byte
    // from 0x80 up (an accented letter in a pack name) arrives negative and the
    // call is undefined behaviour. Written out by hand it compiles clean and
    // works until someone names a folder "Cafe" with the accent on.
    static void toLowerAscii(std::string& s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }

    // ASCII case-insensitive compare, the one the name lookups share (camera
    // names, a deck pack's names). Deliberately not _stricmp: that is an
    // MSVC/mingw extension and the Linux unit build compiles the callers too.
    // Bytes outside A-Z compare as they are, so an accented letter matches only
    // itself. False when either is null.
    static bool iequals(const char* a, const char* b) {
        if (a == nullptr || b == nullptr) return false;
        for (;; ++a, ++b) {
            char ca = *a, cb = *b;
            if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca - 'A' + 'a');
            if (cb >= 'A' && cb <= 'Z') cb = static_cast<char>(cb - 'A' + 'a');
            if (ca != cb) return false;
            if (ca == '\0') return true;
        }
    }

    // Truncate a display string to maxChars visible code points -- a plain cut,
    // no ellipsis (plugin_utils.cpp says why). UTF-8 aware:
    // counts code points and lands the cut on a char boundary. The shared
    // truncation used by the table HUDs (Records, Friends, Session, Standings) and
    // Discord presence so rider/server/track/bike names clip identically. Returns
    // empty for maxChars <= 0. NOTE: like sanitizeUntrusted, this does not
    // guarantee *valid* UTF-8 output (a cut can't split a code point, but a
    // malformed input byte passes through), so a caller forwarding into a
    // UTF-8-validating sink must still guard that boundary.
    static std::string fitText(const std::string& s, int maxChars);

    // fitText for a char buffer, cut in place (no allocation) -- for per-row
    // callers on the rebuild path (StandingsHud's LONG name column). fitText
    // itself delegates here, so the two cannot disagree. s[0..len) is the text and
    // s[len] must be writable (a NUL terminator is written at the new end when it
    // cuts). Returns the new length. Like fitText: text of <= maxChars code points
    // is left untouched (stray continuation bytes included); otherwise stray
    // continuation bytes are dropped and the first maxChars code points kept whole.
    static size_t fitTextInPlace(char* s, size_t len, int maxChars) {
        if (maxChars <= 0) { s[0] = '\0'; return 0; }
        int cps = 0;
        for (size_t i = 0; i < len; ++i) if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) ++cps;
        if (cps <= maxChars) return len;
        size_t w = 0;
        int seen = 0;
        for (size_t i = 0; i < len;) {
            const unsigned char c = static_cast<unsigned char>(s[i]);
            if ((c & 0xC0) == 0x80) { ++i; continue; }  // stray continuation byte
            if (seen >= maxChars) break;
            s[w++] = s[i++]; ++seen;
            // Carry the trailing continuation bytes of this code point.
            while (i < len && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) s[w++] = s[i++];
        }
        s[w] = '\0';
        return w;
    }

    // Strip leading and trailing whitespace from a C string, in place (no
    // allocation): cuts the tail with a NUL and returns a pointer to the first
    // non-blank character. For text from outside the plugin that arrives padded,
    // like the registry's ProcessorNameString ("AMD Ryzen 9 5950X 16-Core
    // Processor" followed by a run of spaces).
    static char* trimInPlace(char* s) {
        while (*s != '\0' && std::isspace(static_cast<unsigned char>(*s))) ++s;
        size_t len = std::strlen(s);
        while (len > 0 && std::isspace(static_cast<unsigned char>(s[len - 1]))) --len;
        s[len] = '\0';
        return s;
    }

    // Column position helper - used by standings and lap log HUDs
    // Sets target column position if flag is enabled, or -1.0 if disabled
    // Advances current position by the column width if enabled
    static void setColumnPosition(uint32_t enabledColumns, uint32_t flag, int width,
                                   float scaledFontSize, float& current, float& target);

    // Color conversion utility
    static constexpr unsigned long makeColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255) {
        return (static_cast<unsigned long>(a) << 24) |
            (static_cast<unsigned long>(b) << 16) |
            (static_cast<unsigned long>(g) << 8) |
            static_cast<unsigned long>(r);
    }

    // Apply opacity to an existing color (extracts RGB, applies alpha)
    // Example: applyOpacity(color, 0.5f) -> semi-transparent color
    static constexpr unsigned long applyOpacity(unsigned long baseColor, float opacity) {
        uint8_t r = baseColor & 0xFF;
        uint8_t g = (baseColor >> 8) & 0xFF;
        uint8_t b = (baseColor >> 16) & 0xFF;
        uint8_t a = static_cast<uint8_t>(opacity * 255.0f);
        return makeColor(r, g, b, a);
    }

    // Scale one colour's alpha by ANOTHER colour's, keeping its RGB.
    //
    // FOR THE DROP SHADOW. The shadow behind a string is the configured shadow colour
    // at its own alpha, and it used to be written verbatim -- so a string that had
    // been faded (RadarHud fades a rider label as the rider leaves proximity range)
    // got a fully-opaque shadow behind a half-visible label. Modulating by the
    // string's alpha makes the shadow follow whatever the caller did to the text, and
    // is a no-op for the opaque strings that are almost all of them (255/255 = 1).
    static constexpr unsigned long modulateAlpha(unsigned long color, unsigned long by) {
        const unsigned long a = ((color >> 24) & 0xFF) * ((by >> 24) & 0xFF) / 255;
        return (color & 0x00FFFFFF) | (a << 24);
    }

    // Flatten a semi-transparent colour ONTO an opaque one and return it fully opaque.
    // The result composites to the same pixel it would have over `under`, so a caller
    // that encodes state as alpha keeps every state looking exactly as it did -- while
    // the quad itself stops letting anything through.
    //
    // For BUTTONS. Their disabled / idle / hovered states are all alphas of one colour
    // (64, 128, 255 of the accent), which reads correctly on an opaque panel and turns
    // the control see-through on a panel the user has turned down. Blending here keeps
    // the state cue and drops the transparency; see BaseHud::addButtonQuad.
    static constexpr unsigned long flattenOnto(unsigned long color, unsigned long under) {
        const unsigned long a = (color >> 24) & 0xFF;
        if (a >= 255) return color;
        const unsigned long inv = 255 - a;
        const uint8_t r = static_cast<uint8_t>(((color & 0xFF) * a + (under & 0xFF) * inv) / 255);
        const uint8_t g = static_cast<uint8_t>((((color >> 8) & 0xFF) * a + ((under >> 8) & 0xFF) * inv) / 255);
        const uint8_t b = static_cast<uint8_t>((((color >> 16) & 0xFF) * a + ((under >> 16) & 0xFF) * inv) / 255);
        return makeColor(r, g, b, 255);
    }

    // True when a color is dark enough that light text reads better on it than
    // dark text (BT.601 luma, integer math). Used to flip a label to white over a
    // custom fill — e.g. a red or blue tracked number plate. Uses the standard YIQ
    // midpoint threshold (128): saturated/dark fills (red, blue, dark green, purple)
    // get white text, while light fills (yellow, orange, cyan, light greys) keep
    // their default dark text. Mirrored by isColorDark() in the web overlay's overlay-util.js.
    static constexpr bool isColorDark(unsigned long color) {
        uint8_t r = color & 0xFF;
        uint8_t g = (color >> 8) & 0xFF;
        uint8_t b = (color >> 16) & 0xFF;
        unsigned int luma = (299u * r + 587u * g + 114u * b) / 1000u;
        return luma < 128u;
    }

    // BT.601 luma, 0..255 -- the quantity isColorDark() thresholds, exposed so a
    // caller can ask "how far apart are these two" rather than only "is this dark".
    static constexpr unsigned int luma601(unsigned long color) {
        return (299u * (color & 0xFF) + 587u * ((color >> 8) & 0xFF)
              + 114u * ((color >> 16) & 0xFF)) / 1000u;
    }

    // Lighten a color by blending toward white
    // factor: 0.0 = original color, 1.0 = white
    static constexpr unsigned long lightenColor(unsigned long baseColor, float factor) {
        uint8_t r = baseColor & 0xFF;
        uint8_t g = (baseColor >> 8) & 0xFF;
        uint8_t b = (baseColor >> 16) & 0xFF;
        uint8_t a = (baseColor >> 24) & 0xFF;
        r = static_cast<uint8_t>(r + (255 - r) * factor);
        g = static_cast<uint8_t>(g + (255 - g) * factor);
        b = static_cast<uint8_t>(b + (255 - b) * factor);
        return makeColor(r, g, b, a);
    }

    // Blend RGB from `from` toward `to` (factor 0 = from, 1 = to), keeping
    // `from`'s alpha.
    static constexpr unsigned long mixColor(unsigned long from, unsigned long to, float factor) {
        const auto ch = [](unsigned long a, unsigned long b, int shift, float f) {
            const float x = static_cast<float>((a >> shift) & 0xFF);
            const float y = static_cast<float>((b >> shift) & 0xFF);
            return static_cast<uint8_t>(x + (y - x) * f + 0.5f);
        };
        return makeColor(ch(from, to, 0, factor), ch(from, to, 8, factor), ch(from, to, 16, factor),
                         static_cast<uint8_t>((from >> 24) & 0xFF));
    }

    // A round scale (ms) for drawing a gap: the next of these at or above `ms`.
    // The Delta Trace's plot height and the Gap Bar's Auto range both step
    // through it, so the two read alike.
    static constexpr int niceGapScaleMs(int ms) {
        constexpr int kSteps[] = { 250, 500, 1000, 2000, 5000, 10000, 30000 };
        for (int s : kSteps) if (ms <= s) return s;
        return kSteps[sizeof(kSteps) / sizeof(kSteps[0]) - 1];
    }

    // Darken a color by multiplying RGB values
    // factor: 1.0 = original color, 0.0 = black
    static constexpr unsigned long darkenColor(unsigned long baseColor, float factor) {
        uint8_t r = baseColor & 0xFF;
        uint8_t g = (baseColor >> 8) & 0xFF;
        uint8_t b = (baseColor >> 16) & 0xFF;
        uint8_t a = (baseColor >> 24) & 0xFF;
        r = static_cast<uint8_t>(r * factor);
        g = static_cast<uint8_t>(g * factor);
        b = static_cast<uint8_t>(b * factor);
        return makeColor(r, g, b, a);
    }

    // Format integer with thousands separators (e.g., 1234567 -> "1,234,567")
    // Writes into caller-provided buffer. Handles 0 and negative numbers.
    static void formatScore(int value, char* buffer, size_t bufferSize) {
        if (bufferSize == 0) return;
        char raw[32];
        snprintf(raw, sizeof(raw), "%d", value);
        const char* digits = raw;
        char* out = buffer;
        char* end = buffer + bufferSize - 1;
        if (*digits == '-') {
            if (out < end) *out++ = '-';
            digits++;
        }
        int len = static_cast<int>(strlen(digits));
        for (int i = 0; i < len && out < end; ++i) {
            if (i > 0 && (len - i) % 3 == 0) {
                if (out + 1 < end) *out++ = ',';  // Only write comma if room for comma + digit
                else break;
            }
            *out++ = digits[i];
        }
        *out = '\0';
    }

    // Format color as hex string (e.g., "0x00ff0000") - always 8 hex digits
    static std::string formatColorHex(uint32_t color) {
        std::ostringstream oss;
        oss << "0x" << std::hex << std::setw(8) << std::setfill('0') << color;
        return oss.str();
    }

    // Parse color from hex string (e.g., "0xFFFFFFFF" or "4294967295").
    // Never throws: on a malformed value returns `fallback` so a single bad INI entry
    // can't abort a whole settings load. The guard lives here rather than at each call
    // site so a future unguarded caller is safe too.
    static uint32_t parseColorHex(const std::string& value, uint32_t fallback = 0) {
        try {
            return static_cast<uint32_t>(std::stoul(value, nullptr, 0));
        } catch (...) {
            return fallback;
        }
    }

    // Parse an RGB hex colour as a SKINNER writes it -- "#ff8800", "ff8800",
    // "0xff8800" -- into the game's ABGR word. Returns false when it is not one.
    //
    // Deliberately NOT parseColorHex above, and the difference is the byte order.
    // That one reads the plugin's own saved settings, where the value is already the
    // game's ABGR and is round-tripped verbatim. This one reads a theme's ini, where
    // #rrggbb means what it means everywhere else in the world; converting at this
    // one edge is what keeps the game's backwards packing out of the file format.
    static bool parseRgbHex(const char* text, unsigned long& out) {
        if (!text) return false;
        const char* p = text;
        while (*p == ' ' || *p == '\t') ++p;
        if (*p == '#') ++p;
        else if (p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) p += 2;
        int digits = 0;
        unsigned int v = 0;
        for (; p[digits]; ++digits) {
            const char c = p[digits];
            unsigned int d;
            if (c >= '0' && c <= '9') d = static_cast<unsigned int>(c - '0');
            else if (c >= 'a' && c <= 'f') d = static_cast<unsigned int>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') d = static_cast<unsigned int>(c - 'A' + 10);
            else return false;                       // trailing junk: reject the lot
            v = (v << 4) | d;
        }
        if (digits != 6) return false;               // #rgb shorthand is not accepted
        out = makeColor(static_cast<uint8_t>((v >> 16) & 0xFF),
                        static_cast<uint8_t>((v >> 8) & 0xFF),
                        static_cast<uint8_t>(v & 0xFF));
        return true;
    }

    // Get color for a rider based on their position relative to player
    // Returns: neutralColor (ahead), warningColor (behind), with lightened/darkened variants for lap differences
    static unsigned long getRelativePositionColor(int playerPosition, int riderPosition,
                                                   int playerLaps, int riderLaps,
                                                   unsigned long neutralColor, unsigned long warningColor,
                                                   unsigned long fallbackColor) {
        if (playerPosition <= 0 || riderPosition <= 0) {
            return fallbackColor;
        }

        int lapDiff = riderLaps - playerLaps;

        if (riderPosition < playerPosition) {
            // Rider is ahead
            return (lapDiff >= 1) ? lightenColor(neutralColor, 0.5f) : neutralColor;
        } else {
            // Rider is behind
            return (lapDiff <= -1) ? darkenColor(warningColor, 0.7f) : warningColor;
        }
    }

private:
    PluginUtils() = delete;
    ~PluginUtils() = delete;
    PluginUtils(const PluginUtils&) = delete;
    PluginUtils& operator=(const PluginUtils&) = delete;
};
