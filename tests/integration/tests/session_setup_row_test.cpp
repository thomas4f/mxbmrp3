// ============================================================================
// tests/integration/tests/session_setup_row_test.cpp
// The Session HUD's Bike and Setup rows (1.38.1, asked for by a player who
// wanted to see which setup is loaded).
//
// The game reports the setup only for YOUR bike, and only when you leave the
// pits (RunInit's m_szSetupFileName), in its raw file-name form: a saved setup
// arrives as ":Husk f", the stock one EMPTY -- both read off real RunInit
// records on Thomas's tapes. So the Setup row says:
//   - "-" (muted) until the first pit exit: not reported yet;
//   - "Default" in the warning colour for the stock (empty) setup -- empty is
//     NOT "not reported" once a RunInit has come;
//   - the name without the game's leading colon ("Husk f", not ":Husk f");
//   - "N/A" (muted) while another rider is shown: the game never reports
//     their setup, so it is structurally unavailable.
// The Bike row follows the shown rider: yours from the event, a spectated
// rider's from their race entry.
//
// Second case: every row is cut where the panel ends, by the text's drawn
// width in its font, not by a character count. Rows used to stop at 25
// characters (Format at 40), so a long name ended mid-panel while the row
// below ran on to the edge.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "assertions.h"

#include <string>
#include <vector>
#include <cmath>

static constexpr int RACE1 = 6;
static constexpr int ON_TRACK = 0, SPECTATE = 1;

// The Session HUD's row reading exactly `text`, by index (-1 if none).
static int sessionRow(PluginHost& host, const std::string& text) {
    const auto rows = host.hudStringRows(PluginHost::HUD_SESSION);
    for (size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].text == text) return static_cast<int>(i);
    }
    return -1;
}

static unsigned long rowColor(PluginHost& host, int index) {
    return host.stringColor("session_widget", index);
}

TEST_CASE("session HUD: Bike and Setup rows follow the shown rider and the reported setup") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\session_setup_row\\");
    host.setHudVisible("session_widget", true);   // off by default; both rows are on

    host.eventInit("TestTrack", "Alice", 1600.0f, 2, "Husqvarna FC 450");
    host.raceEvent("TestTrack");
    host.session(RACE1, /*numLaps=*/10);
    host.addEntry(10, "Alice", "Husqvarna FC 450");
    host.addEntry(22, "Bob", "KTM 450 SX-F");

    // Before the first pit exit: your bike, no setup reported yet.
    host.drawWithState(ON_TRACK);
    CHECK(sessionRow(host, "Husqvarna FC 450") >= 0);
    const int notYet = sessionRow(host, "-");
    CHECK(notYet >= 0);
    CHECK(sessionRow(host, "Default") < 0);

    // The stock setup arrives empty: Default, in a colour of its own (the warning).
    host.runInit(RACE1, 0, "");
    host.drawWithState(ON_TRACK);
    const int bike = sessionRow(host, "Husqvarna FC 450");
    const int stock = sessionRow(host, "Default");
    REQUIRE(bike >= 0);
    REQUIRE(stock >= 0);
    CHECK(sessionRow(host, "-") < 0);
    if (host.hasInkHooks()) CHECK(rowColor(host, stock) != rowColor(host, bike));

    // A saved setup: the name without the game's leading colon, in the bike's colour.
    host.runInit(RACE1, 0, ":Husk f");
    host.drawWithState(ON_TRACK);
    const int saved = sessionRow(host, "Husk f");
    REQUIRE(saved >= 0);
    CHECK(sessionRow(host, ":Husk f") < 0);
    CHECK(sessionRow(host, "Default") < 0);
    if (host.hasInkHooks()) CHECK(rowColor(host, saved) == rowColor(host, sessionRow(host, "Husqvarna FC 450")));

    // Watching Bob: his bike, and no setup -- the game reports only yours.
    const std::vector<std::pair<int, std::string>> grid = { { 10, "Alice" }, { 22, "Bob" } };
    host.spectateVehicles(grid, /*curSelection=*/1);
    host.drawWithState(SPECTATE);
    CHECK(sessionRow(host, "KTM 450 SX-F") >= 0);
    CHECK(sessionRow(host, "Husqvarna FC 450") < 0);
    CHECK(sessionRow(host, "N/A") >= 0);
    CHECK(sessionRow(host, "Husk f") < 0);

    // Back on yourself: your setup again.
    host.spectateVehicles(grid, /*curSelection=*/0);
    host.drawWithState(SPECTATE);
    CHECK(sessionRow(host, "Husqvarna FC 450") >= 0);
    CHECK(sessionRow(host, "Husk f") >= 0);

    host.shutdown();
}

TEST_CASE("session HUD: rows with the same room cut a long name at the same place, past the old 25") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\session_setup_row_cut\\");
    host.setHudVisible("session_widget", true);

    // 59 characters: longer than any row has room for, in any shipped font.
    const std::string longName = "Husqvarna FC 450 Rockstar Edition 2024 Factory Replica Bike";
    host.eventInit(longName.c_str(), "Alice", 1600.0f, 2, longName.c_str());
    host.raceEvent(longName.c_str());
    host.session(RACE1, /*numLaps=*/10);
    host.addEntry(10, "Alice", longName.c_str());
    host.drawWithState(ON_TRACK);

    // The Track and Bike rows: both cut prefixes of the same name.
    std::vector<std::string> cuts;
    for (const auto& r : host.hudStringRows(PluginHost::HUD_SESSION)) {
        if (!r.text.empty() && longName.rfind(r.text, 0) == 0 && r.text.size() > 4) cuts.push_back(r.text);
    }
    REQUIRE(cuts.size() == 2);
    CHECK(cuts[0] == cuts[1]);                 // same font, same room: same edge
    CHECK(cuts[0].size() < longName.size());   // cut...
    CHECK(cuts[0].size() > 25);                // ...past the old 25 characters

    // ...and AT the panel's edge: the cut text ends inside the card, and less
    // than one character's cell short of it -- a cut a letter later would run
    // out of the card. The card rect is the plan's, pre-offset; the panel quad
    // (the first drawn quad of the panel's size) gives the offset to the drawn
    // strings' space.
    PluginHost::QuadRect card, panel;
    REQUIRE(host.hudCardRect(PluginHost::HUD_SESSION, &card, &panel));
    double dx = 0.0;
    bool found = false;
    for (const auto& q : host.hudQuadRects(PluginHost::HUD_SESSION)) {
        if (std::abs((q.r - q.l) - (panel.r - panel.l)) < 1e-5 && std::abs((q.b - q.t) - (panel.b - panel.t)) < 1e-5) {
            dx = q.l - panel.l;
            found = true;
            break;
        }
    }
    REQUIRE(found);
    const double cardRight = card.r + dx;
    const auto rows = host.hudStringRows(PluginHost::HUD_SESSION);
    int checked = 0;
    for (size_t i = 0; i < rows.size(); ++i) {
        if (rows[i].text != cuts[0]) continue;
        const double end = rows[i].x + host.stringWidth("session_widget", static_cast<int>(i)) / 1e6;
        const double cell = host.stringSize("session_widget", static_cast<int>(i)) / 1e6 * 0.275;
        CHECK(end <= cardRight + 1e-6);
        CHECK(end > cardRight - 2.0 * cell);   // the content inset is under a cell; a letter is about one
        ++checked;
    }
    CHECK(checked == 2);

    host.shutdown();
}
