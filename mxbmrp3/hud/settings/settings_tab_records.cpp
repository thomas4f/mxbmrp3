// ============================================================================
// hud/settings/settings_tab_records.cpp
// Tab renderer for Records HUD settings
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../records_hud.h"
#include "../../core/color_config.h"
#include "../../core/platform_caps.h"
#include "../../core/plugin_constants.h"

// Static member function of SettingsHud - inherits friend access to RecordsHud
BaseHud* SettingsHud::renderTabRecords(SettingsLayoutContext& ctx) {
    RecordsHud* hud = ctx.parent->getRecordsHud();
    if (!hud) return nullptr;

    ctx.addTabTooltip("records");

    // === APPEARANCE SECTION ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);
    // === LAYOUT SECTION ===
    ctx.addSectionHeading(TR("Layout"));

    // Records come off the internet: with nothing to fetch with (no WinHTTP;
    // the browser build) the two fetch rows grey, like Steam without Steam
    // (core/platform_caps.h). The HUD's look stays editable.
    const bool online = PlatformCaps::has(PlatformCaps::Cap::Internet);

    // Auto-fetch toggle
    ctx.addToggleControl(TR("Auto-fetch"),
        SettingsHud::CycleControl::onOff([hud]() { return hud->m_bAutoFetch; }, [hud](bool on) {
            hud->m_bAutoFetch = on;
            // Switched on inside an event: fetch at once.
            if (on && hud->m_lastSessionTrackName[0] != '\0' &&
                hud->m_fetchState != RecordsHud::FetchState::FETCHING) {
                hud->startFetch();
            }
        }),
        online, "records.autofetch", online ? nullptr : PluginConstants::Placeholders::NOT_AVAILABLE,
        ColorConfig::getInstance().getMuted());

    // Provider control
    const char* providerName = TR("Unknown");
    switch (hud->m_provider) {
        case RecordsHud::DataProvider::CBR: providerName = TR("CBR"); break;
        case RecordsHud::DataProvider::MXB_RANKED: providerName = TR("MXB Ranked"); break;
        default: break;
    }
    static const char* const kProviderNames[] = { N_("CBR"), N_("MXB Ranked") };   // DataProvider order
    static_assert(sizeof(kProviderNames) / sizeof(kProviderNames[0]) ==
                  static_cast<size_t>(RecordsHud::DataProvider::COUNT), "one name per provider");
    ctx.addCycleControl(TR("Provider"), providerName,
        SettingsHud::CycleControl::enumMember(hud, &RecordsHud::m_provider,
            static_cast<int>(RecordsHud::DataProvider::COUNT), hud, kProviderNames),
        hud, online, false, "records.provider");

    // Rows count control: whole steps over [3, 30].
    char recordsValue[8];
    snprintf(recordsValue, sizeof(recordsValue), "%d", hud->m_recordsToShow);
    ctx.addSteppedControl(TR("Records to show"), recordsValue,
        SettingsHud::SteppedControl::intRange(&hud->m_recordsToShow, 1, 3, 30, hud),
        hud, true, false, "records.count");

    // === CONTENT SECTION ===
    // Core columns (Position, Rider, Bike, Lap time) are always shown
    ctx.addSectionHeading(TR("Content"));

    // Column-header row
    ctx.beginToggles(3);
    ctx.addToggleControl(TR("Column headers"),
        SettingsHud::CycleControl::boolMember(&hud->m_bShowHeaders, hud),
        true, "records.headers");

    // Sector columns (toggles all 3 sectors together)
    ctx.addToggleControl(TR("Sector times"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, RecordsHud::COL_SECTORS, hud), true, "records.col_sectors");

    ctx.addToggleControl(TR("Date recorded"),
        SettingsHud::CycleControl::bits(&hud->m_enabledColumns, RecordsHud::COL_DATE, hud), true, "records.col_date");
    ctx.endColumns();

    return hud;
}
