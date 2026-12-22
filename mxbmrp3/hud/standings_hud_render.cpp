// ============================================================================
// mxbmrp3/hud/standings_hud_render.cpp
// Column/row rendering + layout helpers + DisplayEntry/CachedIcons
// ============================================================================

#include "standings_hud.h"
#include "../core/i18n.h"
#include "../core/layout_config.h"
#include "plate_geometry.h"
#include "../diagnostics/logger.h"
#include "../diagnostics/timer.h"
#include "../core/plugin_utils.h"
#include "../core/plugin_constants.h"
#include "../core/color_config.h"
#include "../core/input_manager.h"
#include "../core/plugin_manager.h"
#include "../core/tracked_riders_manager.h"
#include "../core/asset_manager.h"
#include "../core/director_manager.h"
#include <algorithm>
#include <cstring>
#include <cstdio>

using namespace PluginConstants;

// The row-icon ratios live in standings_hud.h (StandingsHud::STATUS_ICON_HALF_RATIO /
// POSGAIN_ICON_HALF_RATIO) so the layout fast path reads the same numbers this does.
//
// The rule is the title identity icon's (m_titleIconSize = fontSize * titleIconSize):
// an icon sitting in a line of text is sized BY that text, so it follows uiFontSize the
// way the glyphs beside it do. An absolute constant times m_fScale -- the HUD's own
// scale and not the text's -- is right at the default text size and stays put at every
// other one. The caret is stated as a fraction OF the flag so the two cannot drift
// apart.

void StandingsHud::CachedIcons::ensureInitialized() {
    if (initialized) return;
    const AssetManager& assets = AssetManager::getInstance();
    wrench = assets.getIconSpriteIndex("wrench");
    caretUp = assets.getIconSpriteIndex("caret-up");
    lock = assets.getIconSpriteIndex("lock");
    initialized = true;
}

StandingsHud::Status StandingsHud::statusFor(int raceNum, int state, bool finished) {
    const PluginData& pluginData = PluginData::getInstance();
    Status status;
    // No status icons for non-participating riders (DNS/Retired/DSQ)
    if (state == static_cast<int>(Unified::EntryState::DNS) ||
        state == static_cast<int>(Unified::EntryState::Retired) ||
        state == static_cast<int>(Unified::EntryState::DSQ)) {
        return status;
    }
    const HazardType hazardType = pluginData.getRiderHazardType(raceNum);
    if (DirectorManager::getInstance().isLocked() && DirectorManager::getInstance().getCurrentSubject() == raceNum) {
        // Director lock: the broadcaster has deliberately pinned the director on this
        // rider so it won't auto-cut away. Highest priority — it's an explicit
        // production action, so its confirmation shouldn't be masked by any transient
        // race-status icon.
        status.mark = StatusMark::Lock;
    } else if (hazardType != HazardType::None) {
        // Hazard takes priority over every flag below
        status.mark = StatusMark::Flag;
        status.flag = RiderFlagIcons::forHazard(hazardType);
    } else if (pluginData.isRiderBlueFlagged(raceNum)) {
        // Blue flag icon (lower priority than hazard, higher than tracked)
        status.mark = StatusMark::Flag;
        status.flag = RiderFlagIcons::Kind::Blue;
    } else {
        const StandingsData* sd = pluginData.getStanding(raceNum);
        const SessionData& session = pluginData.getSessionData();
        if (sd && sd->pit == 1) {
            // Wrench icon for riders in pits (higher priority than checkered/last lap)
            status.mark = StatusMark::Pits;
        } else if (finished) {
            // Checkered flag for finished riders (race finish or non-race session finish)
            status.mark = StatusMark::Flag;
            status.flag = RiderFlagIcons::Kind::Finished;
        } else if (sd && pluginData.isRaceSession() && session.isRiderOnLastLap(sd->numLaps, sd->numLapsAtLeaderFinish)) {
            // White flag for riders on last lap
            status.mark = StatusMark::Flag;
            status.flag = RiderFlagIcons::Kind::LastLap;
        }
    }
    return status;
}

RiderFlagIcons::Icon StandingsHud::statusIcon(Status status) {
    RiderFlagIcons::Icon icon;
    switch (status.mark) {
        case StatusMark::Lock:
            m_iconCache.ensureInitialized();
            if (m_iconCache.lock > 0) { icon.sprite = m_iconCache.lock; icon.color = this->getColor(ColorSlot::WARNING); }
            break;
        case StatusMark::Pits:
            m_iconCache.ensureInitialized();
            if (m_iconCache.wrench > 0) { icon.sprite = m_iconCache.wrench; icon.color = this->getColor(ColorSlot::TERTIARY); }
            break;
        case StatusMark::Flag:
            // Flag markers and their fixed colours: rider_flag_icons.h
            icon = m_flagIcons.get(status.flag, this->getColor(ColorSlot::NEGATIVE));
            break;
        case StatusMark::None:
            break;
    }
    return icon;
}

StandingsHud::ColumnPositions::ColumnPositions(float contentStartX, float scale, uint32_t enabledColumns, int nameWidth, int raceNumWidth) {
    float scaledFontSize = layoutDefaults().fontSizeNormal * scale;
    float current = contentStartX;

    // Use helper function to set column positions (eliminates duplicated lambda)
    // All columns (race mode everywhere)
    PluginUtils::setColumnPosition(enabledColumns, COL_TRACKED, COL_TRACKED_WIDTH, scaledFontSize, current, tracked);
    PluginUtils::setColumnPosition(enabledColumns, COL_POS, COL_POS_WIDTH, scaledFontSize, current, pos);
    PluginUtils::setColumnPosition(enabledColumns, COL_POSGAIN, COL_POSGAIN_WIDTH, scaledFontSize, current, posGain);
    PluginUtils::setColumnPosition(enabledColumns, COL_RACENUM, raceNumWidth, scaledFontSize, current, raceNum);
    PluginUtils::setColumnPosition(enabledColumns, COL_NAME, nameWidth, scaledFontSize, current, name);
    PluginUtils::setColumnPosition(enabledColumns, COL_CATEGORY, COL_CATEGORY_WIDTH, scaledFontSize, current, category);
    PluginUtils::setColumnPosition(enabledColumns, COL_BIKE, COL_BIKE_WIDTH, scaledFontSize, current, bike);
    PluginUtils::setColumnPosition(enabledColumns, COL_BEST_LAP, COL_BEST_LAP_WIDTH, scaledFontSize, current, bestLap);
    PluginUtils::setColumnPosition(enabledColumns, COL_LAST_LAP, COL_LAST_LAP_WIDTH, scaledFontSize, current, lastLap);
    PluginUtils::setColumnPosition(enabledColumns, COL_GAP, COL_GAP_WIDTH, scaledFontSize, current, gap);
    PluginUtils::setColumnPosition(enabledColumns, COL_PENALTY, COL_PENALTY_WIDTH, scaledFontSize, current, penalty);
}

StandingsHud::DisplayEntry StandingsHud::DisplayEntry::fromRaceEntry(const RaceEntryData& entry, const StandingsData* standings) {

    DisplayEntry result;
    result.raceNum = entry.raceNum;

    if (standings) {
        result.officialGap = standings->gap;
        result.gapLaps = standings->gapLaps;
        result.realTimeGap = standings->realTimeGap;
        result.penalty = standings->penalty;
        result.state = standings->state;
        result.pit = standings->pit;
        result.numLaps = standings->numLaps;
        result.bestLap = standings->bestLap;
        result.numLapsAtLeaderFinish = standings->numLapsAtLeaderFinish;
        result.sessionFinished = standings->sessionFinished;
    }

    // Copy full name (truncation handled at render time based on name mode)
    strncpy_s(result.name, sizeof(result.name), entry.name, sizeof(result.name) - 1);
    result.name[sizeof(result.name) - 1] = '\0';

    // Use cached abbreviation pointer
    strncpy_s(result.bikeShortName, sizeof(result.bikeShortName),
        entry.bikeAbbr, sizeof(result.bikeShortName) - 1);
    result.bikeShortName[sizeof(result.bikeShortName) - 1] = '\0';
    strncpy_s(result.category, sizeof(result.category), entry.categoryShort, sizeof(result.category) - 1);
    result.category[sizeof(result.category) - 1] = '\0';

    // Copy pre-computed bike brand color
    result.bikeBrandColor = entry.bikeBrandColor;

    // Cache the tracked-rider color (0 when not tracked). Looked up by name, the
    // same way the tracked-column icon resolves it. Used to tint the number plate
    // so broadcasters can show e.g. a red points-leader plate.
    const TrackedRiderConfig* trackedConfig =
        TrackedRidersManager::getInstance().getTrackedRider(entry.name);
    result.trackedColor = trackedConfig ? trackedConfig->color : 0;

    // Format race number without # prefix (standings uses number plate quads instead)
    snprintf(result.formattedRaceNum, sizeof(result.formattedRaceNum), "%d", entry.raceNum);

    return result;
}

#if defined(MXBMRP3_TEST_BUILD)
// How far the race number sits from its plate's centre, as a signed fraction of the
// plate's height. ZERO IS CENTRED; positive is low, negative is high.
//
// Measured from CENTRE rather than as the string ORIGIN's inset from the plate's top
// edge, because the right answer is then 0, which a test can assert without knowing
// the metrics. An inset's correct value is a bare -0.033 with no meaning of its own,
// so a test can only pin it against a hand-computed constant or against ITSELF at
// another moment -- and both stay green while the number sits on the plate's bottom
// edge.
//
// The glyph CENTRE, not its origin: a string's y is the top of its cell.
// The NOT_FOUND sentinel is far out of band -- the value is signed, so a negative
// one is a legitimate reading (a -1.0f sentinel would misread a real -0.03 as "no
// plate").
float StandingsHud::testPlateNumberInsetY(int row) const {
    constexpr float NOT_FOUND = -1000.0f;
    for (const auto& plate : m_raceNumPlateQuads) {
        if (plate.rowIndex != row) continue;
        if (plate.numberQuadIndex >= m_quads.size()) return NOT_FOUND;
        const SPluginQuad_t& q = m_quads[plate.numberQuadIndex];
        const float top = q.m_aafPos[0][1];
        const float height = q.m_aafPos[1][1] - top;
        if (height <= 0.0f) return NOT_FOUND;
        // The race-number string for this row: the strings carry no row/column tag,
        // so find the one whose X sits inside the plate's horizontal span.
        const float left = q.m_aafPos[0][0], right = q.m_aafPos[2][0];
        const float fontSize = getScaledDimensions().fontSize;
        for (const auto& str : m_strings) {
            const float sx = str.m_afPos[0], sy = str.m_afPos[1];
            if (sx < left || sx > right) continue;
            if (sy < top - height || sy > top + height * 2.0f) continue;
            return ((sy + fontSize * 0.5f) - (top + height * 0.5f)) / height;
        }
        return NOT_FOUND;
    }
    return NOT_FOUND;
}
#endif

void StandingsHud::setBrandMarkQuad(SPluginQuad_t& quad, float x, float y, const PlateGeometry& pg) {
    m_iconCache.ensureInitialized();
    if (m_iconCache.caretUp > 0) {
        // PIXEL-SQUARE, centred on the triangle's slot -- NOT stretched to fill it.
        // caret-up.tga is square art, so filling a 0.85-char x 0.7-plate rect scales
        // its two axes differently and thickens its outline on one of them.
        //
        // Drawing it square costs nothing in silhouette, which is why this is the fix
        // rather than a compromise: the icon's ink is 64x41 inside its 64x64 texture,
        // so once rotated the ink is 41/64 of the quad wide -- 9.1 x 14.2px at the
        // triangle's height, against the triangle's own 9.0 x 14.2. Centring then puts
        // that ink within a pixel of where the triangle's was, so the proportions
        // PlateGeometry's comments tune still hold and the column budget is unchanged.
        // The QUAD is wider than its ink (the texture's transparent margin turns
        // horizontal when rotated), which is exactly why it must be centred and not
        // left-aligned like the triangle.
        const float side = pg.arrowHeight;
        const float w = side / PluginConstants::UI_ASPECT_RATIO;
        setQuadPositionsRotatedCW(quad, x + (pg.brandStripWidth - w) * 0.5f, y, w, side);
        quad.m_iSprite = m_iconCache.caretUp;
        return;
    }
    // No caret in the icon set: the hand-built triangle, the same silhouette without
    // the icon set's styling.
    setQuadPositionsArrowRight(quad, x, y, pg.brandStripWidth, pg.arrowHeight);
    quad.m_iSprite = PluginConstants::SpriteIndex::SOLID_COLOR;
}

float StandingsHud::getColumnTextX(uint8_t columnIndex, float columnPosition, float fontSize, bool isPlaceholder, bool gapRightAlign) const {
    if (isPlaceholder) return columnPosition;
    float charW = PluginUtils::calculateMonospaceTextWidth(1, fontSize);
    if (columnIndex == COL_IDX_POS) {
        // 2-char content field: center (classic) or right edge (modern). A rank is a
        // number, so it right-aligns in the modern layout to stack place values.
        return columnPosition + charW * (m_bClassicLayout ? 1.0f : 2.0f);
    }
    if (columnIndex == COL_IDX_RACENUM) {
        // Classic: right edge of 3-char field. Modern: center of 4-char plate.
        return columnPosition + charW * (m_bClassicLayout ? 3.0f : 2.0f);
    }
    if (columnIndex == COL_IDX_TRACKED) {
        // Status icon: centre of the 2-char content field, like the classic-layout
        // position above. COL_TRACKED_WIDTH is 3 = 2 content + 1 trailing spacing,
        // the same shape every other column uses, so the centre is 1 char in.
        //
        // Not a quarter of the FULL column width (0.75 char): that centres it on
        // nothing -- a quarter-char left of where it belongs, measured against a
        // width that includes the spacing the column does not draw in.
        return columnPosition + charW;
    }
    if (columnIndex == COL_IDX_POSGAIN) {
        // Caret + count render as a left-aligned group: the caret sits ~0.9 char in (see
        // renderRiderRow) and the count is left-aligned at ~1.5 char, just right of it. So
        // every row's carets and number left-edges line up, and a 2-digit count ends near
        // ~3.5 char — clear of the 4-char column edge and the # plate beyond it.
        return columnPosition + charW * 1.5f;
    }
    if (columnIndex == COL_IDX_BEST_LAP) {
        // Lap times right-align to the content edge so the fractional seconds line up
        // regardless of minute presence (sub-minute vs M:SS.mmm laps), like the gap column.
        return columnPosition + charW * (COL_BEST_LAP_WIDTH - 1);
    }
    if (columnIndex == COL_IDX_LAST_LAP) {
        // Same right-alignment as the best-lap column (identical M:SS.mmm format).
        return columnPosition + charW * (COL_LAST_LAP_WIDTH - 1);
    }
    if (columnIndex == COL_IDX_GAP && gapRightAlign) {
        // Gap column right-aligns to the content edge (numeric values and labels alike).
        return columnPosition + charW * (COL_GAP_WIDTH - 1);
    }
    if (columnIndex == COL_IDX_PENALTY) {
        // Penalty values ("+5s" / "-") right-align to the content edge.
        return columnPosition + charW * (COL_PENALTY_WIDTH - 1);
    }
    return columnPosition;
}

const char* StandingsHud::getColumnHeaderLabel(uint8_t columnIndex) {
    switch (columnIndex) {
        case COL_IDX_POS:      return "P";
        case COL_IDX_POSGAIN:  return "+/-";
        case COL_IDX_RACENUM:  return "#";
        case COL_IDX_NAME:     return TR("Name");
        case COL_IDX_CATEGORY: return TR("Class");
        case COL_IDX_BIKE:     return TR("Bike");
        case COL_IDX_BEST_LAP: return TR("Best");
        case COL_IDX_LAST_LAP: return TR("Last");
        case COL_IDX_GAP:      return TR("Gap");
        case COL_IDX_PENALTY:  return TR("Pen");
        default:               return "";
    }
}

float StandingsHud::gapTenthsShift(float fontSize) const {
    // The digits font's figures share one width (the shipped fonts are normalised)
    return AssetManager::getInstance().textWidth(this->getFont(FontCategory::DIGITS), "0", fontSize) *
           static_cast<float>(PluginUtils::TIME_DIFF_TENTHS_HIDDEN);
}

float StandingsHud::getColumnHeaderTextX(uint8_t columnIndex, float columnPosition, float fontSize, int* outJustify) const {
    // Headers right-align with the gap column the same way data values do.
    bool gapRightAlign = (columnIndex == COL_IDX_GAP);
    float textX = getColumnTextX(columnIndex, columnPosition, fontSize, false, gapRightAlign);
    if (outJustify) {
        int justify = Justify::LEFT;
        if (columnIndex == COL_IDX_POS) {
            justify = m_bClassicLayout ? Justify::CENTER : Justify::RIGHT;
        } else if (columnIndex == COL_IDX_POSGAIN) {
            justify = Justify::CENTER;
        } else if (columnIndex == COL_IDX_RACENUM) {
            justify = m_bClassicLayout ? Justify::RIGHT : Justify::CENTER;
        } else if (gapRightAlign || columnIndex == COL_IDX_PENALTY || columnIndex == COL_IDX_BEST_LAP
                   || columnIndex == COL_IDX_LAST_LAP) {
            justify = Justify::RIGHT;
        }
        *outJustify = justify;
    }
    return textX;
}

// NOLINTNEXTLINE(readability-function-size,readability-function-cognitive-complexity): predates the cap; split it, never grow it
void StandingsHud::renderRiderRow(const DisplayEntry& entry, bool isPlaceholder, float currentY, const ScaledDimensions& dim, int rowIndex) {

    const char* placeholder = Placeholders::GENERIC;

    // Determine text color
    unsigned long textColor = this->getColor(ColorSlot::PRIMARY);
    unsigned long mutedColor = this->getColor(ColorSlot::MUTED);
    // Track non-participant (DNS/DSQ/RETIRED) state by rider state, not by comparing
    // the resolved color to muted: a palette may set primary==muted, which would make
    // every rider read as "muted" and suppress the accent/podium/gap styling below.
    bool isMutedRider = false;
    if (!isPlaceholder) {
        using namespace PluginConstants::RiderState;
        if (entry.state == DNS || entry.state == DSQ || entry.state == RETIRED) {
            textColor = this->getColor(ColorSlot::MUTED);
            isMutedRider = true;
        }
    }

    // Table-driven rendering - loop only through enabled columns
    for (const auto& col : m_columnTable) {
        // Special handling for TRACKED column - render sprite instead of text
        if (col.columnIndex == COL_IDX_TRACKED) {
            // Only render tracked/hazard indicator for non-placeholder rows with valid race number
            if (!isPlaceholder && entry.raceNum > 0) {
                const PluginData& pluginData = PluginData::getInstance();

                // No status icons for non-participating riders (DNS/Retired/DSQ)
                bool isNonParticipant = (entry.state == static_cast<int>(Unified::EntryState::DNS) ||
                                         entry.state == static_cast<int>(Unified::EntryState::Retired) ||
                                         entry.state == static_cast<int>(Unified::EntryState::DSQ));

                const Status status = isNonParticipant ? Status{}
                    : statusFor(entry.raceNum, entry.state, entry.isFinishedRace || entry.sessionFinished);
                const RiderFlagIcons::Icon icon = statusIcon(status);
                int spriteIndex = icon.sprite;
                unsigned long spriteColor = icon.color;
                if (status.mark == StatusMark::None && !isNonParticipant) {
                    // Fall back to tracked rider icon
                    const RaceEntryData* raceEntry = pluginData.getRaceEntry(entry.raceNum);
                    if (raceEntry) {
                        const TrackedRidersManager& trackedMgr = TrackedRidersManager::getInstance();
                        const TrackedRiderConfig* trackedConfig = trackedMgr.getTrackedRider(raceEntry->name);
                        if (trackedConfig) {
                            spriteIndex = AssetManager::getInstance().iconSpriteForShape(trackedConfig->shapeIndex);
                            spriteColor = trackedConfig->color;
                        }
                    }
                }

                if (spriteIndex > 0) {
                    // Render icon sprite (tracked or hazard), sized as a FRACTION OF
                    // THE ROW FONT -- the rule the title identity icon follows
                    // (m_titleIconSize = fontSize * titleIconSize) -- so raising
                    // uiFontSize grows the flag with the row instead of leaving it
                    // behind. dim.fontSize carries m_fScale, so the HUD's own scale
                    // still applies.
                    float spriteHalfSize = dim.fontSize * STATUS_ICON_HALF_RATIO;

                    float spriteCenterX = getColumnTextX(COL_IDX_TRACKED, col.position, dim.fontSize, false, false);
                    float spriteCenterY = currentY + dim.lineHeightNormal * 0.5f;
                    float spriteHalfWidth = spriteHalfSize / UI_ASPECT_RATIO;

                    SPluginQuad_t sprite;
                    float x = spriteCenterX, y = spriteCenterY;
                    applyOffset(x, y);
                    sprite.m_aafPos[0][0] = x - spriteHalfWidth;  // Top-left
                    sprite.m_aafPos[0][1] = y - spriteHalfSize;
                    sprite.m_aafPos[1][0] = x - spriteHalfWidth;  // Bottom-left
                    sprite.m_aafPos[1][1] = y + spriteHalfSize;
                    sprite.m_aafPos[2][0] = x + spriteHalfWidth;  // Bottom-right
                    sprite.m_aafPos[2][1] = y + spriteHalfSize;
                    sprite.m_aafPos[3][0] = x + spriteHalfWidth;  // Top-right
                    sprite.m_aafPos[3][1] = y - spriteHalfSize;
                    sprite.m_iSprite = spriteIndex;
                    sprite.m_ulColor = spriteColor;

                    // Track the quad index for position updates in rebuildLayout
                    m_trackedIconQuads.push_back({m_quads.size(), rowIndex});
                    m_quads.push_back(sprite);
                    shadowLastIcon();
                }
            }
            continue;  // Skip text rendering for tracked column
        }

        // Positions-gained/lost column emits a caret sprite (up = gained, flipped down =
        // lost) alongside the count text. The count is rendered by the normal text path
        // below, so this only adds the sprite and falls through (no 'continue').
        if (col.columnIndex == COL_IDX_POSGAIN && !isPlaceholder && !isMutedRider &&
                entry.hasPosDelta && entry.posDelta != 0) {
            m_iconCache.ensureInitialized();
            if (m_iconCache.caretUp > 0) {
                bool down = (entry.posDelta < 0);
                // Smaller than the status-flag icons: caret-up.tga is a solid filled
                // triangle, so it reads chunkier than a flag at the same size. Same
                // font-relative rule as those (see STATUS_ICON_HALF_RATIO) -- the two
                // are stated as one ratio apart, so they cannot drift when either moves.
                float spriteHalfSize = dim.fontSize * POSGAIN_ICON_HALF_RATIO;
                float spriteHalfWidth = spriteHalfSize / UI_ASPECT_RATIO;
                float charW = PluginUtils::calculateMonospaceTextWidth(1, dim.fontSize);
                float spriteCenterX = col.position + charW * 0.9f;
                float spriteCenterY = currentY + dim.lineHeightNormal * 0.5f;

                SPluginQuad_t sprite;
                float x = spriteCenterX, y = spriteCenterY;
                applyOffset(x, y);
                // Down = 180° rotation of the up caret (negate both axes), NOT a vertical
                // flip: a flip reverses the vertex winding and the engine back-face-culls
                // non-CCW quads, so the sprite would never draw.
                float sx = down ? -spriteHalfWidth : spriteHalfWidth;
                float sy = down ? -spriteHalfSize  : spriteHalfSize;
                sprite.m_aafPos[0][0] = x - sx; sprite.m_aafPos[0][1] = y - sy;  // Top-left
                sprite.m_aafPos[1][0] = x - sx; sprite.m_aafPos[1][1] = y + sy;  // Bottom-left
                sprite.m_aafPos[2][0] = x + sx; sprite.m_aafPos[2][1] = y + sy;  // Bottom-right
                sprite.m_aafPos[3][0] = x + sx; sprite.m_aafPos[3][1] = y - sy;  // Top-right
                sprite.m_iSprite = m_iconCache.caretUp;
                sprite.m_ulColor = (entry.posDelta > 0) ? this->getColor(ColorSlot::POSITIVE)
                                                        : this->getColor(ColorSlot::NEGATIVE);
                m_posGainIconQuads.push_back({m_quads.size(), rowIndex, down});
                m_quads.push_back(sprite);
                shadowLastIcon();
            }
        }

        const char* text;

        if (isPlaceholder) {
            text = col.useEmptyForPlaceholder ? "" : placeholder;
        } else {
            // Select data field based on column index (TRACKED handled above as sprite)
            switch (col.columnIndex) {
                case COL_IDX_POS:         text = entry.formattedPosition; break;
                case COL_IDX_POSGAIN:     text = isMutedRider ? "" : entry.formattedPosDelta; break;
                case COL_IDX_RACENUM:     text = entry.formattedRaceNum; break;
                case COL_IDX_NAME:        text = entry.name; break;
                case COL_IDX_CATEGORY:    text = entry.category; break;
                case COL_IDX_BIKE:        text = entry.bikeShortName; break;
                case COL_IDX_PENALTY:     text = entry.formattedPenalty; break;
                case COL_IDX_BEST_LAP:    text = entry.formattedLapTime; break;
                case COL_IDX_LAST_LAP:    text = entry.formattedLastLap; break;
                case COL_IDX_GAP:         text = entry.formattedGap; break;
                default: text = ""; break;
            }
        }

        // Use podium colors for position column (P1/P2/P3), tertiary for others
        // Skip for non-participants (DNS/DSQ/RET) — they use muted for all columns
        unsigned long columnColor = textColor;

        // Fallback player/spectated rider marker: tint their NAME with the accent
        // color. Only used when the full-row highlight is disabled via INI; with
        // the highlight on (the default) the row background marks the player and
        // the name stays primary.
        if (col.columnIndex == COL_IDX_NAME && !isPlaceholder && rowIndex == m_cachedPlayerIndex
                && !isMutedRider && !m_bPlayerRowHighlight) {
            columnColor = this->getColor(ColorSlot::ACCENT);
        }

        if (col.columnIndex == COL_IDX_POS && !isPlaceholder && entry.position > 0 && !isMutedRider) {
            if (entry.position == Position::FIRST) {
                columnColor = PodiumColors::GOLD;
            } else if (entry.position == Position::SECOND) {
                columnColor = PodiumColors::SILVER;
            } else if (entry.position == Position::THIRD) {
                columnColor = PodiumColors::BRONZE;
            } else {
                columnColor = this->getColor(ColorSlot::TERTIARY);
            }
        }
        // Race number text color: dark on plate background (modern), or secondary in
        // classic. Muted riders (DNS/DSQ/RET) keep the muted color in classic so the
        // whole row dims; in modern the plate itself is muted, so the number stays
        // dark-on-plate for contrast.
        if (col.columnIndex == COL_IDX_RACENUM && !isPlaceholder) {
            if (!m_bClassicLayout) {
                columnColor = this->getColor(ColorSlot::BACKGROUND);
                // White number on a dark custom plate (e.g. black) so it stays
                // legible. The tracked colour drives the plate whenever the
                // rider isn't muted (it beats the podium plates), so flip the
                // number to light whenever that tracked plate is dark.
                bool plateUsesTracked = !isMutedRider && entry.trackedColor != 0;
                if (plateUsesTracked && PluginUtils::isColorDark(entry.trackedColor)) {
                    columnColor = this->getColor(ColorSlot::PRIMARY);
                }
            } else if (!isMutedRider) {
                columnColor = this->getColor(ColorSlot::SECONDARY);
            }
        } else if ((col.columnIndex == COL_IDX_BIKE || col.columnIndex == COL_IDX_CATEGORY) && !isPlaceholder && !isMutedRider) {
            columnColor = this->getColor(ColorSlot::SECONDARY);
        } else if (col.columnIndex == COL_IDX_PENALTY && !isPlaceholder && entry.penalty > 0) {
            columnColor = this->getColor(ColorSlot::WARNING);
        } else if (col.columnIndex == COL_IDX_POSGAIN && !isPlaceholder && !isMutedRider && entry.hasPosDelta) {
            // Gained = positive color, lost = negative. Held (delta 0) renders an
            // empty cell.
            if (entry.posDelta > 0)      columnColor = this->getColor(ColorSlot::POSITIVE);
            else if (entry.posDelta < 0) columnColor = this->getColor(ColorSlot::NEGATIVE);
        }

        // Use muted color for placeholder values
        if (strcmp(text, placeholder) == 0 || strcmp(text, Placeholders::NOT_AVAILABLE) == 0) {
            columnColor = mutedColor;
        }

        // Gap column styling based on GapStyle enum (skip for non-participants, they use muted)
        if (col.columnIndex == COL_IDX_GAP && !isPlaceholder &&
            !isMutedRider && strcmp(text, Placeholders::GENERIC) != 0) {
            if (entry.gapColorOverride != 0) {
                // Adjacent mode coloring takes priority (NEGATIVE for the rider ahead, POSITIVE for the one behind)
                columnColor = entry.gapColorOverride;
            } else {
                switch (entry.gapStyle) {
                    case DisplayEntry::GapStyle::LABEL: columnColor = this->getColor(ColorSlot::TERTIARY); break;
                    case DisplayEntry::GapStyle::LIVE:  columnColor = this->getColor(ColorSlot::SECONDARY); break;
                    default: break;  // OFFICIAL keeps primary
                }
            }
        }

        // Last-lap column: hidden faster/slower coding vs the player's last lap (INI-only,
        // m_bLastLapColorCode). The override is only set for real times on non-player rows,
        // so a 0 override leaves the default/muted color untouched.
        if (col.columnIndex == COL_IDX_LAST_LAP && !isPlaceholder && !isMutedRider &&
            entry.lastLapColorOverride != 0) {
            columnColor = entry.lastLapColorOverride;
        }

        // Digits font for numeric columns (position, race number, gain/loss count, penalty, best/last lap,
        // gap), matching how every other HUD draws these values; text gap labels use normal font
        bool isTextGapLabel = (col.columnIndex == COL_IDX_GAP && !isPlaceholder && entry.gapStyle == DisplayEntry::GapStyle::LABEL && text[0] != '\0' && !isdigit(static_cast<unsigned char>(text[0])));
        // The plate number uses TITLE, matching how real broadcast graphics set a
        // number plate (the shipped title face is italic, like the plates themselves).
        // Only in the modern layout: classic has no plate, so the number is just
        // another numeric column and takes the digits font.
        bool isPlateNumber = (col.columnIndex == COL_IDX_RACENUM && !isPlaceholder && !m_bClassicLayout);
        int font;
        if (isPlateNumber) {
            font = this->getFont(FontCategory::TITLE);
        } else if (col.columnIndex == COL_IDX_POS || col.columnIndex == COL_IDX_RACENUM
                   || col.columnIndex == COL_IDX_POSGAIN
                   || col.columnIndex == COL_IDX_PENALTY
                   || col.columnIndex == COL_IDX_BEST_LAP || col.columnIndex == COL_IDX_LAST_LAP
                   || (col.columnIndex == COL_IDX_GAP && !isTextGapLabel)) {
            font = this->getFont(FontCategory::DIGITS);
        } else {
            font = this->getFont(FontCategory::NORMAL);
        }

        // Column alignment differs by layout/content.
        //   Modern:  position right-aligned,  race number centered on the plate.
        //   Classic: position centered,       race number right-aligned (no plate).
        //   PosGain: caret+count group left-aligned (see getColumnTextX).
        //   Best:    right-aligned (lap times line up by fractional seconds).
        //   Gap:     right-aligned (numeric values and text labels alike).
        //   Penalty: right-aligned ("+5s" / "-").
        // X anchor comes from getColumnTextX so the drag fast path stays in sync.
        bool gapRightAlign = (col.columnIndex == COL_IDX_GAP && !isPlaceholder);
        float textX = getColumnTextX(col.columnIndex, col.position, dim.fontSize, isPlaceholder, gapRightAlign);
        // A live gap in tenths ends where its thousandths would: the figures
        // stay put when the row freezes on the full gap and back
        if (gapRightAlign && entry.gapTenths) textX -= gapTenthsShift(dim.fontSize);
        int justify = static_cast<int>(col.justify);
        if (!isPlaceholder) {
            if (col.columnIndex == COL_IDX_POS) {
                justify = m_bClassicLayout ? Justify::CENTER : Justify::RIGHT;
            } else if (col.columnIndex == COL_IDX_RACENUM) {
                justify = m_bClassicLayout ? Justify::RIGHT : Justify::CENTER;
            } else if (gapRightAlign || col.columnIndex == COL_IDX_PENALTY || col.columnIndex == COL_IDX_BEST_LAP
                       || col.columnIndex == COL_IDX_LAST_LAP) {
                justify = Justify::RIGHT;
            }
        }
        bool skipShadow = (col.columnIndex == COL_IDX_RACENUM && !isPlaceholder && !m_bClassicLayout);
        addString(text, textX, currentY, justify, font, columnColor, dim.fontSize, skipShadow);
    }
}

void StandingsHud::DisplayEntry::updateFormattedStrings() {
    hasBestLap = (bestLap > 0);
    hasLastLap = (lastLap > 0);

    if (position > 0) {
        snprintf(formattedPosition, sizeof(formattedPosition), "%d", position);
    }
    else {
        strcpy_s(formattedPosition, sizeof(formattedPosition), Placeholders::GENERIC);
    }

    // Positions gained/lost: caret shows direction, so the count is the absolute value.
    // No change (held position) or no reference yet → leave the cell blank rather than a
    // placeholder; only actual gains/losses get a caret + count. (Muted DNS/DSQ/RET riders
    // also render an empty cell — see the isMutedRider branch in renderRiderRow — since a
    // stale gain/loss for a rider who has quit is misleading.)
    // Blank is an empty string the column still emits via addString("") — see addString's
    // contract; it must stay one string per column for the drag fast-path index sync.
    if (hasPosDelta && posDelta != 0) {
        snprintf(formattedPosDelta, sizeof(formattedPosDelta), "%d", posDelta < 0 ? -posDelta : posDelta);
    } else {
        formattedPosDelta[0] = '\0';
    }
}

void StandingsHud::addDisplayEntries(int startIdx, int endIdx, int positionBase,
                                     const std::vector<int>& classificationOrder, const PluginData& pluginData) {
    const PluginData& pd = PluginData::getInstance();
    int displayRaceNum = pd.getDisplayRaceNum();

    for (int i = startIdx; i <= endIdx && i < static_cast<int>(classificationOrder.size()); ++i) {
        int raceNum = classificationOrder[i];
        const RaceEntryData* entry = pluginData.getRaceEntry(raceNum);
        const StandingsData* standing = pluginData.getStanding(raceNum);

        if (entry) {
            if (raceNum == displayRaceNum) {
                m_cachedPlayerIndex = static_cast<int>(m_displayEntries.size());
            }

            DisplayEntry displayEntry = DisplayEntry::fromRaceEntry(*entry, standing);
            displayEntry.position = positionBase + (i - startIdx);

            // Last lap from the per-rider lap log (newest entry). The game's classification
            // doesn't expose last lap (only best), so it comes from the lap log we build from
            // RaceLap events. Cuts are included on purpose (this column is for race awareness):
            // race-invalid laps keep their real time and are shown; practice-invalid laps come
            // through as 0 and simply render no time.
            const std::deque<LapLogEntry>* riderLog = pluginData.getLapLog(raceNum);
            if (riderLog && !riderLog->empty()) {
                displayEntry.lastLap = (*riderLog)[0].lapTime;
            }

            // Positions gained/lost, measured against the reference for the selected mode.
            // Both ends use the official classification position so the delta is independent
            // of DNS-filter display toggles. References only exist during a race, so this is
            // empty in non-race sessions. RACE_START silently falls back to the last-S/F
            // reference when we joined mid-race (no grid snapshot), so a joiner still sees
            // useful per-lap movement instead of a blank column.
            int refPos = -1;
            switch (m_posGainMode) {
                case PosGainMode::RACE_START:
                    refPos = pd.getRaceStartPosition(raceNum);
                    if (refPos <= 0) refPos = pd.getSfReferencePosition(raceNum);
                    break;
                case PosGainMode::LAST_SF:
                    refPos = pd.getSfReferencePosition(raceNum);
                    break;
                case PosGainMode::LAST_SPLIT:
                    refPos = pd.getSplitReferencePosition(raceNum);
                    break;
                default:
                    break;  // OFF: column not shown
            }
            int curPos = pluginData.getPositionForRaceNum(raceNum);
            // With the live order shown, the rows a rider has moved live, so the
            // count agrees with the position on their row.
            if (PluginData::getInstance().getRunningOrder().isLive() && curPos > 0) {
                curPos += displayEntry.position - pluginData.getDisplayPositionForRaceNum(raceNum);
            }
            if (refPos > 0 && curPos > 0) {
                displayEntry.posDelta = refPos - curPos;
                displayEntry.hasPosDelta = true;
            }

            m_displayEntries.push_back(displayEntry);
        }
    }
}

void StandingsHud::buildColumnTable() {
    m_columnTable.clear();
    m_cachedBackgroundWidth = 0;

    // Build table of enabled columns only (POSGAIN sits between POS and RACENUM in layout)
    // Column indices: 0=TRACKED, 1=POS, 8=POSGAIN, 2=RACENUM, 3=NAME, 10=CATEGORY, 4=BIKE, 5=BEST_LAP, 9=LAST_LAP, 6=GAP, 7=PENALTY
    struct ColumnSpec {
        uint32_t flag;
        uint8_t index;
        float position;
        uint8_t justify;
        bool useEmpty;
        int width;
    };

    // useEmpty: all placeholder rows render empty strings (HUD background defines extent)
    const ColumnSpec specs[] = {
        {COL_TRACKED, COL_IDX_TRACKED, m_columns.tracked, Justify::LEFT, true, COL_TRACKED_WIDTH},
        {COL_POS, COL_IDX_POS, m_columns.pos, Justify::LEFT, true, COL_POS_WIDTH},
        {COL_POSGAIN, COL_IDX_POSGAIN, m_columns.posGain, Justify::LEFT, true, COL_POSGAIN_WIDTH},
        {COL_RACENUM, COL_IDX_RACENUM, m_columns.raceNum, Justify::LEFT, true, getRaceNumColumnWidth()},
        {COL_NAME, COL_IDX_NAME, m_columns.name, Justify::LEFT, true, getNameColumnWidth()},
        {COL_CATEGORY, COL_IDX_CATEGORY, m_columns.category, Justify::LEFT, true, COL_CATEGORY_WIDTH},
        {COL_BIKE, COL_IDX_BIKE, m_columns.bike, Justify::LEFT, true, COL_BIKE_WIDTH},
        {COL_BEST_LAP, COL_IDX_BEST_LAP, m_columns.bestLap, Justify::LEFT, true, COL_BEST_LAP_WIDTH},
        {COL_LAST_LAP, COL_IDX_LAST_LAP, m_columns.lastLap, Justify::LEFT, true, COL_LAST_LAP_WIDTH},
        {COL_GAP, COL_IDX_GAP, m_columns.gap, Justify::LEFT, true, COL_GAP_WIDTH},
        {COL_PENALTY, COL_IDX_PENALTY, m_columns.penalty, Justify::LEFT, true, COL_PENALTY_WIDTH}
    };

    for (const auto& spec : specs) {
        if (m_enabledColumns & spec.flag) {
            m_columnTable.push_back({spec.index, spec.position, spec.justify, spec.useEmpty});
            m_cachedBackgroundWidth += spec.width;
        }
    }
}

StandingsHud::HudDimensions StandingsHud::calculateHudDimensions(const ScaledDimensions& dim, int rowCount) const {
    // The caption band belongs to the plan; the session-info row is CONTENT (the
    // first row of the section), folded into titleHeight so every downstream
    // "titleHeight + headerHeight" offset keeps working unchanged.
    const float titleHeight = m_bShowSessionInfo ? dim.lineHeightNormal : 0.0f;
    const float headerHeight = m_bShowHeaders ? dim.lineHeightNormal : 0.0f;
    int actualRowCount = (rowCount >= 0) ? rowCount : m_displayRowCount;
    float totalRowsHeight = actualRowCount * dim.lineHeightNormal;

    PanelWant want;
    want.contentW = PluginUtils::calculateMonospaceTextWidth(getBackgroundWidthChars(), dim.fontSize);
    want.sectionH = { titleHeight + headerHeight + totalRowsHeight };
    want.captionW = planTitleWidth(dim, TR("Standings"), TitleTier::Large);
    want.tier = TitleTier::Large;
    PanelPlan& plan = planPanel(dim, want);
    // Placed here (not only at addPlanBackground) so the fast path reads
    // absolute positions from the same plan the build used.
    plan.x0 = START_X;
    plan.y0 = START_Y;

    return HudDimensions{ plan, plan.width(), plan.height(), titleHeight, headerHeight,
                          plan.contentX(), plan.contentY() };
}

StandingsHud::StandingsHud()
    : m_columns(START_X + layoutDefaults().panelPaddingX, m_fScale, m_enabledColumns)
{
    // One-time setup
    setDraggable(true);
    // Body card: this HUD's content is a block the theme can frame -- exactly what
    // a themed body card is for. Opt-in; see BaseHud::m_bContentCard.
    m_bContentCard = true;
    m_displayEntries.reserve(m_displayRowCount);  // Only build entries we display
    m_quads.reserve(1 + m_displayRowCount);       // Main background + row backgrounds
    m_strings.reserve(m_displayRowCount * 10);    // ~10 strings per entry (estimate for all columns)

    // Set texture base name for dynamic texture discovery
    setTextureBaseName("standings_hud");

    // Set all configurable defaults
    resetToDefaults();

    buildColumnTable();  // Build column table and cache width
    rebuildRenderData();
}

bool StandingsHud::handlesDataType(DataChangeType dataType) const {
    return dataType == DataChangeType::RaceEntries ||
        dataType == DataChangeType::Standings ||
        dataType == DataChangeType::SessionData ||  // Listen for session changes to update title
        dataType == DataChangeType::SpectateTarget ||
        dataType == DataChangeType::TrackedRiders;  // Rebuild when tracked riders change (color/shape)
}

int StandingsHud::getBackgroundWidthChars() const {
    return m_cachedBackgroundWidth;
}
