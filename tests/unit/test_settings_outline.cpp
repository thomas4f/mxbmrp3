// ============================================================================
// tests/unit/test_settings_outline.cpp
// Unit tests for hud/settings/settings_outline.h -- a settings tab as a list of
// controls for MX Bikes HTML-UI: the ids an event addresses a row by, what a
// recording pass keeps, and the JSON description. The outline filled from real
// tabs and events applied through the menu are html_ui_test.cpp's (integration).
// ============================================================================
#include "doctest.h"

#include "hud/settings/settings_outline.h"

#include <set>
#include <string>

using SettingsOutline::Item;
using SettingsOutline::Kind;
using SettingsOutline::State;

TEST_CASE("settings outline: slug keeps letters, digits, dots and underscores") {
    CHECK(SettingsOutline::slug("Show title") == "show_title");
    CHECK(SettingsOutline::slug("  Gap: reference!  ") == "gap_reference");
    CHECK(SettingsOutline::slug("Standings.Visible") == "standings.visible");
    CHECK(SettingsOutline::slug("\xE9t\xE9") == "t");   // code-page letters drop out
    CHECK(SettingsOutline::slug("").empty());
}

TEST_CASE("settings outline: ids come from the tooltip id, else the label, and never repeat") {
    State s;
    s.begin();
    s.heading("Display");
    const int a = s.row("Opacity", "80%", "opacity", true, 0);
    const int b = s.row("Opacity", "80%", "opacity", true, 2);   // same id twice
    const int c = s.row("Show title", "On", nullptr, true, 4);
    s.toggle(c, true);
    const int d = s.row("Mode", "Full", nullptr, true, 6);
    s.choice(d, 0, 1, { "Compact", "Full" });
    s.button("Reset", nullptr, true, 8, true);
    s.note("Some text");
    s.end();

    REQUIRE(s.items.size() == 7);
    CHECK_FALSE(s.recording);
    CHECK(s.items[static_cast<size_t>(a)].id == "opacity");
    CHECK(s.items[static_cast<size_t>(b)].id == "opacity~2");
    CHECK(s.items[static_cast<size_t>(c)].id == "show_title");
    CHECK(s.items[static_cast<size_t>(c)].kind == Kind::Toggle);
    CHECK(s.items[static_cast<size_t>(d)].kind == Kind::Choice);
    CHECK(s.items[static_cast<size_t>(d)].value == 1);
    CHECK(s.items[5].id == "button.reset");
    CHECK(s.items[0].id == "heading.display");
    std::set<std::string> ids;
    for (const Item& it : s.items) CHECK(ids.insert(it.id).second);
    CHECK(s.find("opacity~2") == &s.items[static_cast<size_t>(b)]);
    CHECK(s.find("missing") == nullptr);
}

TEST_CASE("settings outline: nothing is kept outside a recording pass") {
    State s;
    s.heading("Display");
    s.note("text");
    CHECK(s.row("Opacity", "80%", "opacity", true, 0) == -1);
    s.button("Reset", nullptr, true, 2);
    s.link("Docs", "https://example.org", true, 3);
    CHECK(s.items.empty());
}

TEST_CASE("settings outline: a toggle without a region, a list of one, or a plain value is not interactive") {
    State s;
    s.begin();
    const int a = s.row("Show title", "On", "title", true);
    s.toggle(a, true);
    const int b = s.row("Mode", "Full", "mode", true, 0);
    s.choice(b, 0, 0, { "Full" });   // one entry: stays a plain value
    const int v = s.row("Status", "Connected", "status", true, 1);
    s.end();
    CHECK_FALSE(s.items[static_cast<size_t>(a)].enabled);
    CHECK(s.items[static_cast<size_t>(b)].kind == Kind::Value);
    CHECK(s.items[static_cast<size_t>(v)].kind == Kind::Value);
    const nlohmann::json d = nlohmann::json::parse(SettingsOutline::description(
        {}, "General", &s.items, nullptr, SettingsOutline::Profiles()));
    CHECK(d["items"][static_cast<size_t>(v)]["type"] == "stepper");
    CHECK(d["items"][static_cast<size_t>(v)]["enabled"] == false);
}

TEST_CASE("settings outline: a table cell is named by its row and column") {
    State s;
    s.begin();
    s.cellRow = "Gear";
    s.cellRowEnglish = "Gear";
    s.cellColumn = "Visible";
    const int v = s.row(nullptr, "On", "gear", true, 0);
    s.cellColumn = "Scale";
    const int sc = s.row(nullptr, "100%", "gear", true, 2);
    s.end();
    CHECK(s.items[static_cast<size_t>(v)].label == "Gear - Visible");
    CHECK(s.items[static_cast<size_t>(v)].id == "gear.gear.visible");
    CHECK(s.items[static_cast<size_t>(sc)].id == "gear.gear.scale");
}

TEST_CASE("settings outline: the description is HTML-UI's shape, in UTF-8") {
    State s;
    s.begin();
    const int t = s.row("Caf\xE9", "On", "cafe", true, 0);   // CP1252 e-acute
    s.toggle(t, true);
    const int c = s.row("Mode", "Full", "mode", false, 2);
    s.choice(c, 0, 1, { "Compact", "Full" });
    s.button("Reset", nullptr, true, 4, true);
    s.end();

    std::vector<SettingsOutline::Page> pages(1);
    pages[0].id = "General";
    pages[0].label = "General";
    pages[0].group = "Global";
    SettingsOutline::Profiles profiles;
    profiles.label = "Profile";
    profiles.names = { "Practice", "Race" };
    profiles.active = 1;
    const std::vector<std::string> tips = { "Tip", "", "" };

    const nlohmann::json pagesOnly =
        nlohmann::json::parse(SettingsOutline::description(pages, "General", nullptr, nullptr, profiles));
    CHECK_FALSE(pagesOnly.contains("items"));
    CHECK(pagesOnly["pages"][0]["group"] == "Global");
    CHECK(pagesOnly["profiles"]["active"] == 1);

    const nlohmann::json d =
        nlohmann::json::parse(SettingsOutline::description(pages, "General", &s.items, &tips, profiles));
    CHECK(d["page"] == "General");
    REQUIRE(d["items"].size() == 3);
    CHECK(d["items"][0]["type"] == "toggle");
    CHECK(d["items"][0]["label"] == "Caf\xC3\xA9");
    CHECK(d["items"][0]["value"] == true);
    CHECK(d["items"][0]["tooltip"] == "Tip");
    CHECK(d["items"][1]["type"] == "choice");
    CHECK(d["items"][1]["options"].size() == 2);
    CHECK(d["items"][1]["enabled"] == false);
    CHECK(d["items"][2]["type"] == "button");
    CHECK(d["items"][2]["confirm"].is_string());
    CHECK_FALSE(d["items"][2].contains("tooltip"));
}

TEST_CASE("settings outline: sliders, palettes, text, keys and the footer") {
    State s;
    s.begin();
    const int n = s.row("Opacity", "80%", "opacity", true, 0);
    s.number(n, 3, 0.8, 0.0, 1.0, 0.01);
    const int wide = s.row("RPM", "9000", "rpm", true, 2);
    s.number(wide, 4, 9000.0, 0.0, 20000.0, 1.0);   // 20000 positions: stays a plain value
    const int c = s.row("Tint", "Red", "tint", true, 4);
    s.color(c, 7, 1, { "#000000", "#ff0000" });
    int applied = 0;
    const int t = s.custom(Kind::Text, "Channel", "name", "chat.channel", true,
                           [&](const nlohmann::json&) { ++applied; });
    s.items[static_cast<size_t>(t)].maxLen = 25;
    const int k = s.custom(Kind::Key, "Map", "F5", nullptr, true, [&](const nlohmann::json&) { ++applied; });
    s.end();

    CHECK(s.items[static_cast<size_t>(n)].kind == Kind::Number);
    CHECK(s.items[static_cast<size_t>(n)].slider == 3);
    CHECK(s.items[static_cast<size_t>(wide)].kind == Kind::Value);
    CHECK(s.items[static_cast<size_t>(c)].kind == Kind::Color);
    REQUIRE(s.items[static_cast<size_t>(t)].apply);
    s.items[static_cast<size_t>(t)].apply(nlohmann::json::object());
    CHECK(applied == 1);
    CHECK(SettingsOutline::colorHex(0xFF0080FFUL) == "#ff8000");   // 0xAABBGGRR in, #rrggbb out

    SettingsOutline::Footer footer;
    footer.actions.emplace_back("save", "Save");
    const nlohmann::json d = nlohmann::json::parse(SettingsOutline::description(
        {}, "General", &s.items, nullptr, SettingsOutline::Profiles(), footer));
    const nlohmann::json& items = d["items"];
    CHECK(items[0]["type"] == "number");
    CHECK(items[0]["slider"] == true);
    CHECK(items[0]["value"] == doctest::Approx(0.8));
    CHECK(items[0]["max"] == doctest::Approx(1.0));
    CHECK(items[0]["text"] == "80%");
    CHECK(items[1]["type"] == "stepper");
    CHECK(items[2]["type"] == "color");
    CHECK(items[2]["value"] == "#ff0000");
    CHECK(items[2]["palette"].size() == 2);
    CHECK(items[3]["type"] == "text");
    CHECK(items[3]["value"] == "name");
    CHECK(items[3]["maxlen"] == 25);
    CHECK(items[static_cast<size_t>(k)]["type"] == "key");
    CHECK(items[static_cast<size_t>(k)]["text"] == "F5");
    CHECK(d["actions"][0]["id"] == "save");
    CHECK_FALSE(d.contains("status"));
    CHECK_FALSE(d.contains("profiles"));
}
