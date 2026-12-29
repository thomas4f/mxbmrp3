// ============================================================================
// hud/map_hud_trace.cpp
// The Map's Trace: where riders have ridden this session, drawn as thin lines
// in world coordinates (core/ride_trace.h keeps the points). Map > Trace picks
// whose: the Player (the rider the map follows: you, or whoever you spectate),
// the tracked riders on the server in their tracked colours, or both.
//
// WHAT BOUNDS THE QUADS. Every lap is drawn, newest first, each piece at
// least TRACE_MIN_STEP of screen long, until MAX_TRACE_QUADS: past that the
// oldest riding drops off the map's far end, so a long session shows its most
// recent laps (about a dozen on a whole-track view of a ~1.5 km track at the
// default Map > Detail, more in Follow, where only what is near you is in
// view). Older parts fade. More Detail makes the pieces shorter but never
// raises the cap, so it shows fewer, finer laps; less Detail lowers the cap
// with the pieces. A cap that grew with Detail cost 2.3 ms a frame at 200%
// in the game's renderer (about 1.1 us a quad on Thomas's PC, 27 Dec; his
// call: 512 at any Detail).
// (Thomas's call, 26 Dec: drawing every lap beat merging overlapping laps,
// which left dashes wherever two laps ran close.)
//
// WHAT KEEPS IT STEADY. Piece ends live in WORLD cells whose size is a whole
// power of two metres: a point ends a piece when it lies in another cell than
// the point before it. A view that follows and turns with the rider then draws
// the same pieces frame after frame; only new riding (and a zoom that crosses
// a size) changes them. Pinned by map_trace_test's "steady" case.
//
// RELIEF. Each point carries the track's height where it was ridden (at the
// rider's place along the track, as the rider's marker stands), and is lifted
// by it like the ribbon, so the line stays on the raised track. Off the track
// that is the height of the track nearest along the lap, not of the ground
// ridden, and when that nearest place leaps (behind the start gate, between two
// parts of the track) the height carries on instead of leaping with it
// (TrackHeightFollower, hud/track_height.h). Pinned by map_height_test and
// test_track_height.cpp.
//
// COLOUR. Map > Trace color: each rider's own colour (the Player in Accent,
// tracked riders in theirs), or what each point holds (hud/trace_colour.h):
// the speed ridden there, or how fast the rider was gaining or losing on the
// Gap reference lap there. The Player's gap is the live gap the Gap Bar shows;
// a tracked rider's is against their own session best or last lap, or the
// server best (FieldLapTraces: other riders have no all-time PB). Every point
// keeps both, so a change of colour recolours what is already ridden.
//
// LAPS. Map > Laps draws all, the latest (the lap in progress and the one
// before it) or each rider's best. A lap starts where the rider's position
// along the track wraps, marked by its point number (RideTrace::dropped());
// the best is FieldLapTraces' own best for the rider (a valid lap ridden
// whole), copied out of the fine trace when it is set, so the pool forgetting
// old riding does not take it. No laps (freeride) or no best yet: all.
//
// The Player is drawn last, on top; the cap is shared between the riders.
// Traces last one session: a new one (a restart too) or a new track clears them.
// The Player's line is recorded in every mode, Off too, and a mode change
// keeps it, so switching Trace on after riding a while shows the riding done
// (Thomas's call, 27 Dec: one rider's points cost little, and the pool's
// memory is held either way). Tracked riders record only while the mode draws
// them: the pool is shared, so recording them unseen would only cut the
// Player's laps.
//
// WHAT BOUNDS THE CPU. Per rebuild: one pass over each trace's points in view,
// newest first, until the cap (a bounds test and a cell compare each; blocks
// out of view are skipped whole), a transform for each piece drawn. The drawn quads
// are cached on the ribbon's view key and the pool's version, so a map that
// does not move between frames copies them instead. Matching riders to slots
// (race entry + tracked list lookups) runs at most twice a second, or when the
// Player changes; each frame only finds each traced rider's slot and checks the
// number still belongs to the same rider (one lookup per traced rider).
// ============================================================================
#include "map_hud.h"
#include "map_hud_internal.h"
#include "../core/plugin_data.h"
#include "../core/plugin_constants.h"
#include "../core/lap_timer.h"
#include "../core/tracked_riders_manager.h"
#include "digit_roll.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cstdint>
#include <cstdlib>

using namespace PluginConstants;
using namespace map_hud_detail;

#if defined(MXBMRP3_TEST_BUILD)
// Read (and reset) by MXBMRP3_Test_MapTraceStats: quads drawn, points walked,
// rebuilds that drew the trace, how many of them rebuilt the quads, and the time.
long long g_mapTraceQuads = 0;
long long g_mapTracePoints = 0;
long long g_mapTraceDraws = 0;
long long g_mapTraceBuilds = 0;
double g_mapTraceUs = 0.0;
// The points that ended a drawn piece in the last rebuild (all riders, in
// drawing order), for the stability test.
int g_mapTraceDrawn[8192];
int g_mapTraceDrawnCount = 0;
// Where in the Map's quads the last rebuild put each rider's last stretch
// (newest point to the rider), and how many, for MXBMRP3_Test_MapTraceOffRibbon.
int g_mapTraceHeadFirst = 0;
int g_mapTraceHeadCount = 0;
#endif

namespace {
constexpr float TRACE_HALF_WIDTH = 0.0013f;   // normalized height (~2.8 px wide at 1080p)
constexpr float TRACE_MIN_STEP = 0.004f;      // normalized height a piece spans, at least (~4 px)
constexpr float TRACE_OLDEST_FADE = 0.3f;     // the oldest point's opacity; the newest is 1
constexpr size_t MAX_TRACE_QUADS = 512;       // all riders together: about the map's own track
constexpr size_t MIN_RIDER_QUADS = 64;        // one rider's share, at least
// Both at the default Detail (50%) and above; less Detail scales them down.
constexpr float TRACE_DETAIL_MIN = 0.25f, TRACE_DETAIL_MAX = 4.0f;
constexpr long long TRACE_REFRESH_US = 500000;   // slots matched to riders at most this often
constexpr long long LAP_MATCH_MS = 200;          // a best lap's closing wrap, as FieldLapTraces saw it
}  // namespace

void MapHud::setTraceMode(TraceMode mode) {
    if (m_traceMode == mode) return;
    m_traceMode = mode;
    // Keep the lines. traceShows() follows the new mode at once; the slots
    // follow it at the next position update (tracked riders it no longer
    // draws are dropped, ones it now draws start empty). Not refreshed here:
    // with no rider positions (between sessions) that would drop the Player too.
    m_traceRefreshUs = -1;
    m_traceCacheValid = false;
    setDataDirty();
}

bool MapHud::traceShows(const TraceSlot& slot) const {
    const bool player = m_traceMode == TraceMode::PLAYER || m_traceMode == TraceMode::PLAYER_TRACKED;
    const bool tracked = m_traceMode == TraceMode::TRACKED || m_traceMode == TraceMode::PLAYER_TRACKED;
    return (player && slot.player) || (tracked && slot.tracked);
}

void MapHud::clearTraces() {
    static_assert(MAX_TRACE_SLOTS == Unified::MAX_RACE_ENTRIES, "a trace slot for every race entry");
    static_assert(MAX_TRACE_SLOTS <= 127, "slot indices are int8_t");
    for (int k = 0; k < m_traceActiveCount; ++k) {
        TraceSlot& slot = m_traceSlots[static_cast<size_t>(m_traceActive[static_cast<size_t>(k)])];
        slot.clearLines();
        slot.raceNum = -1;
        slot.name[0] = '\0';
        slot.player = slot.tracked = false;
    }
    m_traceActiveCount = 0;
    m_traceRefreshUs = -1;
    m_traceCacheValid = false;
}

// Which riders are traced, and in what colour: the Player always (drawn only
// when the mode has it), every tracked rider when the mode has those. A slot
// whose rider is no longer wanted (left the server, untracked, no longer the
// Player) is emptied.
void MapHud::refreshTraceSlots(int displayRaceNum) {
    const PluginData& data = PluginData::getInstance();
    const TrackedRidersManager& tracked = TrackedRidersManager::getInstance();
    const bool wantTracked = m_traceMode == TraceMode::TRACKED || m_traceMode == TraceMode::PLAYER_TRACKED;
    for (int k = 0; k < m_traceActiveCount; ++k) {
        m_traceSlots[static_cast<size_t>(m_traceActive[static_cast<size_t>(k)])].seen = false;
    }
    for (const auto& pos : m_riderPositions) {
        unsigned long color = 0;
        const bool isPlayer = pos.raceNum == displayRaceNum;
        bool want = isPlayer;
        bool isTracked = false;
        const RaceEntryData* entry = data.getRaceEntry(pos.raceNum);
        const char* name = entry ? entry->name : "";
        if (wantTracked) {
            const TrackedRiderConfig* cfg = entry ? tracked.getTrackedRider(entry->name) : nullptr;
            if (cfg) {
                want = true;
                isTracked = true;
                color = cfg->color;
            }
        }
        if (!want) continue;
        TraceSlot* slot = nullptr;
        for (int k = 0; k < m_traceActiveCount && !slot; ++k) {
            TraceSlot& s = m_traceSlots[static_cast<size_t>(m_traceActive[static_cast<size_t>(k)])];
            if (s.raceNum == pos.raceNum) slot = &s;
        }
        // The number passed to someone else: their line starts empty.
        if (slot && std::strcmp(slot->name, name) != 0) {
            slot->clearLines();
        }
        if (!slot) {
            if (m_traceActiveCount == MAX_TRACE_SLOTS) continue;
            for (size_t i = 0; i < m_traceSlots.size(); ++i) {
                if (m_traceSlots[i].raceNum != -1) continue;
                slot = &m_traceSlots[i];
                slot->raceNum = pos.raceNum;
                m_traceActive[static_cast<size_t>(m_traceActiveCount++)] = static_cast<int8_t>(i);
                break;
            }
            if (!slot) continue;
        }
        std::snprintf(slot->name, sizeof(slot->name), "%s", name);
        slot->color = color;
        slot->player = isPlayer;
        slot->tracked = isTracked;
        slot->seen = true;
    }
    // Empty the slots nobody wants any more, keeping the active list packed.
    int kept = 0;
    for (int k = 0; k < m_traceActiveCount; ++k) {
        const int8_t idx = m_traceActive[static_cast<size_t>(k)];
        TraceSlot& slot = m_traceSlots[static_cast<size_t>(idx)];
        if (slot.seen) {
            m_traceActive[static_cast<size_t>(kept++)] = idx;
        } else {
            slot.clearLines();
            slot.raceNum = -1;
            slot.name[0] = '\0';
            slot.player = slot.tracked = false;
        }
    }
    m_traceActiveCount = kept;
    m_traceDisplayRaceNum = displayRaceNum;
    refreshTraceSpeedRange();
}

// Speed's scale, from the points of every line drawn: refreshed with the slots
// (twice a second), not per frame. One walk over at most the pool's points.
void MapHud::refreshTraceSpeedRange() {
    if (m_traceColour != TraceColour::SPEED) return;
    uint32_t hist[256] = {};
    for (int k = 0; k < m_traceActiveCount; ++k) {
        const TraceSlot& slot = m_traceSlots[static_cast<size_t>(m_traceActive[static_cast<size_t>(k)])];
        if (!traceShows(slot)) continue;
        int first = 0;
        const RideTrace& drawn = traceDrawn(slot, false, first);
        for (int i = first; i < drawn.size(); ++i) ++hist[drawn[i].speed];
    }
    int lo = 0, hi = 0;
    if (!TraceColours::speedRange(hist, lo, hi)) lo = hi = 0;
    m_traceSpeedLo = lo;
    m_traceSpeedHi = hi;
}

// A new session (a restart too, or leaving the event) starts clean, as the lap
// logs and standings do; going to the pits within a session does not. Checked
// where points are added and where they are drawn, so an old trace never shows.
void MapHud::checkTraceSession() {
    const int generation = PluginData::getInstance().getSessionData().sessionGeneration;
    if (generation != m_traceSessionGen) {
        if (m_traceActiveCount > 0) clearTraces();
        m_traceSessionGen = generation;
    }
}

// A wrap of the rider's place along the lap starts a lap; a new own best is
// copied out (see LAPS). Tried once per best: a lap not found shows all.
void MapHud::followTraceLaps(TraceSlot& slot, int raceNum, float trackPos, long long nowMs) {
    if (!std::isfinite(trackPos)) return;
    if (slot.lastTrackPos >= 0.0f && trackPos - slot.lastTrackPos < -PbGapTracker::WRAP_THRESHOLD) {
        for (size_t i = slot.laps.size() - 1; i > 0; --i) slot.laps[i] = slot.laps[i - 1];
        slot.laps[0] = { slot.fine.dropped() + slot.fine.size(), slot.coarse.dropped() + slot.coarse.size(), nowMs };
        ++slot.lapsSeen;
    }
    slot.lastTrackPos = trackPos;
    int bestMs = 0;
    std::int64_t closedAtMs = -1;
    if (!PluginData::getInstance().getFieldLapTraces().ownBest(raceNum, &bestMs, &closedAtMs)) bestMs = 0;
    if (bestMs == slot.bestMs) return;
    slot.bestMs = bestMs;
    slot.best.clear();
    if (bestMs == 0) return;
    for (size_t i = 0; i + 1 < slot.laps.size(); ++i) {
        const TraceSlot::LapStart& end = slot.laps[i];
        const TraceSlot::LapStart& start = slot.laps[i + 1];
        if (end.atMs < 0 || start.atMs < 0) break;
        if (std::llabs(end.atMs - closedAtMs) > LAP_MATCH_MS) continue;
        const long long dropped = slot.fine.dropped();
        slot.best.copyFrom(slot.fine, static_cast<int>(std::max(0LL, start.fine - dropped)),
                           static_cast<int>(std::max(0LL, end.fine - dropped)));
        return;
    }
}

const RideTrace& MapHud::traceDrawn(const TraceSlot& slot, bool coarse, int& first) const {
    first = 0;
    if (m_traceLaps == TraceLaps::BEST && slot.best.size() > 0) return slot.best;
    const RideTrace& trace = coarse ? slot.coarse : slot.fine;
    // Latest: from where the lap before this one began, once that is known.
    if (m_traceLaps == TraceLaps::LATEST && slot.lapsSeen >= 2) {
        const long long start = (coarse ? slot.laps[1].coarse : slot.laps[1].fine) - trace.dropped();
        first = static_cast<int>(std::clamp(start, 0LL, static_cast<long long>(trace.size())));
    }
    return trace;
}

void MapHud::recordTrace() {
    checkTraceSession();
    const int displayRaceNum = PluginData::getInstance().getDisplayRaceNum();
    const long long now = DigitRoll::nowUs();
    if (displayRaceNum != m_traceDisplayRaceNum || m_traceRefreshUs < 0 ||
        now - m_traceRefreshUs >= TRACE_REFRESH_US || now < m_traceRefreshUs) {
        refreshTraceSlots(displayRaceNum);
        m_traceRefreshUs = now;
    }
    if (m_traceActiveCount == 0) return;
    const PluginData& data = PluginData::getInstance();
    const long long nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        LapTimer::now().time_since_epoch()).count();
    // The gap each point's lap delta follows (see COLOUR): one lookup per rider.
    const PbGapTracker::Ref ref = reference();
    const FieldLapTraces::Against against = ref == PbGapTracker::Ref::LAST_LAP ? FieldLapTraces::Against::LAST_LAP
        : ref == PbGapTracker::Ref::SERVER_BEST ? FieldLapTraces::Against::SERVER_BEST
        : FieldLapTraces::Against::OWN_BEST;
    bool renamed = false;
    for (const auto& pos : m_riderPositions) {
        for (int k = 0; k < m_traceActiveCount; ++k) {
            TraceSlot& slot = m_traceSlots[static_cast<size_t>(m_traceActive[static_cast<size_t>(k)])];
            if (slot.raceNum != pos.raceNum) continue;
            // A rider who left and a new one on the same number between two
            // matchings: never feed the old line; the matching sorts it out.
            const RaceEntryData* entry = data.getRaceEntry(pos.raceNum);
            if (std::strcmp(slot.name, entry ? entry->name : "") != 0) {
                renamed = true;
                break;
            }
            const float height = slot.height.next(pos.posX, pos.posZ, pos.trackPos * m_heights.total(),
                                                  heightAtTrackPos(pos.trackPos), m_heights.total());
            int gapMs = 0;
            bool hasGap = false;
            if (pos.raceNum != displayRaceNum) {
                hasGap = data.getFieldLapTraces().gapNow(pos.raceNum, against, &gapMs);
            } else if (data.hasValidLiveGap(ref)) {
                hasGap = true;
                gapMs = data.getLiveGap(ref);
            }
            followTraceLaps(slot, pos.raceNum, pos.trackPos, nowMs);
            const TracePool::Colour colour = slot.colour.next(pos.posX, pos.posZ, nowMs, pos.trackPos, hasGap, gapMs);
            slot.fine.add(pos.posX, pos.posZ, height, colour);
            slot.coarse.add(pos.posX, pos.posZ, height, colour);
            break;
        }
    }
    if (renamed) {
        refreshTraceSlots(displayRaceNum);
        m_traceRefreshUs = now;
    }
}

// Who is traced, in what colour, and the trace colour: a change redraws a
// still map's cached quads.
unsigned long MapHud::traceFingerprint() const {
    unsigned long f = this->getColor(ColorSlot::ACCENT) * 31ul + static_cast<unsigned long>(m_traceDisplayRaceNum);
    f = f * 1000003ul ^ static_cast<unsigned long>(traceDetail() * 1000.0f);   // Map > Detail
    f = f * 1000003ul ^ static_cast<unsigned long>(m_traceColour);
    f = f * 1000003ul ^ static_cast<unsigned long>(m_traceLaps);
    if (m_traceColour == TraceColour::SPEED) f = f * 1000003ul ^ static_cast<unsigned long>(m_traceSpeedLo * 256 + m_traceSpeedHi);
    if (m_traceColour != TraceColour::RIDER) {
        for (ColorSlot s : { ColorSlot::MUTED, ColorSlot::NEGATIVE, ColorSlot::NEUTRAL, ColorSlot::POSITIVE }) {
            f = f * 1000003ul ^ this->getColor(s);
        }
    }
    for (int k = 0; k < m_traceActiveCount; ++k) {
        const TraceSlot& slot = m_traceSlots[static_cast<size_t>(m_traceActive[static_cast<size_t>(k)])];
        f = f * 1000003ul ^ (static_cast<unsigned long>(slot.raceNum) * 2654435761ul) ^ slot.color;
    }
    return f;
}

// One piece of line from a to b (both post-offset screen coordinates), cut to
// the map and faded at its edge like the ribbon. Returns whether a quad was added.
bool MapHud::traceSegment(float ax, float ay, float bx, float by, float halfW,
                          unsigned long color, const MapClip& clip) {
    float t0, t1;
    if (!clipSegment(ax, ay, bx, by, clip.left, clip.top, clip.right, clip.bottom, t0, t1)) return false;
    const float x0 = ax + (bx - ax) * t0, y0 = ay + (by - ay) * t0;
    const float x1 = ax + (bx - ax) * t1, y1 = ay + (by - ay) * t1;
    // Perpendicular in visual (square) units, so the line is as wide whichever way it runs.
    const float dx = (x1 - x0) * UI_ASPECT_RATIO, dy = y1 - y0;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-6f) return false;
    const float nx = -dy / len * halfW / UI_ASPECT_RATIO, ny = dx / len * halfW;
    const float fade = edgeFade((x0 + x1) * 0.5f, (y0 + y1) * 0.5f);
    if (fade <= 0.0f) return false;
    SPluginQuad_t quad;
    quad.m_aafPos[0][0] = x0 + nx; quad.m_aafPos[0][1] = y0 + ny;
    quad.m_aafPos[1][0] = x1 + nx; quad.m_aafPos[1][1] = y1 + ny;
    quad.m_aafPos[2][0] = x1 - nx; quad.m_aafPos[2][1] = y1 - ny;
    quad.m_aafPos[3][0] = x0 - nx; quad.m_aafPos[3][1] = y0 - ny;
    // Wound as the game draws (its signed area negative, y down): the game culls
    // the other way and our renderers don't, so a reversed piece would vanish in
    // game only. Pinned by map_trace_test (MXBMRP3_Test_MapReversedQuads).
    const float area = (quad.m_aafPos[1][0] - quad.m_aafPos[0][0]) * (quad.m_aafPos[2][1] - quad.m_aafPos[0][1])
                     - (quad.m_aafPos[2][0] - quad.m_aafPos[0][0]) * (quad.m_aafPos[1][1] - quad.m_aafPos[0][1]);
    if (area > 0.0f) {
        std::swap(quad.m_aafPos[1][0], quad.m_aafPos[3][0]);
        std::swap(quad.m_aafPos[1][1], quad.m_aafPos[3][1]);
    }
    quad.m_iSprite = PluginConstants::SpriteIndex::SOLID_COLOR;
    quad.m_ulColor = fadeAlpha(color, fade);
    m_quads.push_back(quad);
    return true;
}

TraceColours::Palette MapHud::tracePalette() const {
    return { this->getColor(ColorSlot::MUTED), this->getColor(ColorSlot::NEGATIVE),
             this->getColor(ColorSlot::NEUTRAL), this->getColor(ColorSlot::POSITIVE) };
}

unsigned long MapHud::tracePieceColour(const TracePool::Colour& c, unsigned long riderColor,
                                       const TraceColours::Palette& palette) const {
    switch (m_traceColour) {
        case TraceColour::SPEED: return TraceColours::bySpeed(c.speed, m_traceSpeedLo, m_traceSpeedHi, palette);
        case TraceColour::LAP_DELTA: return TraceColours::byDelta(c.delta, palette);
        default: return riderColor;
    }
}

float MapHud::traceDetail() const {
    return std::clamp(m_fDetailScale * m_fDetailBaseline / DEFAULT_DETAIL_SCALE, TRACE_DETAIL_MIN, TRACE_DETAIL_MAX);
}

void MapHud::buildTraceQuads(const RotationCache& rotation, const MapClip& clip, const RideTrace& trace, int first,
                             float minPieceMetres, unsigned long baseColor, size_t maxQuads) {
    const int n = trace.size();
    if (n <= first) return;
    const float halfW = TRACE_HALF_WIDTH * m_fScale;
    // Piece ends are picked in WORLD cells, never screen ones, sized in whole
    // powers of two metres: what is drawn then does not change as the view
    // follows or turns with the rider, only when the trace grows or the zoom
    // crosses a size. A point ends a piece when it lies in another cell than
    // the point before it, so a piece is at least minPieceMetres long.
    auto pow2Up = [](float m) {
        float c = 0.125f;
        while (c < m && c < 65536.0f) c *= 2.0f;
        return c;
    };
    const float step = pow2Up(minPieceMetres);
    const float invStep = 1.0f / step;
    auto stepCell = [&](const RideTrace::Point& p) {
        return std::make_pair(static_cast<int>(std::floor(p.x * invStep)), static_cast<int>(std::floor(p.y * invStep)));
    };
    float cullMinX, cullMinY, cullMaxX, cullMaxY;
    viewCullRect(rotation, step * 2.0f, cullMinX, cullMinY, cullMaxX, cullMaxY);
    auto toScreen = [&](const RideTrace::Point& p, float& x, float& y) {
        worldToScreenAt(p.x, p.y, TracePool::heightOf(p), x, y, rotation);
        x += m_fContentDX;
        y += m_fContentDY;
        applyOffset(x, y);
    };

    const size_t quadsBefore = m_quads.size();
    const TraceColours::Palette palette = tracePalette();
    // Newest to oldest, a block at a time. `have` = an anchor (the newer end of
    // the next piece) in this stroke; the piece takes the anchor's colour.
    bool have = false;
    float anchorX = 0.0f, anchorY = 0.0f;
    TracePool::Colour anchorColour;
    for (int b = (n - 1) / RideTrace::BLOCK; b >= first / RideTrace::BLOCK; --b) {
        const RideTrace::Box& box = trace.box(b);
        if (box.maxX < cullMinX || box.minX > cullMaxX || box.maxY < cullMinY || box.minY > cullMaxY) {
            have = false;   // the whole block is out of view
            continue;
        }
        const int blockFirst = std::max(first, b * RideTrace::BLOCK);
        for (int i = std::min(n, b * RideTrace::BLOCK + RideTrace::BLOCK) - 1; i >= blockFirst; --i) {
            const RideTrace::Point& p = trace[i];
#if defined(MXBMRP3_TEST_BUILD)
            ++g_mapTracePoints;
#endif
            const bool inView = p.x >= cullMinX && p.x <= cullMaxX && p.y >= cullMinY && p.y <= cullMaxY;
            if (!inView) {
                have = false;
                continue;
            }
            if (have) {
                // Not a piece end (same step cell as the point before it): fold
                // it into the next piece. A stroke's first point always ends one.
                if (!p.strokeStart && i > 0 && stepCell(p) == stepCell(trace[i - 1])) continue;
                float x, y;
                toScreen(p, x, y);
                // Older is fainter, and so is the last of what the cap lets
                // through, so the line fades out instead of stopping short.
                const float age = n - 1 > first ? static_cast<float>(i - first) / static_cast<float>(n - 1 - first) : 1.0f;
                const float budget = 1.0f - static_cast<float>(m_quads.size() - quadsBefore) / static_cast<float>(maxQuads);
                const float fade = TRACE_OLDEST_FADE + (1.0f - TRACE_OLDEST_FADE) * std::min(age, budget);
#if defined(MXBMRP3_TEST_BUILD)
                const size_t quadsAtPiece = m_quads.size();
#endif
                traceSegment(anchorX, anchorY, x, y, halfW,
                             fadeAlpha(tracePieceColour(anchorColour, baseColor, palette), fade), clip);
#if defined(MXBMRP3_TEST_BUILD)
                // On screen only: a piece the clip removed draws nothing.
                if (m_quads.size() > quadsAtPiece && g_mapTraceDrawnCount < 8192) {
                    g_mapTraceDrawn[g_mapTraceDrawnCount++] = i;
                }
#endif
                if (m_quads.size() - quadsBefore >= maxQuads) return;
                anchorX = x;
                anchorY = y;
                anchorColour = p.colour();
            } else {
                toScreen(p, anchorX, anchorY);
                anchorColour = p.colour();
                have = true;
            }
            if (p.strokeStart) have = false;   // the point before belongs to another stroke
        }
    }
}

void MapHud::renderTrace(const RotationCache& rotation, const MapClip& clip, const TrackRibbonKey& key) {
    if (m_traceMode == TraceMode::OFF) return;
    checkTraceSession();
    int shown = 0;
    for (int k = 0; k < m_traceActiveCount; ++k) {
        if (traceShows(m_traceSlots[static_cast<size_t>(m_traceActive[static_cast<size_t>(k)])])) ++shown;
    }
    if (shown == 0) return;
#if defined(MXBMRP3_TEST_BUILD)
    const auto profStart = std::chrono::steady_clock::now();
    const size_t profQuadsBefore = m_quads.size();
    ++g_mapTraceDraws;
#endif
    const unsigned long accent = this->getColor(ColorSlot::ACCENT);
    const unsigned long fingerprint = traceFingerprint();
    if (m_traceCacheValid && key == m_traceKey && m_tracePool.version() == m_traceVersion &&
        fingerprint == m_traceFingerprint) {
        m_quads.insert(m_quads.end(), m_traceQuads.begin(), m_traceQuads.end());
    } else {
#if defined(MXBMRP3_TEST_BUILD)
        ++g_mapTraceBuilds;
        g_mapTraceDrawnCount = 0;
#endif
        // Metres per normalized unit at this zoom, from the flat transform (tilt
        // shrinks the far side, which only makes those pieces longer on screen).
        float ox, oy, ex, ey;
        worldToScreenFlat(m_minX, m_minY, ox, oy, rotation);
        worldToScreenFlat(m_minX + 1.0f, m_minY, ex, ey, rotation);
        const float ux = (ex - ox) * UI_ASPECT_RATIO, uy = ey - oy;
        const float unitsPerMetre = std::sqrt(ux * ux + uy * uy);
        const size_t before = m_quads.size();
        if (m_traceQuads.capacity() < MAX_TRACE_QUADS + 1) m_traceQuads.reserve(MAX_TRACE_QUADS + 1);   // once
        if (unitsPerMetre > 1e-9f) {
            // Map > Detail sets the trace's piece length as it does the track's.
            // The cap follows it down only: see WHAT BOUNDS THE QUADS.
            const float detail = traceDetail();
            const float capScale = std::min(detail, 1.0f);
            const size_t maxQuads = static_cast<size_t>(static_cast<float>(MAX_TRACE_QUADS) * capScale);
            const float minPieceMetres = TRACE_MIN_STEP * m_fScale / unitsPerMetre / detail;
            const bool coarse = minPieceMetres >= TRACE_COARSE_STEP;
            m_traceDrawnCoarse = coarse;
            const size_t share = std::max(static_cast<size_t>(static_cast<float>(MIN_RIDER_QUADS) * capScale),
                                          maxQuads / static_cast<size_t>(shown));
            // The Player last, so their own line draws on top.
            for (int pass = 0; pass < 2; ++pass) {
                for (int k = 0; k < m_traceActiveCount; ++k) {
                    const TraceSlot& slot = m_traceSlots[static_cast<size_t>(m_traceActive[static_cast<size_t>(k)])];
                    if (!traceShows(slot) || (slot.raceNum == m_traceDisplayRaceNum) != (pass == 1)) continue;
                    if (m_quads.size() - before >= maxQuads) break;
                    const size_t room = std::min(share, maxQuads - (m_quads.size() - before));
                    int first = 0;
                    const RideTrace& drawn = traceDrawn(slot, coarse, first);
                    buildTraceQuads(rotation, clip, drawn, first, minPieceMetres,
                                    slot.color ? slot.color : accent, room);
                }
            }
        }
        m_traceQuads.assign(m_quads.begin() + static_cast<std::ptrdiff_t>(before), m_quads.end());
        m_traceKey = key;
        m_traceVersion = m_tracePool.version();
        m_traceFingerprint = fingerprint;
        m_traceCacheValid = true;
    }
    // Each rider's last stretch, from their newest point to the rider, which
    // moves every frame without changing the points.
    const float halfW = TRACE_HALF_WIDTH * m_fScale;
    const TraceColours::Palette palette = tracePalette();
#if defined(MXBMRP3_TEST_BUILD)
    g_mapTraceHeadFirst = static_cast<int>(m_quads.size());
#endif
    for (int k = 0; k < m_traceActiveCount; ++k) {
        const TraceSlot& slot = m_traceSlots[static_cast<size_t>(m_traceActive[static_cast<size_t>(k)])];
        if (!traceShows(slot)) continue;
        int first = 0;
        const RideTrace& drawn = traceDrawn(slot, m_traceDrawnCoarse, first);
        if (&drawn == &slot.best) continue;   // a lap kept, not the riding now
        float hx, hy, hh;
        TracePool::Colour headColour;
        if (drawn.size() == 0 || !drawn.head(hx, hy, hh, &headColour)) continue;
        const RideTrace::Point& last = drawn[drawn.size() - 1];
        if (hx == last.x && hy == last.y) continue;
        float ax, ay, bx, by;
        worldToScreenAt(last.x, last.y, TracePool::heightOf(last), ax, ay, rotation);
        worldToScreenAt(hx, hy, hh, bx, by, rotation);
        ax += m_fContentDX; ay += m_fContentDY; applyOffset(ax, ay);
        bx += m_fContentDX; by += m_fContentDY; applyOffset(bx, by);
        traceSegment(ax, ay, bx, by, halfW, tracePieceColour(headColour, slot.color ? slot.color : accent, palette), clip);
    }
#if defined(MXBMRP3_TEST_BUILD)
    g_mapTraceHeadCount = static_cast<int>(m_quads.size()) - g_mapTraceHeadFirst;
    g_mapTraceQuads += static_cast<long long>(m_quads.size() - profQuadsBefore);
    g_mapTraceUs += std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - profStart).count();
#endif
}
