// ============================================================================
// tests/unit/test_spotter_tts_voice.cpp
// Pins the in-game TTS voice picker's pure half (core/spotter_tts_voice.h).
//
// PLAIN TEXT IS THE FIRST THING THIS FILE PINS. Every spoken cue goes to
// SAPI as plain text (SPF_IS_NOT_XML), exactly as the pack wrote it. In
// 1.34.1 and earlier it went with SPF_IS_XML and every phrase was
// entity-escaped to survive that. Wine/Proton's SAPI rejects plain text in
// XML mode with 0x80045003, so on Linux the spotter was silent behind a
// correct subtitle (public issue #29: the reporter byte-patched the flag in
// the .dlo and it spoke). The escaping had already cost once on Windows too:
// SAPI read &apos; as a word break, so "you're" came out "you-reh". Nothing
// needs XML (no pack uses markup, voice selection is SetVoice), so the flag
// check below fails if XML mode comes back, and this header is the reason
// not to.
//
// NOTE ON WHAT IS NOT HERE. There used to be a wrap() building
// `<voice required="Name=...">` around the text, and it never worked: the
// name that markup matches is the token's Attributes\Name, not the display
// name shown in the picker, and `required` drops the text SILENTLY on a
// mismatch. Selection is ISpObjectToken + SetVoice now, which has no string
// matching to get wrong and so nothing here to pin. The bug is worth knowing
// because its signature is deceptive: correct subtitle, S_OK from Speak(),
// no sound, and only for non-default voices.
//
// The rest pins the selection rules: stored-by-NAME resolution against the
// live list (a voice list differs per machine, so an index would mean a
// different voice on another PC), and cycling that treats "system default"
// as a real, reachable entry rather than an absence.
// ============================================================================
#include "doctest.h"

#include "core/spotter_tts_voice.h"

#include <string>
#include <vector>

using namespace SpotterTtsVoice;

TEST_CASE("speak flags: async plain text, never XML") {
    CHECK((kSpeakFlags & kSapiAsync) != 0);
    // Explicitly NOT XML, rather than SAPI's default sniffing: a pack phrase
    // that happens to start with "<" must still be spoken as text.
    CHECK((kSpeakFlags & kSapiIsNotXml) != 0);
    CHECK((kSpeakFlags & kSapiIsXml) == 0);
    CHECK(kSpeakFlags == (kSapiAsync | kSapiIsNotXml));
}

TEST_CASE("resolve: stored by name, degrading to the default when absent") {
    const std::vector<std::string> installed = { "Microsoft David Desktop",
                                                 "Microsoft Zira Desktop" };
    CHECK(resolve(installed, "Microsoft Zira Desktop") ==
          "Microsoft Zira Desktop");
    // Not installed on THIS machine: the system default, and the caller
    // keeps the stored name (the setting is not rewritten) so reinstalling
    // the voice restores the choice.
    CHECK(resolve(installed, "Microsoft Hazel Desktop") == "");
    // Exact matching: SAPI's own name lookup is exact, so a near-miss is a
    // different voice rather than this one.
    CHECK(resolve(installed, "microsoft zira desktop") == "");
    CHECK(resolve(installed, "") == "");
    CHECK(resolve({}, "Microsoft David Desktop") == "");
}

TEST_CASE("cycle: the system default is a reachable entry, both directions") {
    const std::vector<std::string> installed = { "David", "Zira" };

    // Forward from the default walks the list, then wraps back to default.
    CHECK(cycle(installed, "", true) == "David");
    CHECK(cycle(installed, "David", true) == "Zira");
    CHECK(cycle(installed, "Zira", true) == "");

    // Backward is the mirror.
    CHECK(cycle(installed, "", false) == "Zira");
    CHECK(cycle(installed, "Zira", false) == "David");
    CHECK(cycle(installed, "David", false) == "");

    // A stored voice that is no longer installed cycles from the default
    // rather than getting stuck or vanishing.
    CHECK(cycle(installed, "Hazel", true) == "David");

    // No voices at all (every Wine prefix): the default is the only stop,
    // in both directions — never an out-of-range pick.
    CHECK(cycle({}, "", true) == "");
    CHECK(cycle({}, "", false) == "");
    CHECK(cycle({}, "David", true) == "");
}

// Windows keeps voices in TWO registry hives and SAPI only reads one of them:
// `Speech\Voices\Tokens` (the classic "Desktop" voices) and
// `Speech_OneCore\Voices\Tokens` (the newer engines, and every voice a player
// adds through Settings > Time & Language > Speech — those install THERE and
// nowhere else). Enumerating only the first is why a voice installed in
// Windows never showed up in the picker.

// Every Windows voice is named "Microsoft <who> - English (<place>)", longer
// than the settings row's value field, so drawn whole they all lead with the
// same "Microsoft" (at the field's old ten characters every one of them read
// "Microso...", telling a player nothing about what they had just selected).
TEST_CASE("displayName: keeps the part that differs") {
    CHECK(displayName("Microsoft David Desktop - English (United States)") ==
          "David Desktop - English");
    CHECK(displayName("Microsoft Hazel - English (United Kingdom)") ==
          "Hazel - English");
    // A third-party engine's voice, which has neither the locale suffix nor
    // anything else to trim.
    CHECK(displayName("Microsoft Ryan") == "Ryan");
    // Not a Microsoft voice: left alone but for the locale.
    CHECK(displayName("Acme Narrator - English (Australia)") ==
          "Acme Narrator - English");
    CHECK(displayName("Custom") == "Custom");
    // Never empty, whatever it is handed — an empty row would read as "System
    // default", which is a different setting.
    CHECK(displayName("Microsoft ") == "Microsoft ");
    CHECK(displayName("Microsoft (United States)") == "Microsoft (United States)");
    CHECK(displayName("") == "");
}

// The purge-drain verdict, and the crash it pins. Three shipped dumps carry
// the SAME faulting instruction — a string scan in espeak-ng.dll+0x74ed8
// dereferencing a wild pointer — from users cycling TTS voices in the
// settings menu (v1.27-era, then twice in v1.29.1.381 despite the SEH guards
// and a one-slice drain). The engine faults when the plugin calls back into
// it — SetVoice, Release, or a new utterance — while a purged utterance is
// still unwinding: espeak-ng keeps GLOBAL synth state, so touching it
// mid-teardown is a use-after-free inside the engine. The one-slice drain
// IGNORED WaitUntilDone's return, so past 250ms the worker proceeded into
// exactly that state. The rule drainVerdict holds: nothing touches the voice
// object again until a wait CONFIRMS idle (S_OK); a drain that runs out of
// slices, or whose wait fails, wedges — and the worker abandons the object
// rather than making one more call into it.
TEST_CASE("drainVerdict: only a confirmed S_OK ends the drain as idle") {
    constexpr long kSOk = 0, kSFalse = 1, kEFail = -2147467259; // 0x80004005
    // Confirmed idle, whenever it comes — first slice or last.
    CHECK(drainVerdict(kSOk, 1, 10) == DrainVerdict::Idle);
    CHECK(drainVerdict(kSOk, 10, 10) == DrainVerdict::Idle);
    // Timeout below the cap keeps draining; it never proceeds early.
    CHECK(drainVerdict(kSFalse, 1, 10) == DrainVerdict::Again);
    CHECK(drainVerdict(kSFalse, 9, 10) == DrainVerdict::Again);
    // The cap is a wedge, not a shrug: slices exhausted without S_OK means
    // hands off the object, never "proceed anyway" — proceeding anyway IS
    // the crash.
    CHECK(drainVerdict(kSFalse, 10, 10) == DrainVerdict::Wedged);
    CHECK(drainVerdict(kSFalse, 11, 10) == DrainVerdict::Wedged);
    // A FAILING wait is no confirmation of anything: don't trust the object.
    CHECK(drainVerdict(kEFail, 1, 10) == DrainVerdict::Wedged);
    // The shutdown cap is tighter (boundedness is the point of the async
    // speak loop); the verdict shape is identical.
    CHECK(drainVerdict(kSFalse, 1, 2) == DrainVerdict::Again);
    CHECK(drainVerdict(kSFalse, 2, 2) == DrainVerdict::Wedged);
}

TEST_CASE("forLanguage: a translated spotter finds a voice for its language") {
    const std::vector<std::string> names = { "Microsoft David Desktop", "Microsoft Bengt",
                                             "Microsoft Hedvig", "Microsoft Maria" };
    const std::vector<std::string> locales = { "en-US", "sv-SE", "sv-FI", "pt-BR" };
    // A pack folder is a bare language: the first voice that speaks it.
    CHECK(forLanguage(names, locales, "sv") == "Microsoft Bengt");
    // A regional folder prefers its own region, else the language.
    CHECK(forLanguage(names, locales, "sv-FI") == "Microsoft Hedvig");
    CHECK(forLanguage(names, locales, "pt_PT") == "Microsoft Maria");
    CHECK(forLanguage(names, locales, "SV") == "Microsoft Bengt");
    // None installed, a voice with no known locale, or English: no pick.
    CHECK(forLanguage(names, locales, "de") == "");
    CHECK(forLanguage({ "Odd Voice" }, { "" }, "sv") == "");
    CHECK(forLanguage(names, locales, "") == "");
}

TEST_CASE("defaultLanguage: which language the System default voice is matched to") {
    // A translated spotter: its own language, whatever the switch says.
    CHECK(defaultLanguage("sv", false, "sv") == "sv");
    // Kept on English under Swedish menus: an English voice, so the English
    // lines are not read by Windows' Swedish default.
    CHECK(defaultLanguage("", true, "sv") == "en");
    // English menus, or menus whose language has no spotter lines and no
    // switch: Windows' default voice, as before the switch existed.
    CHECK(defaultLanguage("", true, "") == "");
    CHECK(defaultLanguage("", false, "sv") == "");
    CHECK(defaultLanguage("", false, "") == "");
    // The pick itself, end to end.
    const std::vector<std::string> names = { "Microsoft Bengt", "Microsoft David Desktop" };
    const std::vector<std::string> locales = { "sv-SE", "en-US" };
    CHECK(forLanguage(names, locales, defaultLanguage("", true, "sv")) == "Microsoft David Desktop");
}
