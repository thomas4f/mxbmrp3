// ============================================================================
// hud/settings/settings_tab_map.cpp
// Tab renderer for Map HUD settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../map_hud.h"
#include "../hud_defaults.h"
#include "../../core/asset_manager.h"
#include "../../core/hud_manager.h"
#include <cmath>

// Static member function of SettingsHud - inherits friend access to MapHud
BaseHud* SettingsHud::renderTabMap(SettingsLayoutContext& ctx) {
    MapHud* hud = ctx.parent->getMapHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("map");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);
    // === LAYOUT SECTION ===
    ctx.addSectionHeading(TR("Layout"));
    // The dials first, the switches under them: Mode greys Range, Tilt and three of
    // the switches, so it leads, and each column reads from a dial to the switches
    // that ride it (Range over Adaptive range; Tilt over Relief and Shaded sides).
    ctx.beginColumns(2, 3);   // side by side (beginColumns)
    // Mode: the whole track (Overview), or a window that follows the rider. Range
    // is the window's size, so it is greyed at Overview (the stored distance is
    // kept for when Follow comes back) rather than sharing one slider with it.
    SettingsHud::CycleControl area;
    area.count = 2;
    area.get = [hud]() { return hud->getZoomEnabled() ? 1 : 0; };
    area.set = [hud](int v) { hud->setZoomEnabled(v == 1); };
    area.dirtyHud = hud;
    area.nameOf = [](int i) { return std::string(i == 1 ? TR("Follow") : TR("Overview")); };
    ctx.addCycleControl(TR("Mode"), hud->getZoomEnabled() ? TR("Follow") : TR("Overview"), area,
        hud, true, false, "map.mode");

    char rangeValue[16];
    snprintf(rangeValue, sizeof(rangeValue), "%.0fm", hud->getZoomDistance());
    ctx.addSteppedControl(TR("Range"), rangeValue, SettingsHud::SteppedControl::accessor(
            [hud]() { return hud->getZoomDistance(); },
            [hud](float v) { hud->setZoomDistance(v); },
            10.0f, MapHud::MIN_ZOOM_DISTANCE, MapHud::MAX_ZOOM_DISTANCE, hud),
        hud, hud->getZoomEnabled(), false, "map.range");

    // Tilt: Off (flat), or how far the map is laid on the ground, seen from
    // above and behind. Zoomed only: the whole track tilted adds little over the
    // flat map, so at Overview it is greyed out (the stored tilt is kept for when
    // zoom comes back).
    char tiltValue[16];
    if (hud->getTilt() == 0) snprintf(tiltValue, sizeof(tiltValue), "%s", TR("Off"));
    else snprintf(tiltValue, sizeof(tiltValue), "%d\xB0", hud->getTilt());
    ctx.addSteppedControl(TR("Tilt"), tiltValue,
        SettingsHud::SteppedControl::intRange(&hud->m_tiltDeg, MapHud::TILT_STEP_DEG, 0, MapHud::MAX_TILT_DEG, hud),
        hud, hud->getZoomEnabled(), false, "map.tilt");

    ctx.endColumns();

    ctx.beginToggles(4);
    // Adaptive range: Follow's window grows with speed (Range at a standstill,
    // twice it flat out). Greyed at Overview like Range.
    ctx.addToggleControl(TR("Adaptive range"),
        SettingsHud::CycleControl::onOff(hud, &MapHud::getAdaptiveRange, &MapHud::setAdaptiveRange, hud),
        hud->getZoomEnabled(), "map.range_adaptive");

    // Rotation toggle
    ctx.addToggleControl(TR("Rotate map"),
        SettingsHud::CycleControl::onOff(hud, &MapHud::getRotateToPlayer, &MapHud::setRotateToPlayer, hud),
        true, "map.rotation");

    // Relief: the tilted map follows the track's height. It draws only where the
    // tilt does, so it greys with it (Overview, or Tilt Off).
    const bool tilted = hud->getZoomEnabled() && hud->getTilt() != 0;
    ctx.addToggleControl(TR("Relief"),
        SettingsHud::CycleControl::onOff(hud, &MapHud::getRelief, &MapHud::setRelief, hud),
        tilted, "map.relief");

    // Shaded sides: walls under Relief's track. Extra quads the game's renderer
    // is paid for one by one, so only with Direct GL drawing (greyed otherwise;
    // the stored choice is kept for when it does).
    ctx.addToggleControl(TR("Shaded sides"),
        SettingsHud::CycleControl::onOff(hud, &MapHud::getReliefSides, &MapHud::setReliefSides, hud),
        tilted && hud->getRelief() && HudManager::getInstance().surfaceStacks(false), "map.relief_sides");
    ctx.endColumns();

    // === TRACK SECTION ===
    // Order: the ribbon itself first (width, then the tessellation pair that
    // shapes it), decorations after (outline rim, markers).
    ctx.addSectionHeading(TR("Track"));
    // The switches first, then the sliders side by side; the Trace rows, whose
    // values are longer, take full rows under them with their fields in one column.
    ctx.beginToggles(4);

    // Adaptive detail — normalize density in screen space across tracks/zoom
    ctx.addToggleControl(TR("Adaptive detail"),
        SettingsHud::CycleControl::onOff(hud, &MapHud::getAdaptiveDetail, &MapHud::setAdaptiveDetail, hud),
        true, "map.detail_adaptive");

    // Track markers toggle (S/F, sector markers, segment lines)
    ctx.addToggleControl(TR("Track markers"),
        SettingsHud::CycleControl::onOff(hud, &MapHud::getShowTrackMarkers, &MapHud::setShowTrackMarkers, hud),
        true, "map.markers");

    // Height color: the fill shades from the track's colour to light grey as the
    // track climbs.
    ctx.addToggleControl(TR("Height color"),
        SettingsHud::CycleControl::onOff(hud, &MapHud::getHeightColor, &MapHud::setHeightColor, hud),
        true, "map.height_color");

    // Crash marks: an X where the followed rider went down this session
    // (map_hud_crash.cpp); their size is INI-only (crashMarkSize).
    ctx.addToggleControl(TR("Crash marks"),
        SettingsHud::CycleControl::onOff(hud, &MapHud::getShowCrashMarks, &MapHud::setShowCrashMarks, hud),
        true, "map.crash_marks");
    ctx.endColumns();

    ctx.beginColumns(2, 3);
    // Track line width scale: 1% steps over [50%, 300%]
    char trackWidthValue[16];
    snprintf(trackWidthValue, sizeof(trackWidthValue), "%.0f%%", hud->getTrackWidthScale() * 100.0f);
    ctx.addSteppedControl(TR("Track width"), trackWidthValue,
        SettingsHud::SteppedControl::floatRange(&hud->m_fTrackWidthScale, 0.01f,
            MapHud::MIN_TRACK_WIDTH_SCALE, MapHud::MAX_TRACK_WIDTH_SCALE, hud),
        hud, true, false, "map.track_width");

    // Detail scale (20-200%) — ribbon quad density, the map's CPU/GPU budget dial.
    // 1% steps, as Track width / Marker scale.
    char detailValue[16];
    snprintf(detailValue, sizeof(detailValue), "%.0f%%", hud->getDetailScale() * 100.0f);
    ctx.addSteppedControl(TR("Detail"), detailValue,
        SettingsHud::SteppedControl::floatRange(&hud->m_fDetailScale, 0.01f,
            MapHud::MIN_DETAIL_SCALE, MapHud::MAX_DETAIL_SCALE, hud),
        hud, true, false, "map.detail");

    // Outline width (Off = no outline, or rim width as a percentage)
    char outlineValue[16];
    if (hud->getShowOutline()) {
        snprintf(outlineValue, sizeof(outlineValue), "%.0f%%", hud->getOutlineWidthScale() * 100.0f);
    } else {
        snprintf(outlineValue, sizeof(outlineValue), "%s", TR("Off"));
    }
    // Off sits one 1% step below the minimum width, at the slider's left end.
    constexpr float kOutlineOff = MapHud::MIN_OUTLINE_WIDTH_SCALE - 0.01f;
    ctx.addSteppedControl(TR("Track outline"), outlineValue, SettingsHud::SteppedControl::accessor(
            [hud]() { return hud->getShowOutline() ? hud->getOutlineWidthScale() : kOutlineOff; },
            [hud](float v) {
                const bool on = v >= MapHud::MIN_OUTLINE_WIDTH_SCALE - 0.001f;
                hud->setShowOutline(on);
                if (on) hud->setOutlineWidthScale(v);
            },
            0.01f, kOutlineOff, MapHud::MAX_OUTLINE_WIDTH_SCALE, hud),
        hud, true, !hud->getShowOutline(), "map.outline");

    ctx.endColumns();

    // === TRACE & GHOST SECTION ===
    // The two things that ride the Gap reference, gathered over it.
    ctx.addSectionHeading(TR("Trace & Ghost"));
    // Trace: lines of where riders rode this session (map_hud_trace.cpp). Player is
    // the rider the map follows, as Standings' "Player" reference.
    static const char* const kTraceModes[] = { N_("Off"), N_("Player"), N_("Tracked"), N_("Player + Tracked") };
    static_assert(sizeof(kTraceModes) / sizeof(kTraceModes[0]) ==
                  static_cast<size_t>(MapHud::TraceMode::COUNT), "one name per trace mode");
    SettingsHud::CycleControl traceCycle;
    traceCycle.count = static_cast<int>(MapHud::TraceMode::COUNT);
    traceCycle.get = [hud]() { return static_cast<int>(hud->getTraceMode()); };
    traceCycle.set = [hud](int i) { hud->setTraceMode(static_cast<MapHud::TraceMode>(i)); };
    traceCycle.nameOf = [](int i) { return std::string(I18n::tr(kTraceModes[i])); };
    traceCycle.dirtyHud = hud;
    ctx.setRowLabelChars(16);
    const bool traceOn = hud->getTraceMode() != MapHud::TraceMode::OFF;
    ctx.addCycleControl(TR("Trace"), I18n::tr(kTraceModes[static_cast<int>(hud->getTraceMode())]), traceCycle,
        hud, true, !traceOn, "map.trace");

    // Trace color: what the lines show (hud/trace_colour.h); Lap delta compares
    // against the Gap reference below, which the Ghost rides too.
    static const char* const kTraceColours[] = { N_("Rider color"), N_("Speed"), N_("Lap delta") };
    static_assert(sizeof(kTraceColours) / sizeof(kTraceColours[0]) ==
                  static_cast<size_t>(MapHud::TraceColour::COUNT), "one name per trace colour");
    SettingsHud::CycleControl colourCycle;
    colourCycle.count = static_cast<int>(MapHud::TraceColour::COUNT);
    colourCycle.get = [hud]() { return static_cast<int>(hud->getTraceColour()); };
    colourCycle.set = [hud](int i) { hud->setTraceColour(static_cast<MapHud::TraceColour>(i)); };
    colourCycle.nameOf = [](int i) { return std::string(I18n::tr(kTraceColours[i])); };
    colourCycle.dirtyHud = hud;
    ctx.addCycleControl(TR("Trace color"), I18n::tr(kTraceColours[static_cast<int>(hud->getTraceColour())]),
        colourCycle, hud, traceOn, false, "map.trace_color");
    // Laps: all of them, the latest two (the one in progress and the one before),
    // or each rider's best (map_hud_trace.cpp, LAPS).
    static const char* const kTraceLaps[] = { N_("All"), N_("Latest"), N_("Best") };
    static_assert(sizeof(kTraceLaps) / sizeof(kTraceLaps[0]) ==
                  static_cast<size_t>(MapHud::TraceLaps::COUNT), "one name per laps choice");
    SettingsHud::CycleControl lapsCycle;
    lapsCycle.count = static_cast<int>(MapHud::TraceLaps::COUNT);
    lapsCycle.get = [hud]() { return static_cast<int>(hud->getTraceLaps()); };
    lapsCycle.set = [hud](int i) { hud->setTraceLaps(static_cast<MapHud::TraceLaps>(i)); };
    lapsCycle.nameOf = [](int i) { return std::string(I18n::tr(kTraceLaps[i])); };
    lapsCycle.dirtyHud = hud;
    ctx.addCycleControl(TR("Laps"), I18n::tr(kTraceLaps[static_cast<int>(hud->getTraceLaps())]),
        lapsCycle, hud, traceOn, false, "map.trace_laps");
    // Ghost: the reference lap as an icon on the track (MapHud::renderGhost).
    ctx.setRowLabelChars(0);
    ctx.beginToggles(1);
    ctx.addToggleControl(TR("Ghost"),
        SettingsHud::CycleControl::onOff(hud, &MapHud::getShowGhost, &MapHud::setShowGhost, hud),
        true, "map.ghost");
    ctx.endColumns();
    ctx.setRowLabelChars(16);
    // Gap reference: greyed while neither the Ghost nor a Lap delta trace uses it.
    ctx.addReferenceControl(TR("Gap reference"), &hud->m_referenceDefault, &hud->m_reference, hud,
        "map.reference", nullptr, hud->referenceInUse());
    ctx.setRowLabelChars(0);

    // === RIDER MARKERS SECTION ===
    ctx.addSectionHeading(TR("Rider Markers"));
    // The icon's name takes a full row; the three short ones sit side by side
    // under it, all with their fields in one column.
    constexpr int MARKER_LABEL_CHARS = 14;
    ctx.setRowLabelChars(MARKER_LABEL_CHARS);
    // Rider shape control (0=OFF, 1-N=shapes)
    int mapShapeIndex = hud->getRiderShape();
    bool shapeIsOff = (mapShapeIndex == 0);
    std::string shapeStr = getShapeDisplayName(mapShapeIndex);
    ctx.addCycleControl(TR("Marker icon"), shapeStr.c_str(),
        iconCycle([hud]() { return hud->getRiderShape(); }, [hud](int v) { hud->setRiderShape(v); }, hud),
        hud, true, shapeIsOff, "map.rider_shape");

    ctx.setRowLabelChars(0);
    ctx.beginColumns(2, 3, MARKER_LABEL_CHARS);


    // Rider color mode
    static const char* const kColorModes[] = { N_("Uniform"), N_("Brand"), N_("Position") };
    const char* mapColorModeStr = cycleName(kColorModes, static_cast<int>(hud->getRiderColorMode()));
    ctx.addCycleControl(TR("Marker colors"), mapColorModeStr,
        SettingsHud::CycleControl::enumMember(hud, &MapHud::m_riderColorMode, 3, hud, kColorModes),
        hud, true, false, "map.colorize");

    // Marker scale control: 1% steps over [50%, 300%]
    char mapMarkerScaleValue[16];
    snprintf(mapMarkerScaleValue, sizeof(mapMarkerScaleValue), "%.0f%%", hud->getMarkerScale() * 100.0f);
    ctx.addSteppedControl(TR("Marker scale"), mapMarkerScaleValue,
        SettingsHud::SteppedControl::floatRange(&hud->m_fMarkerScale, 0.01f,
            MapHud::MIN_MARKER_SCALE, MapHud::MAX_MARKER_SCALE, hud),
        hud, true, false, "map.marker_scale");

    // Label mode control
    static const char* const kLabelModes[] = { N_("Off"), N_("Position"), N_("Race number"), N_("Both") };
    bool labelIsOff = (hud->getLabelMode() == MapHud::LabelMode::NONE);
    const char* modeStr = cycleName(kLabelModes, static_cast<int>(hud->getLabelMode()));
    ctx.addCycleControl(TR("Marker labels"), modeStr,
        SettingsHud::CycleControl::enumMember(hud, &MapHud::m_labelMode, 4, hud, kLabelModes),
        hud, true, labelIsOff, "map.labels");
    ctx.endColumns();

    ctx.addNote(TR("Tip: lower Detail or Track outline to gain FPS."));

    return hud;
}
