// ============================================================================
// hud/settings/settings_tab_spotter.cpp
// Tab renderer for the spotter (audio race callouts + subtitle widget).
//
// The spotter is a global manager like the Director, so this tab drives
// SpotterManager::getInstance() directly and returns nullptr (no backing
// HUD). The subtitle widget's appearance rows come before the voice settings.
//
// Category checkboxes switch bits of the manager's mask (CycleControl::bits); volume and speed are data-driven stepped controls writing the
// manager's members, with a postStep that republishes to the audio worker's
// atomic copies (see SpotterManager::publishAudioSettings). Speed is a
// decimal MULTIPLIER because it drives both backends — the wav paths
// time-stretch by it (core/spotter_stretch.h), SAPI takes it mapped onto its
// coarse -10..10 rate. The TTS voice picker cycles the OS's installed SAPI
// voices in place of a trip to Windows' speech settings.
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../spotter_widget.h"
#include "../../core/settings_manager.h"
#include "../../core/hud_manager.h"
#include "../../core/spotter_manager.h"
#include "../../core/spotter_stretch.h"
#include "../../core/spotter_tts_voice.h"
#include "../../core/color_config.h"
#include "../../core/platform_caps.h"
#include "../../core/plugin_constants.h"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#if defined(MXBMRP3_TEST_BUILD)
// How many times the lists below were read (MXBMRP3_Test_SpotterListReads).
int g_spotterListReads = 0;
#endif

namespace {
// The installed pack folders, a directory scan, are read once per menu opening
// (SettingsHud::m_openSerial), not on each rebuild (the panel rebuilds on every
// hover change, twice: the measure pass, then the draw); a pack installed while
// the menu is open shows the next time it opens. The SAPI voices are the
// session list SpotterManager holds (getTtsVoices): empty until spoken audio
// is on and its worker has read them, so they are taken from it on every draw
// rather than kept per opening, or switching the spotter on with the menu open
// would leave the row empty.
//
// NOT while the panel measures its tallest tab: every opening lays out every
// tab for its height, Spotter included, and the lists change no row's height,
// so the measure gets empty ones and the scan waits until the tab is drawn.
struct SpotterLists {
    bool read = false;
    unsigned serial = 0;
    std::shared_ptr<const std::vector<std::string>> packs, voices;
};
const SpotterLists& spotterLists(unsigned openSerial, bool measuring) {
    static SpotterLists s_lists;
    if (measuring) {
        static const SpotterLists s_empty = [] {
            SpotterLists e;
            e.packs = std::make_shared<const std::vector<std::string>>();
            e.voices = e.packs;
            return e;
        }();
        return s_empty;
    }
    if (!s_lists.read || s_lists.serial != openSerial) {
        const SpotterManager& spotter = SpotterManager::getInstance();
        s_lists.packs = std::make_shared<const std::vector<std::string>>(spotter.listAvailablePacks());
        s_lists.serial = openSerial;
        s_lists.read = true;
#if defined(MXBMRP3_TEST_BUILD)
        ++g_spotterListReads;
#endif
    }
    s_lists.voices = SpotterManager::getInstance().getTtsVoices();   // a pointer copy; enumerated once per session
    return s_lists;
}
}  // namespace

// The Voice section: the audio side. A member for the pack and voice lists
// the menu caches per opening (spotterLists).
void SettingsHud::addSpotterVoiceSection(SettingsLayoutContext& ctx) {
    SpotterManager& spotter = SpotterManager::getInstance();
    const bool on = spotter.isEnabled();
    char buf[16];

    // --- Voice: the audio side. ---
    // With no sound device (the browser build has none) the four audio-only
    // rows grey, Spoken audio reading N/A, like Steam without Steam
    // (core/platform_caps.h). The pack and the language stay live: they set
    // the subtitle text too.
    const bool sound = PlatformCaps::has(PlatformCaps::Cap::Sound);
    const bool audioLive = on && sound;
    ctx.addSectionHeading(TR("Voice"));
    ctx.addToggleControl(TR("Spoken audio"),
        ctx.parent->tabToggleControl(TAB_SPOTTER, nullptr),
        sound, "spotter.enabled", sound ? nullptr : PluginConstants::Placeholders::NOT_AVAILABLE,
        ColorConfig::getInstance().getMuted());

    snprintf(buf, sizeof(buf), "%d%%", spotter.getVolume());
    {
        auto sc = SettingsHud::SteppedControl::intRange(
            spotter.volumePtr(), 5, 0, 100, nullptr);
        sc.postStep = []() { SpotterManager::getInstance().publishAudioSettings(); };
        ctx.addSteppedControl(TR("Volume"), buf, sc, nullptr, audioLive, false,
                              "spotter.volume");
    }

    // Speed as a MULTIPLIER, in 0.05 steps: it drives both backends (the wav
    // paths time-stretch, SAPI takes the mapped integer rate), so a decimal
    // here is not cosmetic — 1.15x is a real setting that SAPI's coarse
    // -10..10 scale could not express.
    snprintf(buf, sizeof(buf), "%.2fx", spotter.getSpeed());
    {
        auto sc = SettingsHud::SteppedControl::floatRange(
            spotter.speedPtr(), 0.05f, SpotterStretch::kMinSpeed,
            SpotterStretch::kMaxSpeed, nullptr);
        sc.postStep = []() { SpotterManager::getInstance().publishAudioSettings(); };
        ctx.addSteppedControl(TR("Speed"), buf, sc, nullptr, audioLive, false,
                              "spotter.speed");
    }

    // Voice pack: a folder under mxbmrp3_data/spotters. `default` is the
    // shipped one and is also the BASE every other pack layers over, so a
    // recorded pack covering half the cues still speaks the other half. Cycle
    // even while audio is off — a pack sets the subtitle text too.
    // Shown by its title, cycled and stored by its folder name -- see
    // SpotterManager::getPackDisplayName.
    const std::string& packName = spotter.getPackName();
    //
    // The list is the installed pack folders. There is no "None" entry: the
    // shipped `default` pack is the wording, so "None" would mean silence, which
    // is what the Spoken audio switch is for. The CURRENT name stays in the list
    // even when its folder is missing (at its sorted place), so picking away and
    // back never rewrites a temporarily-absent pack out of the INI.
    //
    // Both lists play the sample line after a pick: a pack is a folder name until
    // you hear it, and two voices differ in a way no label can carry.
    const SpotterLists& lists = spotterLists(ctx.parent->m_openSerial, ctx.parent->m_measuringTallest);
    auto packs = std::make_shared<std::vector<std::string>>(*lists.packs);
    if (!packName.empty() && std::find(packs->begin(), packs->end(), packName) == packs->end()) {
        packs->push_back(packName);
        std::sort(packs->begin(), packs->end());
    }
    SettingsHud::CycleControl pack;
    pack.count = static_cast<int>(packs->size());
    pack.get = [packs]() {
        const auto it = std::find(packs->begin(), packs->end(), SpotterManager::getInstance().getPackName());
        return it == packs->end() ? 0 : static_cast<int>(it - packs->begin());
    };
    pack.set = [packs](int i) { SpotterManager::getInstance().setPackName((*packs)[static_cast<size_t>(i)]); };
    pack.nameOf = [packs](int i) { return (*packs)[static_cast<size_t>(i)]; };
    pack.postStep = []() { SpotterManager::getInstance().previewVoice(); };
    ctx.addCycleControl(TR("Voice pack"), spotter.getPackDisplayName().c_str(), pack,
        nullptr, true, packName == "default", "spotter.pack");

    // Language: follow the menus, or stay on the shipped English lines. Two
    // entries, since the plugin holds one translation at a time. Off under a
    // selected voice pack, which speaks its own (English) words either way,
    // and live while audio is off: it sets the subtitle text too.
    SettingsHud::CycleControl language;
    language.count = 2;
    language.get = []() { return SpotterManager::getInstance().isSpeakEnglish() ? 1 : 0; };
    language.set = [](int i) { SpotterManager::getInstance().setSpeakEnglish(i == 1); };
    language.nameOf = [](int i) { return std::string(i == 1 ? TR("English") : TR("Same as menus")); };
    language.postStep = []() { SpotterManager::getInstance().previewVoice(); };
    ctx.addCycleControl(TR("Language"), spotter.isSpeakEnglish() ? TR("English") : TR("Same as menus"),
        language, nullptr, packName == "default", !spotter.isSpeakEnglish(), "spotter.language");

    // TTS voice: which Windows voice speaks the text-to-speech cues. Enabled
    // whenever spoken audio is — NOT only on the default (TTS) pack: a pack
    // that doesn't cover a cue falls back down the ladder to TTS, so the
    // voice is audible with a pack selected too. The list is empty where
    // SAPI isn't (every Wine prefix), which "System default" reads correctly.
    const std::string& ttsVoice = spotter.getTtsVoice();
    // Shortened for the row, not for the setting — see displayName().
    const std::string ttsShown = ttsVoice.empty()
        ? std::string(TR("System default"))
        : SpotterTtsVoice::displayName(ttsVoice);
    // [System default] + the installed voices. A stored voice that is no longer
    // installed reads as System default (the setting is kept: resolve()).
    const std::shared_ptr<const std::vector<std::string>> voices = lists.voices;
    SettingsHud::CycleControl voice;
    voice.count = static_cast<int>(voices->size()) + 1;
    voice.get = [voices]() {
        const std::string& cur = SpotterManager::getInstance().getTtsVoice();
        for (size_t i = 0; i < voices->size(); ++i) {
            if ((*voices)[i] == cur) return static_cast<int>(i) + 1;
        }
        return 0;
    };
    voice.set = [voices](int i) {
        SpotterManager::getInstance().setTtsVoice(i <= 0 ? std::string() : (*voices)[static_cast<size_t>(i) - 1]);
    };
    voice.nameOf = [voices](int i) {
        return i <= 0 ? std::string(TR("System default")) : SpotterTtsVoice::displayName((*voices)[static_cast<size_t>(i) - 1]);
    };
    voice.postStep = []() { SpotterManager::getInstance().previewVoice(/*ttsOnly=*/true); };
    // Not while the list is still with the worker: the dropdown would list only
    // "System default", and picking it would store that over the saved choice.
    ctx.addCycleControl(TR("TTS voice"), ttsShown.c_str(), voice,
        nullptr, audioLive && !spotter.isTtsVoiceListPending(), ttsVoice.empty(), "spotter.tts_voice");
}

namespace {

void addSpotterCallouts(SettingsLayoutContext& ctx, SpotterManager& spotter, SpotterWidget& widget) {
    // --- Callouts: which cue categories are announced (audio AND subtitle —
    // the gate sits before composition, so a muted category is truly silent,
    // whatever the pack says; nobody has to edit an ini to quieten a group).
    //
    // The ORDER here is the order of the headings in the shipped pack, so the
    // file reads as the same groups these switches name. Reorder one and
    // reorder the other. The mapping itself is checked:
    // test_spotter_pack_census.cpp asserts every cue sits under the heading
    // for the category that actually mutes it. ---
    ctx.addSectionHeading(TR("Callouts"));
    struct { const char* label; SpotterPhrase::Category cat; const char* tip; } kRows[] = {
        { N_("General"),   SpotterPhrase::Category::General,   "spotter.cat_general" },
        { N_("Timing"),    SpotterPhrase::Category::Timing,    "spotter.cat_timing" },
        { N_("Opponents"), SpotterPhrase::Category::Opponents, "spotter.cat_opponents" },
        { N_("Proximity"), SpotterPhrase::Category::Proximity, "spotter.cat_proximity" },
        { N_("Hazards"),   SpotterPhrase::Category::Hazard,    "spotter.cat_hazard" },
        // The two for-fun switches, last (Tricks ships off); each only where
        // its game has the feature behind it.
#if GAME_HAS_FMX
        { N_("Tricks"),    SpotterPhrase::Category::Tricks,    "spotter.cat_tricks" },
#endif
#if GAME_HAS_ACHIEVEMENTS
        { N_("Achievements"), SpotterPhrase::Category::Achievements, "spotter.cat_achievements" },
#endif
    };
    ctx.beginToggles(static_cast<int>(sizeof(kRows) / sizeof(kRows[0])));
    for (const auto& row : kRows) {
        const uint32_t bit = 1u << static_cast<unsigned>(row.cat);
        ctx.addToggleControl(I18n::tr(row.label),
            SettingsHud::CycleControl::bits(spotter.categoryMaskPtr(), bit, &widget), true, row.tip);
    }

    ctx.endColumns();
}

void addSpotterProximity(SettingsLayoutContext& ctx, SpotterManager& spotter) {
    const bool on = spotter.isEnabled();
    char buf[16];

    // --- Proximity: how close a rider has to be before the PROXIMITY
    // category's cues fire at all — the distances behind the switch of the
    // same name directly above. Its own section because these are the only
    // rows that tune WHEN a cue happens rather than what is said or how it
    // sounds.
    //
    // Live whenever either output is on: the gate runs before composition, so
    // it decides the subtitles as much as the audio.
    //
    // The four rows are a BOX around you. Three give its length — how far
    // back a rider is called at all, and how much overlap counts as alongside
    // in each direction — and the fourth its width. They do overlap by
    // design: a rider inside both the behind distance and the alongside
    // window gets the alongside call, because the detector ranks a rival
    // beside you above one merely behind you.
    //
    // Their release thresholds ([Spotter] behind_clear_m / alongside_clear_m)
    // and the repeat cooldowns stay INI-only: those exist to stop chatter,
    // and a rider who wants a quieter spotter is served by moving a trigger,
    // not a release.
    ctx.addSectionHeading(TR("Proximity"));
    const bool proxLive = on || spotter.isSubtitlesEnabled();
    ctx.beginColumns(2, 4);

    snprintf(buf, sizeof(buf), "%.0fm", spotter.hazardConfig().behindOnMeters);
    {
        auto sc = SettingsHud::SteppedControl::floatRange(
            spotter.behindOnMetersPtr(), 1.0f, 2.0f, 60.0f, nullptr);
        // Re-enter the setter: it owns the "release must stay above trigger"
        // contract, and a raw write past behind_clear_m would invert the
        // hysteresis band and turn behind/clear into a chatter machine.
        sc.postStep = []() {
            SpotterManager& s = SpotterManager::getInstance();
            s.setBehindOnMeters(s.hazardConfig().behindOnMeters);
        };
        ctx.addSteppedControl(TR("Behind distance"), buf, sc, nullptr,
                              proxLive, false, "spotter.behind_on_m");
    }

    // The alongside window is two rows because it is asymmetric: it reaches
    // well BACK into the blind spot and only a little FORWARD, since a rider
    // up the road is one you are already looking at. Front at 0 calls nobody
    // you could see by turning your head.
    snprintf(buf, sizeof(buf), "%.0fm",
             spotter.hazardConfig().alongsideOnMeters);
    {
        auto sc = SettingsHud::SteppedControl::floatRange(
            spotter.alongsideOnMetersPtr(), 1.0f, 1.0f, 20.0f, nullptr);
        sc.postStep = []() {
            SpotterManager& s = SpotterManager::getInstance();
            s.setAlongsideOnMeters(s.hazardConfig().alongsideOnMeters);
        };
        ctx.addSteppedControl(TR("Alongside back"), buf, sc, nullptr,
                              proxLive, false, "spotter.alongside_on_m");
    }

    snprintf(buf, sizeof(buf), "%.0fm",
             spotter.hazardConfig().alongsideAheadMeters);
    {
        auto sc = SettingsHud::SteppedControl::floatRange(
            spotter.alongsideAheadMetersPtr(), 1.0f, 0.0f, 20.0f, nullptr);
        ctx.addSteppedControl(TR("Alongside front"), buf, sc, nullptr,
                              proxLive, false, "spotter.alongside_ahead_m");
    }

    // How far ACROSS the track a rider can be and still be called. The Radar
    // HUD's "Alert distance" is the same idea: the radar filters on
    // straight-line distance, so a rider on the far side of a wide straight
    // is nowhere near, and without this width the proximity calls, measured
    // along the racing line only, would announce them anyway.
    // Same units, same kind of control — this one is the WIDTH of the gate,
    // where the three above are its length.
    snprintf(buf, sizeof(buf), "%.0fm", spotter.hazardConfig().lateralMeters);
    {
        auto sc = SettingsHud::SteppedControl::floatRange(
            spotter.lateralMetersPtr(), 1.0f, 3.0f, 60.0f, nullptr);
        ctx.addSteppedControl(TR("Width"), buf, sc, nullptr, proxLive, false,
                              "spotter.lateral_m");
    }
    ctx.endColumns();
}

}  // namespace

BaseHud* SettingsHud::renderTabSpotter(SettingsLayoutContext& ctx) {
    ctx.addTabTooltip("spotter");

    SpotterManager& spotter = SpotterManager::getInstance();
    SpotterWidget& widget = HudManager::getInstance().getSpotterWidget();

    // --- What "Beta" means here, in the reader's terms. -------------------
    //
    // FIRST, before any control, because it is what the rest of the tab should be
    // read through. The tab's sidebar entry carries the same badge (see
    // TabDescriptor::badge).
    //
    // Written for a player, not a developer: no versions, no file formats, no
    // roadmap. It says the three things that stop a reasonable person filing the
    // same disappointment three different ways -- the wording is not settled,
    // their opinion is how it settles, and the robot voice is not the only option.
    // Anything more belongs in the docs, which the heading points at rather than
    // reproducing.
    //
    // addTextRow, NOT addNote. A note is a muted 0.9x aside that belongs to the
    // control above it, and it opens with half a row of air on top of the heading's
    // full one -- on screen that reads as a gap where nothing goes, and as body text
    // shrunk for no reason the reader can see. This paragraph is not an aside about a
    // control; it is what the tab says before it asks anything, so it is ordinary
    // text at ordinary size, one row under its heading like every other row.
    //
    // Lines do not wrap: each is its own row, broken by hand inside the content
    // column's budget (settingsContentAreaChars - settingsLabelColumn, one narrower
    // with a themed card -- so 58 at the shipped 61). Each line is written to that
    // length, not trimmed to one.
    //
    // THREE LINES, and the ceiling is real rather than taste: every tab shares one
    // panel height, set by the tallest, and the panel does not scroll.
    // settings_render_test measures the tab against one screen.
    //
    // WHAT IT SAYS. It leads with what this release IS -- a demonstration of what the
    // spotter can do -- because that is what sets the right expectation for a first
    // hearing. Someone who knows they are hearing a sketch judges it as a sketch. The
    // tuning is then stated as intent ("its behavior will change based on your
    // feedback") rather than as a request for opinions: a player reading a tab called
    // Beta already expects change, and a request reads as work being handed to them
    // before they have heard the thing.
    //
    // US spelling ("behavior") because the user-facing strings and the README use it
    // throughout; the code comments are the only place British spelling survives.
    //
    // ONE SENTENCE PER ROW, not lines packed to the margin: a sentence broken
    // mid-clause makes the eye carry a fragment across the break on every line, which
    // reads worse than a ragged right. So each row is a whole sentence short enough
    // to fit, and the wording is cut to make that possible rather than the break
    // moved.
    //
    // WARNING-COLOURED, the same slot the sidebar's "Beta" tag draws in. Secondary is
    // the colour of every other line of prose in the panel, so in it three rows of
    // "this is provisional" would read exactly like three rows of ordinary help text,
    // with nothing connecting them to the tag. One slot for the whole idea, so the
    // tag and the paragraph it expands read as the same statement.
    //
    // The heading carries NO hint: a hint is appended to the heading string
    // (addSectionHeading), which a four-letter heading does not need.
    ctx.addSectionHeading(TR("Beta"));
    ctx.addTextRow(TR("This is a demonstration, not a finished spotter."),
                   ColorConfig::getInstance().getWarning());
    ctx.addTextRow(TR("Its behavior will change based on your feedback."),
                   ColorConfig::getInstance().getWarning());
    ctx.addTextRow(TR("Recorded voice packs can replace Windows speech."),
                   ColorConfig::getInstance().getWarning());

    // Presets: My spotter, shipped and imported ones (settings_tab_share.cpp).
    addPartPresetRow(ctx, static_cast<int>(SettingsManager::SharePart::SPOTTER), 0, TR("Presets"));

    // --- Subtitles: the on-screen text widget (also the testing surface). ---
    ctx.addSectionHeading(TR("Subtitles"));
    ctx.addToggleControl(TR("Subtitles"),
        SettingsHud::CycleControl::onOff(&spotter, &SpotterManager::isSubtitlesEnabled,
            &SpotterManager::setSubtitlesEnabled, &widget),
        true, "spotter.subtitles");
    ctx.beginColumns(2, 2);   // side by side (beginColumns)
    ctx.addOpacityControl(&widget, spotter.isSubtitlesEnabled());
    ctx.addScaleControl(&widget, spotter.isSubtitlesEnabled());

    ctx.endColumns();

    addSpotterVoiceSection(ctx);
    addSpotterCallouts(ctx, spotter, widget);
    addSpotterProximity(ctx, spotter);

    return nullptr;  // No specific HUD for this tab
}
