// ============================================================================
// hud/session_hud.cpp
// Session HUD - displays session info (server, track, format, weather)
// ============================================================================
#include "session_hud.h"
#include "../core/i18n.h"

#include <cstdio>
#include <cstring>
#include <algorithm>

#include "../diagnostics/logger.h"
#include "../diagnostics/timer.h"
#include "../core/plugin_utils.h"
#include "../core/color_config.h"
#include "../core/asset_manager.h"
#include "../core/ui_config.h"
#include "../core/setup_name.h"

using namespace PluginConstants;

SessionHud::SessionHud()
    : m_cachedSessionState(-1)
    , m_cachedSessionLength(-1)
    , m_cachedSessionNumLaps(-1)
    , m_cachedServerType(CACHE_UNINITIALIZED)
    , m_cachedMultiRider(false)
    , m_cachedConditions(-1)
    , m_cachedAirTemperature(-1.0f)
    , m_cachedTrackTemperature(-1.0f)
{
    m_cachedServerName[0] = '\0';
    // One-time setup
    setDraggable(true);
    // Body card: this HUD draws a content BLOCK under its title, which is what the
    // themed card frames. Opt-in; see BaseHud::m_bContentCard.
    m_bContentCard = true;
    m_strings.reserve(6);

    // Set texture base name for dynamic texture discovery
    setTextureBaseName("session_widget");  // Keep same texture for backwards compatibility

    // Set all configurable defaults
    resetToDefaults();

    rebuildRenderData();
}

bool SessionHud::handlesDataType(DataChangeType dataType) const {
    // RaceEntries + SpectateTarget for the Bike/Setup rows: the shown rider's
    // bike, and whether the setup is yours to show. Both are rare.
    return dataType == DataChangeType::SessionData || dataType == DataChangeType::RaceEntries ||
           dataType == DataChangeType::SpectateTarget;
}

void SessionHud::calculateIconQuadCorners(float x, float y, float fontSize, float corners[4][2]) const {
    float iconSize = fontSize * ICON_SIZE_FACTOR;
    float halfSize = iconSize / 2.0f;
    float halfWidth = halfSize / UI_ASPECT_RATIO;
    float iconCenterX = x + halfWidth;  // Left edge at x
    float iconCenterY = y + fontSize * 0.5f;  // Center vertically with text

    corners[0][0] = iconCenterX - halfWidth;  corners[0][1] = iconCenterY - halfSize;
    corners[1][0] = iconCenterX - halfWidth;  corners[1][1] = iconCenterY + halfSize;
    corners[2][0] = iconCenterX + halfWidth;  corners[2][1] = iconCenterY + halfSize;
    corners[3][0] = iconCenterX + halfWidth;  corners[3][1] = iconCenterY - halfSize;
}

float SessionHud::calculateContentHeight(const ScaledDimensions& dim) const {
    const PluginData& pluginData = PluginData::getInstance();
    const SessionData& sessionData = pluginData.getSessionData();

    // Server is the headline row: heading line height. The caption band is the
    // PLAN's, not a content term.
    float serverHeight = (m_enabledRows & ROW_SERVER) ? sectionHeadingRowHeight(dim) : 0.0f;
    float formatHeight = (m_enabledRows & ROW_FORMAT) ? dim.lineHeightNormal : 0.0f;
    float trackHeight = (m_enabledRows & ROW_TRACK) ? dim.lineHeightNormal : 0.0f;
    float weatherHeight = ((m_enabledRows & ROW_WEATHER) && sessionData.conditions >= 0) ? dim.lineHeightNormal : 0.0f;
    float bikeHeight = (m_enabledRows & ROW_BIKE) ? dim.lineHeightNormal : 0.0f;
    float setupHeight = (m_enabledRows & ROW_SETUP) ? dim.lineHeightNormal : 0.0f;

    return serverHeight + formatHeight + trackHeight + weatherHeight + bikeHeight + setupHeight;
}

void SessionHud::update() {
    // OPTIMIZATION: Skip processing when not visible
    if (!isVisibleAnySurface()) {
        clearDataDirty();
        clearLayoutDirty();
        return;
    }

    // Get session data
    const PluginData& pluginData = PluginData::getInstance();
    const SessionData& sessionData = pluginData.getSessionData();

    int sessionState = sessionData.sessionState;
    int sessionLength = sessionData.sessionLength;
    int sessionNumLaps = sessionData.sessionNumLaps;
    int serverType = sessionData.serverType;
    // The server label reads ">1 rider" (via serverLabel's riderCount) to show "Online"
    // when serverType is unknown (GP Bikes / KRP), so a rider joining/leaving must
    // invalidate this fingerprint - only the 1<->>1 boundary matters, so a bool suffices.
    bool multiRider = pluginData.getRaceEntries().size() > 1;

    // Check if any session data changed (session type/index is not fingerprinted
    // here: a change arrives as SessionData, which dirties this HUD - handlesDataType).
    if (sessionState != m_cachedSessionState ||
        sessionLength != m_cachedSessionLength || sessionNumLaps != m_cachedSessionNumLaps ||
        serverType != m_cachedServerType || multiRider != m_cachedMultiRider ||
        strcmp(sessionData.serverName, m_cachedServerName) != 0 ||
        sessionData.conditions != m_cachedConditions || sessionData.airTemperature != m_cachedAirTemperature ||
        sessionData.trackTemperature != m_cachedTrackTemperature) {
        setDataDirty();
    }

    // Check data dirty first (takes precedence)
    if (isDataDirty()) {
        rebuildAndRecord();
        m_cachedSessionState = sessionState;
        m_cachedSessionLength = sessionLength;
        m_cachedSessionNumLaps = sessionNumLaps;
        m_cachedServerType = serverType;
        m_cachedMultiRider = multiRider;
        strncpy_s(m_cachedServerName, sessionData.serverName, sizeof(m_cachedServerName) - 1);
        m_cachedConditions = sessionData.conditions;
        m_cachedAirTemperature = sessionData.airTemperature;
        m_cachedTrackTemperature = sessionData.trackTemperature;
        clearDataDirty();
        clearLayoutDirty();
    }
    else if (isLayoutDirty()) {
        rebuildLayout();
        clearLayoutDirty();
    }
}

void SessionHud::rebuildLayout() {
    // Fast path - only update positions (not colors/opacity)
    auto dim = getScaledDimensions();
    const PluginData& pluginData = PluginData::getInstance();
    const SessionData& sessionData = pluginData.getSessionData();

    float startX = 0.0f;
    float startY = 0.0f;

    // Geometry from the same plan the full rebuild uses.
    PanelWant want;
    want.contentW = PluginUtils::calculateMonospaceTextWidth(WidgetDimensions::SESSION_WIDTH, dim.fontSize);
    want.sectionH = { calculateContentHeight(dim) };
    want.captionW = planTitleWidth(dim, TR("Session"), TitleTier::Large);
    want.tier = TitleTier::Large;
    PanelPlan& plan = planPanel(dim, want);
    plan.x0 = startX; plan.y0 = startY;

    // Individual row heights for positioning (must match rebuildRenderData — the
    // server row is the section-heading row at the top).
    float serverHeight = (m_enabledRows & ROW_SERVER) ? sectionHeadingRowHeight(dim) : 0.0f;
    float formatHeight = (m_enabledRows & ROW_FORMAT) ? dim.lineHeightNormal : 0.0f;
    float trackHeight = (m_enabledRows & ROW_TRACK) ? dim.lineHeightNormal : 0.0f;

    // Set bounds for drag detection
    setBounds(startX, startY, startX + plan.width(), startY + plan.height());

    // Update background quad position
    updateBackgroundQuadPosition(startX, startY, plan.width(), plan.height());

    float contentStartX = plan.contentX();
    float currentY = plan.contentY();

    // Icon setup (must match rebuildRenderData). The server headline has no icon;
    // the remaining rows use a normal-size icon and indent.
    float iconTextGap = dim.paddingH * 0.3f;  // Small gap between icon and text
    float textOffset = m_bShowIcons
        ? (dim.fontSize * ICON_SIZE_FACTOR) / UI_ASPECT_RATIO + iconTextGap
        : 0.0f;

    // Helper lambda to reposition an icon quad (quadIndex counts from m_firstIconQuad)
    auto repositionIconQuad = [&](size_t quadIndex, float x, float y) {
        if (!m_bShowIcons) return;  // Skip if icons disabled
        if (quadIndex >= m_quads.size()) return;

        float corners[4][2];
        calculateIconQuadCorners(x, y, dim.fontSize, corners);

        // Apply offset to each corner and set quad positions
        SPluginQuad_t& quad = m_quads[quadIndex];
        for (int i = 0; i < 4; i++) {
            float cornerX = corners[i][0];
            float cornerY = corners[i][1];
            applyOffset(cornerX, cornerY);
            quad.m_aafPos[i][0] = cornerX;
            quad.m_aafPos[i][1] = cornerY;
        }
    };

    // Position strings and icon quads. Both index sequences must match the order
    // rebuildRenderData() emits in.
    int stringIndex = 0;
    size_t iconQuadIndex = static_cast<size_t>(m_firstIconQuad);

    // "Session" title. ALWAYS string 0 -- addPlanTitle emits an empty string when
    // the title is hidden, so the index does not shift with the toggle; only the row
    // advance does.
    if (positionString(stringIndex, plan.X(plan.g.captionX), planTitleY(plan))) {
        stringIndex++;
    }

    // Server section-heading row (no icon)
    if (m_enabledRows & ROW_SERVER) {
        if (positionString(stringIndex, contentStartX, currentY)) {
            stringIndex++;
        }
        currentY += serverHeight;
    }

    // Track name (normal font with icon) - directly under the server headline.
    // NOTE: order must match rebuildRenderData() (strings/icons positioned by index).
    if (m_enabledRows & ROW_TRACK) {
        repositionIconQuad(iconQuadIndex++, contentStartX, currentY);
        if (positionString(stringIndex, contentStartX + textOffset, currentY)) {
            stringIndex++;
        }
        currentY += trackHeight;
    }

    // Format + Session state (normal font with icon)
    if (m_enabledRows & ROW_FORMAT) {
        repositionIconQuad(iconQuadIndex++, contentStartX, currentY);
        if (positionString(stringIndex, contentStartX + textOffset, currentY)) {
            stringIndex++;
        }
        currentY += formatHeight;
    }

    // Weather row (conditions + temperature, with icon) - after format
    if ((m_enabledRows & ROW_WEATHER) && sessionData.conditions >= 0) {
        repositionIconQuad(iconQuadIndex++, contentStartX, currentY);
        if (positionString(stringIndex, contentStartX + textOffset, currentY)) {
            stringIndex++;
        }
        currentY += dim.lineHeightNormal;
    }

    // Bike, then Setup (with icons) - last, in this order
    for (uint32_t row : { static_cast<uint32_t>(ROW_BIKE), static_cast<uint32_t>(ROW_SETUP) }) {
        if (!(m_enabledRows & row)) continue;
        repositionIconQuad(iconQuadIndex++, contentStartX, currentY);
        if (positionString(stringIndex, contentStartX + textOffset, currentY)) {
            stringIndex++;
        }
        currentY += dim.lineHeightNormal;
    }
}

void SessionHud::rebuildRenderData() {
    // Clear render data
    clearStrings();
    m_quads.clear();

    auto dim = getScaledDimensions();

    // Get session data
    const PluginData& pluginData = PluginData::getInstance();
    const SessionData& sessionData = pluginData.getSessionData();

    float startX = 0.0f;
    float startY = 0.0f;

    // BOX-MODEL: the plan owns the panel box; the rows are one section.
    PanelWant want;
    want.contentW = PluginUtils::calculateMonospaceTextWidth(WidgetDimensions::SESSION_WIDTH, dim.fontSize);
    want.sectionH = { calculateContentHeight(dim) };
    want.captionW = planTitleWidth(dim, TR("Session"), TitleTier::Large);
    want.tier = TitleTier::Large;
    PanelPlan& plan = planPanel(dim, want);
    float backgroundWidth = plan.width();
    float backgroundHeight = plan.height();
    addPlanBackground(plan, startX, startY);

    // Individual row heights for positioning. The server row is the headline at
    // the top, so it uses the heading row height.
    float serverHeight = (m_enabledRows & ROW_SERVER) ? sectionHeadingRowHeight(dim) : 0.0f;
    float formatHeight = (m_enabledRows & ROW_FORMAT) ? dim.lineHeightNormal : 0.0f;
    float trackHeight = (m_enabledRows & ROW_TRACK) ? dim.lineHeightNormal : 0.0f;

    float contentStartX = plan.contentX();
    float currentY = plan.contentY();

    // Icon setup. All icon rows use the normal font size; the server headline has
    // no icon (flush-left). textOffset is the text indent past the icon (0 when
    // icons are off).
    float iconTextGap = dim.paddingH * 0.3f;  // Small gap between icon and text
    float textOffset = m_bShowIcons
        ? (dim.fontSize * ICON_SIZE_FACTOR) / UI_ASPECT_RATIO + iconTextGap
        : 0.0f;
    AssetManager& assetMgr = AssetManager::getInstance();

    // Get specific icons for each row type (only if icons enabled)
    int iconFormat = m_bShowIcons ? assetMgr.getIconSpriteIndex(FORMAT_ICON) : 0;      // Time/format
    int iconTrack = m_bShowIcons ? assetMgr.getIconSpriteIndex(TRACK_ICON) : 0;    // Track location
    int iconWeather = m_bShowIcons ? assetMgr.getIconSpriteIndex(WEATHER_ICON) : 0;  // Weather/temperature
    int iconBike = m_bShowIcons ? assetMgr.getIconSpriteIndex(BIKE_ICON) : 0;
    int iconSetup = m_bShowIcons ? assetMgr.getIconSpriteIndex(SETUP_ICON) : 0;

    // Use full opacity for text and icons
    unsigned long textColor = this->getColor(ColorSlot::PRIMARY);
    unsigned long iconColor = this->getColor(ColorSlot::PRIMARY);  // White icons to match text

    // Helper lambda to add an icon quad with a specific sprite (normal font size)
    auto addIconQuad = [&](float x, float y, int spriteIndex) {
        if (!m_bShowIcons) return;  // Skip if icons disabled
        if (spriteIndex <= 0) return;

        float corners[4][2];
        calculateIconQuadCorners(x, y, dim.fontSize, corners);

        SPluginQuad_t quad;
        for (int i = 0; i < 4; i++) {
            quad.m_aafPos[i][0] = corners[i][0];
            quad.m_aafPos[i][1] = corners[i][1];
            applyOffset(quad.m_aafPos[i][0], quad.m_aafPos[i][1]);
        }
        quad.m_iSprite = spriteIndex;
        quad.m_ulColor = iconColor;
        m_quads.push_back(quad);
        shadowLastIcon();
    };

    // Every row is cut where the panel ends, by the drawn width of its own text
    // in its own font (AssetManager::fitChars), not by a character count: a
    // count is a different width in every face -- 41 cells of a monospace
    // font, about 54 letters of a proportional one, 25 capital Ws of Open Sans
    // -- so no single number keeps every row to the same edge. Plain cut, no
    // ellipsis (PluginUtils::fitText's rule). Icon rows have the room after
    // their icon; the server headline, which has none, the whole row.
    const int rowFont = this->getFont(FontCategory::NORMAL);
    const float rowRoom = plan.contentRight() - (contentStartX + textOffset);
    char fitBuffer[128];
    auto cutToRoom = [&](const char* text, int font, float room) -> const char* {
        snprintf(fitBuffer, sizeof(fitBuffer), "%.*s", std::max(assetMgr.fitChars(font, text, room, dim.fontSize), 0), text);
        return fitBuffer;
    };

    // "Session" -- the HUD's OWN name, which is what a title is for. With the title
    // off, the server headline below is what a reader sees at the top and reads as
    // the panel's title: a piece of DATA standing in for the caption.
    //
    // UNCONDITIONAL, like every other HUD, rather than inside `if (m_bShowTitle)`.
    // addPlanTitle emits an empty string when the title is hidden -- which keeps
    // string index 0 stable for the layout fast path below -- and, crucially, emits
    // the BODY CARD either way. Gating the call would make switching the title off
    // also silently remove the card.
    addPlanTitle(plan, TR("Session"),
                 this->getColor(ColorSlot::PRIMARY));

    // Every quad pushed from here on is a row icon; the ones before it are the
    // panel's own furniture (background, title band, body card, title icon), and how
    // many of those there are depends on the theme. See m_firstIconQuad.
    m_firstIconQuad = static_cast<int>(m_quads.size());

    // Server row: headline at the top (server name online / "Testing" offline /
    // "Unknown"). Section-heading size, no icon (flush-left).
    if (m_enabledRows & ROW_SERVER) {
        // Shared label: name / "Testing" (solo) / "Online" / "Unknown" - see
        // PluginUtils::serverLabel. Rider count lets it read GP Bikes / KRP (no
        // serverType in their API) as "Online" once a real opponent is present.
        const char* serverText = PluginUtils::shownServerLabel(sessionData.serverType, sessionData.serverName,
            static_cast<int>(pluginData.getRaceEntries().size()));
        // A SECTION HEADING, at the same size as every other panel's -- see
        // BaseHud::addSectionHeading. At an h1's size the server name reads as the
        // caption; at normal size it reads as what it is, the heading of the block
        // below it, and the ordinary character budget fits.
        addSectionHeading(cutToRoom(serverText, this->getFont(FontCategory::TITLE), plan.contentW()),
                          contentStartX, currentY, dim);
        currentY += serverHeight;
    }

    // Track name, then format, then weather: DATA rows, in the NORMAL font, not the
    // TITLE font -- in the title font they are indistinguishable from the heading
    // above them, three italic rows where every other HUD reads as one heading over
    // plain data. A heading can only open a block if the block looks different from
    // it.
    if (m_enabledRows & ROW_TRACK) {
        addIconQuad(contentStartX, currentY, iconTrack);
        const bool hasTrack = sessionData.trackName[0] != '\0';
        const char* trackName = hasTrack ? sessionData.trackName : Placeholders::GENERIC;
        // Placeholder MUTED, as in every other panel.
        addString(cutToRoom(trackName, rowFont, rowRoom), contentStartX + textOffset, currentY, Justify::LEFT,
            rowFont,
            hasTrack ? textColor : this->getColor(ColorSlot::MUTED), dim.fontSize);
        currentY += trackHeight;
    }

    // Session + Format + State on one line (formatLine).
    if (m_enabledRows & ROW_FORMAT) {
        addIconQuad(contentStartX, currentY, iconFormat);
        char combinedBuffer[128];
        const bool formatIsPlaceholder = !formatLine(combinedBuffer, sizeof(combinedBuffer));
        // Placeholder MUTED when the line is nothing but the placeholder state.
        addString(cutToRoom(combinedBuffer, rowFont, rowRoom), contentStartX + textOffset, currentY, Justify::LEFT,
            rowFont,
            formatIsPlaceholder ? this->getColor(ColorSlot::MUTED) : textColor, dim.fontSize);
        currentY += formatHeight;
    }

    // Weather row (conditions + temperatures, with icon) - after format
    if ((m_enabledRows & ROW_WEATHER) && sessionData.conditions >= 0) {
        addIconQuad(contentStartX, currentY, iconWeather);

        char weatherBuffer[64];
        weatherLine(weatherBuffer, sizeof(weatherBuffer));

        addString(cutToRoom(weatherBuffer, rowFont, rowRoom), contentStartX + textOffset, currentY, Justify::LEFT,
            rowFont, textColor, dim.fontSize);
        currentY += dim.lineHeightNormal;
    }

    // Bike, then Setup
    auto addNameRow = [&](int icon, const RowText& row) {
        addIconQuad(contentStartX, currentY, icon);
        addString(cutToRoom(row.text, rowFont, rowRoom), contentStartX + textOffset, currentY, Justify::LEFT,
            rowFont, this->getColor(row.color), dim.fontSize);
        currentY += dim.lineHeightNormal;
    };
    if (m_enabledRows & ROW_BIKE) addNameRow(iconBike, bikeRow());
    if (m_enabledRows & ROW_SETUP) addNameRow(iconSetup, setupRow());

    // Set bounds for drag detection
    setBounds(startX, startY, startX + backgroundWidth, startY + backgroundHeight);
}

SessionHud::RowText SessionHud::bikeRow() {
    const PluginData& pd = PluginData::getInstance();
    const int shown = pd.getDisplayRaceNum();
    if (shown <= 0) return { Placeholders::GENERIC, ColorSlot::MUTED };
    // Yours from the event (known before the first pit exit); anyone else's
    // from their race entry.
    const char* bike = nullptr;
    if (shown == pd.getPlayerRaceNum()) {
        bike = pd.getSessionData().bikeName;
    } else if (const RaceEntryData* entry = pd.getRaceEntry(shown)) {
        bike = entry->bikeName;
    }
    if (!bike || bike[0] == '\0') return { Placeholders::GENERIC, ColorSlot::MUTED };
    return { bike, ColorSlot::PRIMARY };
}

SessionHud::RowText SessionHud::setupRow() {
    const PluginData& pd = PluginData::getInstance();
    const SessionData& sd = pd.getSessionData();
    const int shown = pd.getDisplayRaceNum();
    // Another rider shown: the game never reports their setup, so it is
    // structurally unavailable, not merely missing.
    if (shown > 0 && shown != pd.getPlayerRaceNum()) return { Placeholders::NOT_AVAILABLE, ColorSlot::MUTED };
    if (!sd.setupKnown) return { Placeholders::GENERIC, ColorSlot::MUTED };
    if (SetupName::isStock(sd.setupFileName)) return { TR("Default"), ColorSlot::WARNING };
    return { SetupName::shown(sd.setupFileName), ColorSlot::PRIMARY };
}

// Session + Format + State on one line: "Session (Format), State" - the Steam
// status / Friends Info / Discord detail line's shape, with the laps spelled out
// as the session clock does ("8:00 + 2 laps", not their "8:00 + 2L"). The session
// name is added only when online; offline it's already the server-row headline.
bool SessionHud::formatLine(char* out, size_t size) {
    const SessionData& sessionData = PluginData::getInstance().getSessionData();
    const char* stateString = I18n::trCached(PluginUtils::getSessionStateString(sessionData.sessionState));
    const char* sessionStateString = stateString ? stateString : Placeholders::GENERIC;

    const char* sessionStr = (sessionData.isOnline() && sessionData.session >= 0)
        ? I18n::trCached(PluginUtils::getSessionString(sessionData.eventType, sessionData.session)) : nullptr;

    // Shared helper: "8:00 + 2 laps" / "8:00" / "2 laps" / "".
    char formatBuffer[64];
    PluginUtils::formatSessionFormatWords(sessionData.sessionLength, sessionData.sessionNumLaps,
                                          formatBuffer, sizeof(formatBuffer), /*shown=*/true);

    // Head = "Session (Format)" (any piece optional).
    char head[96];
    head[0] = '\0';
    if (sessionStr && formatBuffer[0] != '\0')  snprintf(head, sizeof(head), "%s (%s)", sessionStr, formatBuffer);
    else if (sessionStr)                        snprintf(head, sizeof(head), "%s", sessionStr);
    else if (formatBuffer[0] != '\0')           snprintf(head, sizeof(head), "(%s)", formatBuffer);

    // Append ", State" (skip if it duplicates the session name).
    const bool showState = (!sessionStr || strcmp(sessionStr, sessionStateString) != 0);
    if (head[0] != '\0' && showState)  snprintf(out, size, "%s, %s", head, sessionStateString);
    else if (head[0] != '\0')          snprintf(out, size, "%s", head);
    else                               snprintf(out, size, "%s", sessionStateString);
    return head[0] != '\0' || stateString != nullptr;
}

// Conditions + temperatures, in the selected unit, rounded.
void SessionHud::weatherLine(char* out, size_t size) {
    const SessionData& sessionData = PluginData::getInstance().getSessionData();
    const char* conditionsStr = I18n::trCached(PluginUtils::getConditionsString(sessionData.conditions));
    // Note: -1.0f is the sentinel for "no data" in plugin_data_types.h
    const UiConfig& ui = UiConfig::getInstance();
    const char unitChar = (ui.getTemperatureUnit() == TemperatureUnit::FAHRENHEIT) ? 'F' : 'C';
    const bool hasAirTemp = (sessionData.airTemperature != -1.0f);
    const bool hasTrackTemp = (sessionData.trackTemperature != -1.0f);
    if (hasAirTemp && hasTrackTemp) {
        // Show both air and track temperature (GP Bikes, WRS, KRP)
        snprintf(out, size, "%s, %d / %d %c", conditionsStr,
                 ui.toDisplayTemperature(sessionData.airTemperature),
                 ui.toDisplayTemperature(sessionData.trackTemperature), unitChar);
    } else if (hasAirTemp) {
        // Only air temperature (MX Bikes)
        snprintf(out, size, "%s, %d %c", conditionsStr,
                 ui.toDisplayTemperature(sessionData.airTemperature), unitChar);
    } else {
        // No temperature data, just show conditions
        snprintf(out, size, "%s", conditionsStr);
    }
}

void SessionHud::resetToDefaults() {
    m_bVisible = false;  // Disabled by default
    m_bShowTitle = true;   // Captioned like every other full HUD -- see rebuildRenderData
    setTextureVariant(0);  // No texture by default
    m_fBackgroundOpacity = SettingsLimits::DEFAULT_OPACITY;
    setScale(1.0f);
    m_enabledRows = ROW_DEFAULT;  // Reset row visibility
    m_bShowIcons = true;  // Icons enabled by default
    setPosition(cellsX(1), cellsY(11));

    // Reset cached values to force rebuild on next update
    m_cachedSessionState = -1;
    m_cachedSessionLength = -1;
    m_cachedSessionNumLaps = -1;
    m_cachedServerType = CACHE_UNINITIALIZED;
    m_cachedMultiRider = false;
    m_cachedServerName[0] = '\0';
    m_cachedConditions = -1;
    m_cachedAirTemperature = -1.0f;
    m_cachedTrackTemperature = -1.0f;

    setDataDirty();
}
