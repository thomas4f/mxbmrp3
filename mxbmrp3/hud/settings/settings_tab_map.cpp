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

    // === TRACK SECTION ===
    // Order: the ribbon itself first (width, then the tessellation pair that
    // shapes it), decorations after (outline rim, markers).
    ctx.endColumns();

    ctx.addSectionHeading(TR("Track"));
    // The switches first, then the sliders side by side; Lap delta, whose values
    // are longer, takes the full row under them with its field in their column.
    ctx.beginToggles(4);

    // Adaptive detail — normalize density in screen space across tracks/zoom
    ctx.addToggleControl(TR("Adaptive detail"),
        SettingsHud::CycleControl::onOff(hud, &MapHud::getAdaptiveDetail, &MapHud::setAdaptiveDetail, hud),
        true, "map.detail_adaptive");

    // Track markers toggle (S/F, sector markers, segment lines)
    ctx.addToggleControl(TR("Show markers"),
        SettingsHud::CycleControl::onOff(hud, &MapHud::getShowTrackMarkers, &MapHud::setShowTrackMarkers, hud),
        true, "map.markers");

    // Height color: the fill shades from the track's colour to light grey as the
    // track climbs. It takes the fill, so Lap delta below greys out while on.
    ctx.addToggleControl(TR("Height color"),
        SettingsHud::CycleControl::onOff(hud, &MapHud::getHeightColor, &MapHud::setHeightColor, hud),
        true, "map.height_color");

    // Ghost: the reference lap as an icon on the track (MapHud::renderGhost),
    // following Lap delta's reference, General's while that is Off.
    ctx.addToggleControl(TR("Ghost"),
        SettingsHud::CycleControl::onOff(hud, &MapHud::getShowGhost, &MapHud::setShowGhost, hud),
        true, "map.ghost");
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

    // Lap delta: Off, Default (General's reference), or the reference lap the
    // track colours compare against (the Gap Bar's names, in its order). The
    // list order differs from the enum's, where DEFAULT sits before Server best to
    // keep the stored values: Off, Default (named for General's today), then the
    // references.
    using Ref = PbGapTracker::Ref;
    const char* const kLapDeltas[] = { N_("Off"), HudDefaults::defaultReferenceName(),
        PbGapTracker::refName(Ref::SESSION_PB), PbGapTracker::refName(Ref::ALLTIME_PB),
        PbGapTracker::refName(Ref::LAST_LAP), PbGapTracker::refName(Ref::SERVER_BEST) };
    static_assert(sizeof(kLapDeltas) / sizeof(kLapDeltas[0]) == MapHud::LAP_DELTA_COUNT, "one name per state");
    static_assert(static_cast<int>(MapHud::LapDelta::SERVER_BEST) == MapHud::LAP_DELTA_COUNT - 1,
                  "Server best is the last state of both the enum and the list");
    SettingsHud::CycleControl lapDelta;
    lapDelta.count = MapHud::LAP_DELTA_COUNT;
    lapDelta.get = [hud]() {
        const int v = static_cast<int>(hud->m_lapDelta);
        if (hud->m_lapDelta == MapHud::LapDelta::SERVER_BEST) return v;
        return hud->m_lapDelta == MapHud::LapDelta::DEFAULT ? 1 : (v == 0 ? 0 : v + 1);
    };
    lapDelta.set = [hud](int i) {
        hud->m_lapDelta = (i == 1) ? MapHud::LapDelta::DEFAULT
                        : (i == MapHud::LAP_DELTA_COUNT - 1) ? MapHud::LapDelta::SERVER_BEST
                        : static_cast<MapHud::LapDelta>(i == 0 ? 0 : i - 1);
    };
    lapDelta.nameOf = [kLapDeltas](int i) { return std::string(I18n::tr(kLapDeltas[i])); };
    lapDelta.dirtyHud = hud;
    ctx.setRowLabelChars(16);
    ctx.addCycleControl(TR("Lap delta"), I18n::tr(kLapDeltas[lapDelta.get()]), lapDelta,
        hud, !hud->getHeightColor(), hud->m_lapDelta == MapHud::LapDelta::OFF, "map.lap_delta");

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
    ctx.addCycleControl(TR("Trace"), I18n::tr(kTraceModes[static_cast<int>(hud->getTraceMode())]), traceCycle,
        hud, true, hud->getTraceMode() == MapHud::TraceMode::OFF, "map.trace");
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
