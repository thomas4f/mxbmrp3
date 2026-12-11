// ============================================================================
// tests/integration/tests/deck_shape_test.cpp
// Each deck's Shape (Settings > Decks): Upright, Lean / (the theme's
// decks-slanted.ini) or Lean \ (that layout mirrored, DeckLayout::mirror, in
// the pictures' _mirror copies), saved by name in the deck's own section, and
// 1.36's one Slanted switch handed to every deck. How the mirror moves each
// part is unit-tested (test_deck_meter.cpp); this pins that the decks draw it
// and keep it. The Decks tab's Shape column: hud_group_list_test.cpp.
// Self-contained doctest; see run_tests.sh / TESTING.md.
// ============================================================================
#include "deck_fixture.h"
#include "doctest.h"
#include "ini.h"
#include "integration_main.h"
#include "plugin_host.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// Each deck's Shape is its own, saved by name in its own section; it starts
// on Default, which follows the set's Shape ([Decks] shape, Auto: his pick,
// 2 Dec), so one switch leans the set and any deck can still be set apart.
// 1.36 saved one Slanted switch for every deck, in [Decks]: on becomes the
// set's Shape, Lean (a player who leaned the set keeps it), off leaves it
// on Auto, and the next save drops the switch. Fails if an upgrade
// straightens a leaned set, a deck's own Shape or the set's stops coming
// back from a restart, or a deck on Default stops following the set.
TEST_CASE("decks: each deck's Shape is saved in its own section; 1.36's Slanted is the set's Shape") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\deck_shape_saved\\";
    const std::string iniPath = save + "mxbmrp3\\mxbmrp3_settings.ini";
    stageCabinet(save);
    const auto shapes = [&](const std::string& settings) {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.writeSettingsFile(save.c_str(), "[Settings]\nversion=11\n[SpeedDeck]\nvisible=1\n[RaceDeck]\nvisible=1\n" +
                                             settings);
        startDecks(host, save.c_str());
        REQUIRE(host.save());
        host.shutdown();
        return ini::parse(ini::readFile(iniPath));
    };
    const auto shapeOf = [](const ini::Map& saved, const char* section) {
        const auto it = saved.find({ section, "shape" });
        return it == saved.end() ? std::string("(none)") : it->second;
    };
    {
        const ini::Map saved = shapes("[Decks]\nslanted=1\n");
        CHECK(saved.find({ "Decks", "slanted" }) == saved.end());
        CHECK(shapeOf(saved, "Decks") == "lean");
        for (const char* section : { "SpeedDeck", "RaceDeck", "StandingsDeck" }) {   // a deck switched off too
            INFO("[" << section << "]");
            CHECK(shapeOf(saved, section) == "default");
        }
    }
    {
        const ini::Map saved = shapes("[Decks]\nslanted=0\n");
        CHECK(saved.find({ "Decks", "slanted" }) == saved.end());
        CHECK(shapeOf(saved, "Decks") == "auto");
        CHECK(shapeOf(saved, "SpeedDeck") == "default");
    }
    {
        // Each its own, and back as saved; the set's too
        const ini::Map saved = shapes("[Decks]\nshape=lean-back\n[SpeedDeck]\nshape=lean-back\n[RaceDeck]\nshape=lean\n");
        CHECK(shapeOf(saved, "Decks") == "lean-back");
        CHECK(shapeOf(saved, "SpeedDeck") == "lean-back");
        CHECK(shapeOf(saved, "RaceDeck") == "lean");
        CHECK(shapeOf(saved, "StandingsDeck") == "default");   // the default
    }
    {
        // A deck on Default draws the set's Shape, as one set to it by hand
        // does; one set apart draws its own
        const auto look = [&](const std::string& settings) {
            PluginHost host(dllPath());
            REQUIRE(host.loaded());
            host.writeSettingsFile(save.c_str(), "[Settings]\nversion=11\n[Display]\npanelTheme=cabinet-dark\n" + settings);
            startDecks(host, save.c_str());
            openRace(host);
            host.draw();
            const auto e = host.hudScreenEdges("speed_deck");
            const auto rows = host.hudStringRows("speed_deck");
            const double title = rows.empty() ? -1.0 : rows.front().x - e.l * 1e-6;
            host.shutdown();
            return std::pair<int, double>(e.r - e.l, title);
        };
        const auto followed = look("[Decks]\nshape=lean-back\n[SpeedDeck]\nvisible=1\n");
        const auto own = look("[SpeedDeck]\nvisible=1\nshape=lean-back\n");
        const auto apart = look("[Decks]\nshape=lean-back\n[SpeedDeck]\nvisible=1\nshape=upright\n");
        const auto upright = look("[SpeedDeck]\nvisible=1\nshape=upright\n");
        CHECK(followed.first == own.first);
        CHECK(followed.second == doctest::Approx(own.second).epsilon(0.0001));
        CHECK(apart.first == upright.first);
        CHECK(apart.first != followed.first);
    }

    // A name this build does not know (a hand edit) draws Upright, and stays
    // as written (a later build may know it)
    PluginHost again(dllPath());
    REQUIRE(again.loaded());
    again.writeSettingsFile(save.c_str(), "[Settings]\nversion=11\n[SpeedDeck]\nvisible=1\nshape=gone\n");
    startDecks(again, save.c_str());
    openRace(again);
    CHECK_MESSAGE(has(again.hudStringRows("speed_deck"), "SPEED"), joined(again.hudStringRows("speed_deck")));
    REQUIRE(again.save());
    again.shutdown();
    CHECK(shapeOf(ini::parse(ini::readFile(iniPath)), "SpeedDeck") == "gone");
}

// LEAN BACK is the Slant layout mirrored (DeckLayout::mirror, unit-tested in
// test_deck_meter.cpp) and drawn with the pictures' mirrors, which the theme
// slicer cuts beside them (deck_<stem>_mirror.tga, frame_slant_*_mirror.tga).
// Here, drawn: the same parts as Lean, every picture found (none falls back
// to a solid quad), the card on the same footprint, the theme's frame ends
// swapped for their mirrors, and the name above the card moved left along
// the lean. In Carbon and Cabinet Dark, each with its own ends.
TEST_CASE("decks: Lean back draws the Slant layout mirrored, in the pictures' mirrors") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\deck_lean_back\\";
    stageStyles(save);
    constexpr double kCardH = 9 * 11.88, kCapW = kCardH * 90.0 / 324.0;
    struct Frame { size_t quads = 0; int textured = 0, ends[2] = { -1, -1 }; double l = 0, r = 0, title = -1; };
    const auto frame = [&](const char* theme, const char* shape) {
        INFO(theme << " " << shape);
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        const std::string display = std::string(theme) == "None" ? "" : std::string("[Display]\npanelTheme=") + theme + "\n";
        host.writeSettingsFile(save.c_str(), "[Settings]\nversion=11\n" + display + "[SpeedDeck]\nvisible=1\nshape=" + shape + "\n");
        startDecks(host, save.c_str());
        openRace(host);
        Frame f;
        const auto rects = host.hudQuadRects("speed_deck");
        f.quads = rects.size();
        f.textured = texturedQuads(host, "speed_deck");
        int ends = 0;
        for (size_t i = 0; i < rects.size() && ends < 2; ++i) {
            const double w = (rects[i].r - rects[i].l) * 1920.0, h = (rects[i].b - rects[i].t) * 1080.0;
            if (std::abs(h - kCardH) < 0.5 && std::abs(w - kCapW) < 0.5)
                f.ends[ends++] = host.quadSprite("speed_deck", static_cast<int>(i));
        }
        const auto edges = host.hudScreenEdges("speed_deck");
        f.l = edges.l;
        f.r = edges.r;
        for (const auto& row : host.hudStringRows("speed_deck")) {
            if (row.text == "SPEED") f.title = row.x;
        }
        host.shutdown();
        return f;
    };
    for (const char* theme : { "carbon-dark", "cabinet-dark" }) {
        const Frame lean = frame(theme, "lean"), back = frame(theme, "lean-back");
        INFO(theme);
        REQUIRE(lean.quads > 0);
        CHECK(back.quads == lean.quads);
        CHECK(back.textured == lean.textured);
        CHECK(back.l == doctest::Approx(lean.l).epsilon(0.001));
        CHECK(back.r == doctest::Approx(lean.r).epsilon(0.001));
        REQUIRE(lean.title >= 0.0);
        CHECK(back.title < lean.title);
        {
            REQUIRE(lean.ends[1] > 0);
            REQUIRE(back.ends[1] > 0);
            for (int a = 0; a < 2; ++a) {
                for (int b = 0; b < 2; ++b) CHECK(back.ends[a] != lean.ends[b]);
            }
            CHECK(back.ends[0] != back.ends[1]);
        }
    }
}

// AUTO leans each deck toward the middle from the side of the screen it sits
// on (his pick, 30 Nov): Lean / on the left, Lean \ on the right, Upright when
// centred -- the starter set's Race (top left), Speed (bottom right) and
// Carousel (top centre) at their own places. A deck dragged across turns
// under the pointer, before the drop (his call, 1 Dec).
// Each draw is told apart by its card's width and where its name sits on it,
// against the same deck in each shape set by hand. Fails if Auto stops
// following the deck's side, or waits for the drop, or is not saved by name.
TEST_CASE("decks: Auto leans each deck toward the middle from its corner, turning as it is dragged") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\deck_shape_auto\\";
    const std::string iniPath = save + "mxbmrp3\\mxbmrp3_settings.ini";
    stageCabinet(save);
    struct Look {
        int width = 0;
        double title = -1.0;   // the first string's x, from the card's left edge
        bool operator==(const Look& o) const { return width == o.width && std::abs(title - o.title) < 1e-4; }
    };
    const auto look = [](PluginHost& host, const char* deck) {
        Look l;
        const auto e = host.hudScreenEdges(deck);
        l.width = e.r - e.l;
        const auto rows = host.hudStringRows(deck);
        if (!rows.empty()) l.title = rows.front().x - e.l * 1e-6;
        return l;
    };
    const char* const kDecks[] = { "race_deck", "speed_deck", "carousel_deck" };
    const auto drawn = [&](const char* shape, Look out[3]) {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        std::string settings = "[Settings]\nversion=11\n[Display]\npanelTheme=cabinet-dark\n";
        for (const char* section : { "RaceDeck", "SpeedDeck", "CarouselDeck" })
            settings += std::string("[") + section + "]\nvisible=1\nshape=" + shape + "\n";
        settings += "[RaceDeck]\noffsetX=0.1\n";   // in from the edge (that case is its own)
        host.writeSettingsFile(save.c_str(), settings);
        startDecks(host, save.c_str());
        openRace(host);
        host.draw();
        for (int i = 0; i < 3; ++i) out[i] = look(host, kDecks[i]);
        host.shutdown();
    };
    Look upright[3], lean[3], back[3], autoLook[3];
    drawn("upright", upright);
    drawn("lean", lean);
    drawn("lean-back", back);
    drawn("auto", autoLook);
    for (int i = 0; i < 3; ++i) {
        INFO(kDecks[i]);
        REQUIRE(upright[i].width > 0);
        CHECK_FALSE(lean[i] == back[i]);   // the decks tell the shapes apart
    }
    CHECK(autoLook[0] == lean[0]);      // Race, top left
    CHECK(autoLook[1] == lean[1]);      // Speed, bottom right: mirrors the top left (his call, 2 Dec)
    CHECK(autoLook[2] == upright[2]);   // the Carousel, top centre

    // Race dragged across the middle turns Lean \ under the pointer (his
    // call, 1 Dec: before the drop), stays so on the drop, and is saved as Auto
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.writeSettingsFile(save.c_str(), "[Settings]\nversion=11\n[Display]\npanelTheme=cabinet-dark\n[RaceDeck]\nvisible=1\nshape=auto\noffsetX=0.1\n"
                                         "[CarouselDeck]\nvisible=1\nshape=auto\n");
    startDecks(host, save.c_str());
    openRace(host);
    host.draw();
    REQUIRE(host.hasInjectedMouse());
    const auto centreOf = [&](const char* deck, float& x, float& y) {
        const auto e = host.hudScreenEdges(deck);
        x = static_cast<float>(e.l + e.r) * 0.5e-6f;
        y = static_cast<float>(e.t + e.b) * 0.5e-6f;
    };
    float x = 0.0f, y = 0.0f;
    centreOf("race_deck", x, y);
    REQUIRE(look(host, "race_deck") == lean[0]);
    host.injectMouse(true, x, y, 0); host.draw();
    host.injectMouse(true, x, y, 2); host.draw();
    host.injectMouse(true, x + 0.6f, y, 2); host.draw();
    host.draw();
    REQUIRE(host.hudScreenEdges("race_deck").l * 1e-6 > 0.5);   // across the middle, under the pointer
    CHECK(look(host, "race_deck") == back[0]);   // turned before the drop
    host.injectMouse(true, x + 0.6f, y, 0); host.draw();
    host.draw();
    CHECK(look(host, "race_deck") == back[0]);   // and kept on it

    // Centred is a band a deck goes further in to leave than to enter
    // (DeckHud::drawnShape: 10% of the screen either side of its middle to
    // enter, 11% to leave; widened from 2%/3% on Thomas's pick, 1 Dec, so a
    // deck need not be dropped dead centre), so one dropped between the two
    // keeps the shape it came with: the Carousel, from the middle, stays
    // Upright; from the side, it stays leaning. Fails if the band narrows back
    const auto dropCarouselAt = [&](float centre, float height = -1.0f) {
        float cx = 0.0f, cy = 0.0f;
        centreOf("carousel_deck", cx, cy);
        const float ty = height < 0.0f ? cy : height;
        host.injectMouse(true, cx, cy, 0); host.draw();
        host.injectMouse(true, cx, cy, 2); host.draw();
        host.injectMouse(true, centre, ty, 2); host.draw();
        host.injectMouse(true, centre, ty, 0); host.draw();
        host.draw();
        host.injectMouse(false); host.draw();
        centreOf("carousel_deck", cx, cy);
        CHECK(cx == doctest::Approx(centre).epsilon(0.02));   // where it was dropped, give or take a shape's change of width
        CHECK(cy == doctest::Approx(ty).epsilon(0.02));
    };
    REQUIRE(look(host, "carousel_deck") == upright[2]);
    dropCarouselAt(0.58f);
    CHECK(look(host, "carousel_deck") == upright[2]);   // well off the middle, inside the band: Upright
    dropCarouselAt(0.605f);
    CHECK(look(host, "carousel_deck") == upright[2]);   // from the middle: still Upright
    dropCarouselAt(0.8f);
    CHECK(look(host, "carousel_deck") == back[2]);
    dropCarouselAt(0.605f);
    CHECK(look(host, "carousel_deck") == back[2]);      // from the side: still leaning
    dropCarouselAt(0.58f);
    CHECK(look(host, "carousel_deck") == upright[2]);   // and inside the band, Upright again

    // The bottom half mirrors the top, so every corner leans toward the
    // middle (his call, 2 Dec), and the middle row stands Upright, a band
    // with the same hold as the column's. Fails if Auto reads only the side
    dropCarouselAt(0.8f, 0.8f);
    CHECK(look(host, "carousel_deck") == lean[2]);      // bottom right: Lean /
    dropCarouselAt(0.2f, 0.8f);
    CHECK(look(host, "carousel_deck") == back[2]);      // bottom left: Lean \ (mirrors the top right)
    dropCarouselAt(0.2f, 0.605f);
    CHECK(look(host, "carousel_deck") == back[2]);      // between the row's edges, from below: still leaning
    dropCarouselAt(0.2f, 0.5f);
    CHECK(look(host, "carousel_deck") == upright[2]);   // the middle row: Upright
    dropCarouselAt(0.2f, 0.605f);
    CHECK(look(host, "carousel_deck") == upright[2]);   // between the edges, from the middle: still Upright
    dropCarouselAt(0.2f, 0.2f);
    CHECK(look(host, "carousel_deck") == lean[2]);      // top left: Lean /

    REQUIRE(host.save());
    host.shutdown();
    const ini::Map saved = ini::parse(ini::readFile(iniPath));
    auto it = saved.find({ "RaceDeck:Race", "shape" });
    if (it == saved.end()) it = saved.find({ "RaceDeck", "shape" });
    REQUIRE(it != saved.end());
    CHECK(it->second == "auto");
}

// A theme folder without the mirrors -- one made before Lean back, or a
// plugin dropped in beside an older theme folder (Thomas's dev build over
// 1.36's data, 1 Dec: Auto on the right drew solid grey boxes, the log a
// "drawn solid" warning per picture) -- has no Lean back: a deck set to it,
// by hand or by Auto, stands Upright in the theme's own look -- Cabinet
// Dark's, and Retro Dark's, a theme that borrows the shipped Lean (his
// theme). Lean / is unchanged. Fails if a missing mirror
// draws solid again, or a theme stands in another theme's Upright.
TEST_CASE("decks: a theme without the mirrored pictures stands Lean back Upright") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\deck_shape_nomirror\\";
    stageCabinet(save);
    stagePack(save, "themes", "retro-dark");
    // A theme with an Upright of its own (the Gap deck's name tab and stamp in
    // its title and card art), so standing in Cabinet's Upright would show.
    // The shipped themes all draw Cabinet's pieces since 9 Dec (his call).
    const std::string own = save + "mxbmrp3\\themes\\retro-own\\";
    CreateDirectoryA(own.c_str(), nullptr);
    writeFile(own + "theme.ini", "[pack]\nbase = retro-dark\n");
    writeFile(own + "decks.ini", "[pack]\nbase = cabinet-dark\n[gap-box-3]\nart = title\nborder = 0\n"
                                 "[gap-box-4]\nart = card\nborder = 0\n");
    // From the staged copy, and from the plugin's own folder the startup sync
    // fills (which keeps what earlier cases synced into it)
    const auto dropMirrors = [](const std::string& theme) {
        int removed = 0;
        WIN32_FIND_DATAA fd;
        HANDLE h = FindFirstFileA((theme + "*_mirror.tga").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return 0;
        do {
            removed += DeleteFileA((theme + fd.cFileName).c_str()) ? 1 : 0;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
        return removed;
    };
    REQUIRE(dropMirrors(save + "mxbmrp3\\themes\\cabinet-dark\\") > 0);
    dropMirrors("plugins\\mxbmrp3_data\\themes\\cabinet-dark\\");
    struct Look { size_t quads = 0; int textured = 0; PluginHost::ScreenEdges e; };
    const auto drawn = [&](const char* theme, const char* shape) {
        INFO(theme << " " << shape);
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        const std::string display = std::string(theme) == "None" ? "" : std::string("[Display]\npanelTheme=") + theme + "\n";
        host.writeSettingsFile(save.c_str(), "[Settings]\nversion=11\n" + display +
                                             "[GapDeck]\nvisible=1\noffsetX=0.0055\noffsetY=0.605\nshape=" + shape + "\n");
        startDecks(host, save.c_str());
        openRace(host);
        Look l;
        l.quads = host.hudQuadRects("gap_deck").size();
        l.textured = texturedQuads(host, "gap_deck");
        l.e = host.hudScreenEdges("gap_deck");
        host.shutdown();
        return l;
    };
    Look uprights[2];
    for (int t = 0; t < 2; ++t) {
        const char* theme = t == 0 ? "cabinet-dark" : "retro-own";
        INFO(theme);
        const Look upright = drawn(theme, "upright"), lean = drawn(theme, "lean");
        const Look back = drawn(theme, "lean-back"), autoLook = drawn(theme, "auto");
        uprights[t] = upright;
        REQUIRE(upright.quads > 0);
        CHECK(lean.textured > 0);   // Lean / keeps its own pictures
        for (const Look* l : { &back, &autoLook }) {   // Gap set bottom left: Auto is Lean back
            CHECK(l->quads == upright.quads);
            CHECK(l->textured == upright.textured);
            CHECK(l->e.l == upright.e.l);
            CHECK(l->e.r == upright.e.r);
        }
    }
    // The two Uprights differ, so standing in the wrong one would show
    CHECK_FALSE((uprights[0].quads == uprights[1].quads && uprights[0].textured == uprights[1].textured &&
                 uprights[0].e.l == uprights[1].e.l && uprights[0].e.r == uprights[1].e.r));
}

// AUTO AT A SCREEN EDGE (his pick, 2 Dec): a leaning deck whose outer end is
// at the window's left or right edge stands that end upright and leans only
// the inner one -- top left | /, top right \ |, bottom right / |, bottom
// left | \ (DeckHud::autoStand) -- drawn in the Upright layout from the
// frame's own pieces, its slanted end added past the box on the inner side
// (addOneEnd). Told apart from Upright by its width (one end more, inside the
// deck's bounds, so the drag, the clamp and the cut cover it) and from the
// full lean by where its name sits: the Upright's place on the box. Off the
// edge, the full lean; a deck between the edge's two lines keeps the shape it
// came with. The Standings deck (row strips, no frame ends) keeps the full
// lean; under Theme None every deck stands Upright (its own case). Fails if the edge stops counting, the
// end falls outside the bounds, or a deck flips at the edge.
TEST_CASE("decks: Auto at a screen edge stands the outer end upright and leans only the inner one") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\deck_shape_edge\\";
    stageCabinet(save);
    struct Face {
        int l = 0, r = 0;
        double title = -1.0, fromRight = -1.0;   // the name's x, from the deck's left and right
        double quadsW = 0.0;   // what its quads span
        int width() const { return r - l; }
    };
    const auto face = [](PluginHost& host, const char* deck) {
        Face f;
        const auto e = host.hudScreenEdges(deck);
        f.l = e.l;
        f.r = e.r;
        const auto rows = host.hudStringRows(deck);
        if (!rows.empty()) {
            f.title = rows.front().x - e.l * 1e-6;
            f.fromRight = e.r * 1e-6 - rows.front().x;
        }
        double lo = 1e9, hi = -1e9;
        for (const auto& q : host.hudQuadRects(deck)) {
            lo = std::min(lo, q.l);
            hi = std::max(hi, q.r);
        }
        f.quadsW = hi - lo;
        return f;
    };
    // One deck at one place in one shape (and theme)
    const auto drawn = [&](const char* section, const char* deck, const char* shape, float x, float y,
                           const char* theme = "cabinet-dark") {
        INFO(deck << " " << shape << " at " << x << "," << y << " in " << theme);
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        const std::string display = std::string(theme) == "None" ? "" : std::string("[Display]\npanelTheme=") + theme + "\n";
        host.writeSettingsFile(save.c_str(), "[Settings]\nversion=11\n" + display + "[" + section + "]\nvisible=1\nshape=" +
                                             shape + "\noffsetX=" + std::to_string(x) + "\noffsetY=" + std::to_string(y) + "\n");
        startDecks(host, save.c_str());
        openRace(host);
        host.draw();
        host.draw();
        const Face f = face(host, deck);
        host.shutdown();
        return f;
    };
    constexpr double kEps = 2e-4;
    // The four corners, each against its edge: on the right, the Upright's
    // box ends at it, as a deck dragged there is clamped
    const Face measure = drawn("RaceDeck", "race_deck", "upright", 0.0f, 0.05f);
    const float rightX = static_cast<float>(1.0 - measure.width() * 1e-6);
    struct Corner { const char* name; float x, y; const char* leans; bool left; };
    const Corner corners[] = {
        { "top left", 0.0f, 0.05f, "lean", true },
        { "top right", rightX, 0.05f, "lean-back", false },
        { "bottom right", rightX, 0.85f, "lean", false },
        { "bottom left", 0.0f, 0.85f, "lean-back", true },
    };
    for (const Corner& c : corners) {
        INFO(c.name);
        const Face upright = drawn("RaceDeck", "race_deck", "upright", c.x, c.y);
        const Face lean = drawn("RaceDeck", "race_deck", c.leans, c.x, c.y);
        const Face autoFace = drawn("RaceDeck", "race_deck", "auto", c.x, c.y);
        REQUIRE(upright.width() > 0);
        REQUIRE(lean.width() > upright.width());
        // The outer end where the Upright's is, at the edge
        if (c.left) {
            CHECK(autoFace.l == upright.l);
            CHECK(autoFace.l == 0);
        } else {
            CHECK(autoFace.r == upright.r);
            CHECK(autoFace.r == doctest::Approx(1000000).epsilon(0.00001));
        }
        // One end more than Upright, the lean's own overhang give or take
        CHECK(autoFace.width() > upright.width());
        CHECK(autoFace.width() == doctest::Approx(lean.width()).epsilon(0.05));
        // ...within its bounds
        CHECK(autoFace.quadsW <= autoFace.width() * 1e-6 + kEps);
        // The Upright's contents, where the Upright has them from its outer end
        REQUIRE(upright.title >= 0.0);
        const double from = c.left ? autoFace.title : autoFace.fromRight;
        CHECK(from == doctest::Approx(c.left ? upright.title : upright.fromRight).epsilon(0.0001));
        CHECK(std::abs(from - (c.left ? lean.title : lean.fromRight)) > kEps);
    }

    // Off the edge: the full lean (top left, six columns in)
    {
        const float x = 6.0f * 10.56f / 1920.0f;
        const Face lean = drawn("RaceDeck", "race_deck", "lean", x, 0.05f);
        const Face autoFace = drawn("RaceDeck", "race_deck", "auto", x, 0.05f);
        CHECK(autoFace.width() == lean.width());
        CHECK(autoFace.title == doctest::Approx(lean.title).epsilon(0.0001));
    }

    // The edge is two lines, as the middle's bands are: a deck goes further
    // out to leave than to come in (the lean's overhang and two columns to
    // come in, a column more to leave), so a drop between them keeps the
    // shape it came with. Fails if a deck dropped by the edge flips
    {
        const Face upright = drawn("RaceDeck", "race_deck", "upright", 0.0f, 0.3f);
        const Face lean = drawn("RaceDeck", "race_deck", "lean", 0.05f, 0.3f);
        const Face standing = drawn("RaceDeck", "race_deck", "auto", 0.0f, 0.3f);
        const double between = (lean.width() - upright.width()) * 1e-6 + 2.5 * 10.56 / 1920.0;
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        // Clear of the starter set's Timing deck, top left, which would take the grab
        host.writeSettingsFile(save.c_str(), "[Settings]\nversion=11\n[Display]\npanelTheme=cabinet-dark\n"
                                             "[RaceDeck]\nvisible=1\nshape=auto\noffsetX=0.0\noffsetY=0.3\n");
        startDecks(host, save.c_str());
        openRace(host);
        host.draw();
        REQUIRE(host.hasInjectedMouse());
        // Grabbed by its middle, dropped with its left at `left`
        const auto dropAt = [&](double left) {
            const auto e = host.hudScreenEdges("race_deck");
            const float x = static_cast<float>((e.l + e.r) * 0.5e-6), y = static_cast<float>((e.t + e.b) * 0.5e-6);
            const float to = static_cast<float>(x + left - e.l * 1e-6);
            host.injectMouse(true, x, y, 0); host.draw();
            host.injectMouse(true, x, y, 2); host.draw();
            host.injectMouse(true, to, y, 2); host.draw();
            host.injectMouse(true, to, y, 0); host.draw();
            host.draw();
            host.injectMouse(false); host.draw();
            CHECK(host.hudScreenEdges("race_deck").l * 1e-6 == doctest::Approx(left).epsilon(0.002));
            return face(host, "race_deck");
        };
        REQUIRE(face(host, "race_deck").width() == standing.width());
        CHECK(dropAt(between).width() == standing.width());   // from the edge: still standing
        CHECK(dropAt(0.05).width() == lean.width());          // away: the full lean
        CHECK(dropAt(between).width() == lean.width());       // from away: still leaning
        CHECK(dropAt(0.0).width() == standing.width());       // and at the edge, standing again
        host.shutdown();
    }

    // Dragged, it turns under the pointer, before the drop, as a shape does:
    // with no session the deck has no data to redraw it, so only the stand's
    // own change does (handleMouseInput)
    {
        const Face upright = drawn("RaceDeck", "race_deck", "upright", 0.0f, 0.3f);
        const Face lean = drawn("RaceDeck", "race_deck", "lean", 0.05f, 0.3f);
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.writeSettingsFile(save.c_str(), "[Settings]\nversion=11\n[Display]\npanelTheme=cabinet-dark\n"
                                             "[RaceDeck]\nvisible=1\nshape=auto\noffsetX=0.0\noffsetY=0.3\n");
        startDecks(host, save.c_str());
        host.draw();
        host.draw();
        REQUIRE(host.hasInjectedMouse());
        const int standing = face(host, "race_deck").width();
        REQUIRE(standing > upright.width());   // standing at the edge before any data
        const auto e = host.hudScreenEdges("race_deck");
        const float x = static_cast<float>((e.l + e.r) * 0.5e-6), y = static_cast<float>((e.t + e.b) * 0.5e-6);
        host.injectMouse(true, x, y, 0); host.draw();
        host.injectMouse(true, x, y, 2); host.draw();
        host.injectMouse(true, x + 0.05f, y, 2); host.draw();
        CHECK(face(host, "race_deck").width() == lean.width());   // held away: leaning whole, that frame
        host.injectMouse(true, x, y, 2); host.draw();
        CHECK(face(host, "race_deck").width() == standing);   // held at the edge: standing
        host.injectMouse(true, x, y, 0); host.draw();
        host.injectMouse(false); host.draw();
        host.shutdown();
    }

    // The starter set as it ships, a column in from the edges (his
    // screenshot, 2 Dec: it kept the full lean): Timing and Race on the
    // left and Fuel on the right stand their outer ends, Speed (beside Fuel)
    // leans whole, in every shipped theme. Fails if the edge narrows past
    // where the starter set sits
    stageStyles(save);
    for (const char* theme : { "cabinet-dark", "carbon-dark", "modern-dark", "retro-dark" }) {
        INFO(theme);
        const auto starter = [&](const char* shape, Face out[4]) {
            PluginHost host(dllPath());
            REQUIRE(host.loaded());
            std::string settings = std::string("[Settings]\nversion=11\n[Display]\npanelTheme=") + theme + "\n";
            for (const char* section : { "TimingDeck", "RaceDeck", "FuelDeck", "SpeedDeck" })
                settings += std::string("[") + section + "]\nvisible=1\nshape=" + shape + "\n";
            host.writeSettingsFile(save.c_str(), settings);
            startDecks(host, save.c_str());
            openRace(host);
            host.draw();
            host.draw();
            const char* decks[4] = { "timing_deck", "race_deck", "fuel_deck", "speed_deck" };
            for (int i = 0; i < 4; ++i) out[i] = face(host, decks[i]);
            host.shutdown();
        };
        Face upright[4], autoFace[4];
        starter("upright", upright);
        starter("auto", autoFace);
        for (int i = 0; i < 2; ++i) {   // Timing, Race: the left end stands
            INFO("deck " << i);
            CHECK(autoFace[i].l == upright[i].l);
            CHECK(autoFace[i].title == doctest::Approx(upright[i].title).epsilon(0.0001));
            CHECK(autoFace[i].width() > upright[i].width());
        }
        // Fuel: the right end stands
        CHECK(autoFace[2].r == upright[2].r);
        CHECK(autoFace[2].fromRight == doctest::Approx(upright[2].fromRight).epsilon(0.0001));
        CHECK(autoFace[2].width() > upright[2].width());
        // Speed: in from the edge, the full lean (its right end moves on)
        CHECK(autoFace[3].fromRight != doctest::Approx(upright[3].fromRight).epsilon(0.0001));
    }

    // A Standings deck whose row template has the frame's art (a player's
    // theme) keeps the full lean at the edge: neither its frame (standsEnd)
    // nor solid rows (standsRows) stand. The shipped one stands each row
    // (its own case below)
    stagePack(save, "themes", "cabinet-dark", "cabinet-rowpanel");
    {
        const std::string ini = save + "mxbmrp3\\themes\\cabinet-rowpanel\\decks.ini";
        std::string text = ini::readFile(ini);
        const size_t at = text.find("[standings-box-1]\n");
        REQUIRE(at != std::string::npos);
        text.insert(at + std::strlen("[standings-box-1]\n"), "art = panel\n");
        writeFile(ini, text.c_str());
    }
    {
        const Face lean = drawn("StandingsDeck", "standings_deck", "lean", 0.0f, 0.05f, "cabinet-rowpanel");
        const Face autoFace = drawn("StandingsDeck", "standings_deck", "auto", 0.0f, 0.05f, "cabinet-rowpanel");
        CHECK(autoFace.width() == lean.width());
        CHECK(autoFace.title == doctest::Approx(lean.title).epsilon(0.0001));
    }
}

// THE STANDINGS DECK AT A SCREEN EDGE (his call, 3 Dec: "like the others").
// Its lean is a strip a row, not one frame, so it stands each row
// (DeckHud::addStandingRow): the Upright row straight on the outer side, the
// Lean's slanted end past it on the inner one -- | / top left, \ | top right,
// / | bottom right, | \ bottom left, as every deck stands. Read off each row's
// corners (the face, its end and its rims): the outer side's x the same at the
// row's top and foot, the inner side's tip out by the Lean's lean, at the top
// or the foot as the corner leans; the name where the Upright has it. Both with
// the slant-edge ramps installed and without (the hard wedge). Fails if the
// Standings deck goes back to leaning whole at the edge, or leans its end the
// wrong way.
TEST_CASE("decks: the Standings deck stands each row at a screen edge") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\deck_shape_standings_edge\\";
    stageCabinet(save);
    struct Row {
        double outerTop = 0, outerFoot = 0, innerTop = 0, innerFoot = 0;
        double topY = 0, footY = 0;
        double rimH = 1e9;           // the top rim's thickness
        int faces = 0;               // solid quads the row's whole height and the deck's width
        int wedges = 0;              // slant-edge ramps drawn the row's height
        float firstX = 0, firstY = 0;  // ...the last one's first corner (the picture's top left)
    };
    struct Drawn { int l = 0, r = 0; double title = -1.0, fromRight = -1.0; std::vector<Row> rows; };
    const auto drawn = [&](const char* shape, float x, float y, bool left) {
        INFO(shape << " at " << x << "," << y);
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.writeSettingsFile(save.c_str(), "[Settings]\nversion=11\n[Display]\npanelTheme=cabinet-dark\n"
                                             "[StandingsDeck]\nvisible=1\nshape=" + std::string(shape) +
                                             "\noffsetX=" + std::to_string(x) + "\noffsetY=" + std::to_string(y) + "\n");
        startDecks(host, save.c_str());
        openRace(host);
        host.draw();
        host.draw();
        const char* id = "standings_deck";
        Drawn d;
        const auto e = host.hudScreenEdges(id);
        d.l = e.l;
        d.r = e.r;
        const auto strs = host.hudStringRows(id);
        if (!strs.empty()) {
            d.title = strs.front().x - e.l * 1e-6;
            d.fromRight = e.r * 1e-6 - strs.front().x;
        }
        // The rows: the deck-wide quads of the tallest height there is
        const auto quads = host.hudQuadRects(id);
        const double width = (e.r - e.l) * 1e-6;
        double rowH = 0.0;
        for (const auto& q : quads)
            if (q.r - q.l > 0.8 * width) rowH = std::max(rowH, q.b - q.t);
        std::vector<std::pair<double, double>> bands;
        for (const auto& q : quads)
            if (q.r - q.l > 0.8 * width && std::fabs((q.b - q.t) - rowH) < 1e-6 &&
                std::none_of(bands.begin(), bands.end(), [&](const auto& k) { return std::fabs(k.first - q.t) < 1e-6; }))
                bands.push_back({ q.t, q.b });   // a row once, under its band too
        // Each row's corners: of every solid quad inside its band, the
        // vertices on its top and foot lines, outermost and innermost. A ramp
        // is a box its picture covers half of, so it is counted on its own
        REQUIRE(host.hasQuadSprite());
        for (const auto& [t, b] : bands) {
            double topMin = 1e9, topMax = -1e9, footMin = 1e9, footMax = -1e9;
            Row row;
            row.topY = t;
            row.footY = b;
            for (int i = 0; i < static_cast<int>(quads.size()); ++i) {
                const auto& q = quads[static_cast<size_t>(i)];
                if (q.t < t - 1e-6 || q.b > b + 1e-6) continue;
                if (std::fabs(q.t - t) < 1e-6 && q.b - q.t < 0.3 * (b - t)) row.rimH = std::min(row.rimH, q.b - q.t);
                if (host.quadSprite(id, i) <= 0 && std::fabs(q.t - t) < 1e-6 && std::fabs(q.b - b) < 1e-6 &&
                    q.r - q.l > 0.8 * width)
                    ++row.faces;
                if (host.quadSprite(id, i) > 0) {
                    if (std::fabs(q.t - t) > 1e-6 || std::fabs(q.b - b) > 1e-6) continue;   // the row-me band's
                    ++row.wedges;
                    REQUIRE(host.quadVertex(id, i, 0, &row.firstX, &row.firstY));
                    continue;
                }
                for (int v = 0; v < 4; ++v) {
                    float vx = 0.0f, vy = 0.0f;
                    REQUIRE(host.quadVertex(id, i, v, &vx, &vy));
                    if (std::fabs(vy - t) < 1e-5) { topMin = std::min(topMin, double(vx)); topMax = std::max(topMax, double(vx)); }
                    if (std::fabs(vy - b) < 1e-5) { footMin = std::min(footMin, double(vx)); footMax = std::max(footMax, double(vx)); }
                }
            }
            row.outerTop = left ? topMin : topMax;
            row.outerFoot = left ? footMin : footMax;
            row.innerTop = left ? topMax : topMin;
            row.innerFoot = left ? footMax : footMin;
            d.rows.push_back(row);
        }
        host.shutdown();
        return d;
    };
    double width = 0.0;
    {
        const Drawn measure = drawn("upright", 0.0f, 0.05f, true);
        width = (measure.r - measure.l) * 1e-6;
    }
    REQUIRE(width > 0.0);
    const float rightX = static_cast<float>(1.0 - width);
    struct Corner { const char* name; float x, y; const char* leans; bool left; bool topOut; };
    const Corner corners[] = {
        { "top left", 0.0f, 0.05f, "lean", true, true },             // | /
        { "top right", rightX, 0.05f, "lean-back", false, true },    // \ |
        { "bottom right", rightX, 0.75f, "lean", false, false },     // / |
        { "bottom left", 0.0f, 0.75f, "lean-back", true, false },    // | \ (Lean back)
    };
    for (const bool ramps : { false, true }) {
        if (ramps) {
            CreateDirectoryA((save + "mxbmrp3\\textures").c_str(), nullptr);
            for (int n = 1; n <= 4; ++n) {
                const std::string name = "slant_edge_" + std::to_string(n) + ".tga";
                REQUIRE(CopyFileA((std::string(MXB_REPO_DATA_DIR "/textures/") + name).c_str(),
                                  (save + "mxbmrp3\\textures\\" + name).c_str(), FALSE) != 0);
            }
        }
        for (const Corner& c : corners) {
            INFO(c.name << (ramps ? " with ramps" : " hard"));
            const Drawn upright = drawn("upright", c.x, c.y, c.left);
            const Drawn lean = drawn(c.leans, c.x, c.y, c.left);
            const Drawn stood = drawn("auto", c.x, c.y, c.left);
            REQUIRE(upright.rows.size() == 2);   // Bob and Alice (openRace)
            REQUIRE(stood.rows.size() == upright.rows.size());
            // Wider than Upright by the lean's overhang, the name where Upright has it
            const int over = (lean.r - lean.l) - (upright.r - upright.l);
            REQUIRE(over > 0);
            CHECK((stood.r - stood.l) - (upright.r - upright.l) == doctest::Approx(over).epsilon(0.05));
            const double from = c.left ? stood.title : stood.fromRight;
            CHECK(from == doctest::Approx(c.left ? upright.title : upright.fromRight).epsilon(0.0001));
            for (size_t i = 0; i < stood.rows.size(); ++i) {
                INFO("row " << i);
                const Row& r = stood.rows[i];
                const Row& u = upright.rows[i];
                // The outer side straight, where Upright's is
                CHECK(r.outerTop == doctest::Approx(r.outerFoot).epsilon(1e-5));
                CHECK(r.outerTop == doctest::Approx(u.outerTop).epsilon(1e-5));
                // The inner side's tip out past Upright's at the top or the foot
                const double tip = c.topOut ? r.innerTop : r.innerFoot;
                const double heel = c.topOut ? r.innerFoot : r.innerTop;
                CHECK(heel == doctest::Approx(u.innerFoot).epsilon(1e-5));
                CHECK(std::fabs(tip - heel) > over * 1e-6 * 0.5);
                CHECK((c.left ? tip > heel : tip < heel));
                // The end itself: one ramp with the ramps installed, its
                // picture's top left at the far side, on the line opposite
                // the tip (the covered half toward the face); else solid
                CHECK(r.wedges >= (ramps ? 1 : 0));
                if (ramps && r.wedges >= 1) {
                    CHECK(r.firstX == doctest::Approx(tip).epsilon(1e-5));
                    CHECK(r.firstY == doctest::Approx(c.topOut ? r.footY : r.topY).epsilon(1e-5));
                }
                // In the Lean strip's look (his call, 3 Dec), not Upright's:
                // the outline as thick as the theme's stand-rim (0.16 of the
                // strip's 1.852 rows; Upright's rim is 0.084), and your row's
                // band (Alice, P2) across the whole row as the Lean's covers
                // its strip, where Upright's sits inside the rim
                const double rim = r.rimH / (r.footY - r.topY);
                CHECK(rim == doctest::Approx(0.16 / 1.852).epsilon(0.1).scale(0.0));
                CHECK(r.faces == (i == 1 ? 2 : 1));
            }
        }
    }
}

// A deck standing at the right edge leans its LEFT end, and a left end is
// drawn from its picture turned half round (#861: the game's renderer reads
// a picture's right edge as if it wrapped into its left, so the plain left
// end showed a line down the deck's left; no gate can see that line, so the
// pin is the picture and its corners). addOneEnd draws that end on its own,
// apart from addSlantFrame, so it is pinned on its own: at the top right
// (Lean \) and the bottom right (Lean /), the end is the turned picture, its
// first corner the box's bottom right; a theme without the turned pictures
// draws the plain one upright. Fails if the stand's end goes back to the
// plain picture.
// ONE EDGE FOR EVERY DECK: the Standings deck leans row by row, so its own
// Lean is a sliver wider than its Upright, and measured by that it stood only
// within ~24 px of the edge where the framed decks beside it stand within ~40
// (his report, 3 Dec: "near the edge it doesn't get the straight one"). The
// edge is the theme's widest overhang for each deck: where Timing stands, so
// does Standings, and neither a step further in.
TEST_CASE("decks: Auto stands the Standings deck as far from the edge as the framed decks") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\deck_shape_edge_zone\\";
    stageCabinet(save);
    // The name's x from the deck's left: the Upright's where the end stands
    const auto title = [&](const char* section, const char* deck, const char* shape, float x) {
        INFO(deck << " " << shape << " at " << x);
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.writeSettingsFile(save.c_str(), "[Settings]\nversion=11\n[Display]\npanelTheme=cabinet-dark\n[" + std::string(section) +
                                             "]\nvisible=1\nshape=" + shape + "\noffsetX=" + std::to_string(x) + "\noffsetY=0.05\n");
        startDecks(host, save.c_str());
        openRace(host);
        host.draw();
        host.draw();
        const auto e = host.hudScreenEdges(deck);
        const auto rows = host.hudStringRows(deck);
        REQUIRE(!rows.empty());
        const double t = rows.front().x - e.l * 1e-6;
        host.shutdown();
        return t;
    };
    struct D { const char* section; const char* id; };
    for (const D d : { D{ "TimingDeck", "timing_deck" }, D{ "StandingsDeck", "standings_deck" } }) {
        INFO(d.id);
        const double upright = title(d.section, d.id, "upright", 0.0f);
        // 0.0175: inside the framed decks' edge, outside the Standings rows' own
        CHECK(title(d.section, d.id, "auto", 0.0175f) == doctest::Approx(upright).epsilon(0.0001));
        CHECK(title(d.section, d.id, "auto", 0.03f) != doctest::Approx(upright).epsilon(0.0001));
    }
}

TEST_CASE("decks: a deck standing at the right edge draws its left end from the turned picture") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\deck_shape_edge_turned\\";
    stageCabinet(save);
    stagePack(save, "themes", "cabinet-dark", "cabinet-unturned");
    const std::string unturned = save + "mxbmrp3\\themes\\cabinet-unturned\\";
    REQUIRE(DeleteFileA((unturned + "frame_slant_left_turned.tga").c_str()) != 0);
    REQUIRE(DeleteFileA((unturned + "frame_slant_right_mirror_turned.tga").c_str()) != 0);
    // The deck's width, to put it against the right edge
    double width = 0.0;
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.writeSettingsFile(save.c_str(), "[Settings]\nversion=11\n[Display]\npanelTheme=cabinet-dark\n"
                                             "[RaceDeck]\nvisible=1\nshape=upright\noffsetX=0.0\noffsetY=0.05\n");
        startDecks(host, save.c_str());
        openRace(host);
        const auto e = host.hudScreenEdges("race_deck");
        width = (e.r - e.l) * 1e-6;
        host.shutdown();
    }
    REQUIRE(width > 0.0);
    const float rightX = static_cast<float>(1.0 - width);
    for (const char* theme : { "cabinet-dark", "cabinet-unturned" }) {
        for (const float y : { 0.05f, 0.85f }) {
            const bool turned = std::string(theme) == "cabinet-dark", back = y < 0.5f;   // top right leans back
            CAPTURE(theme);
            CAPTURE(y);
            PluginHost host(dllPath());
            REQUIRE(host.loaded());
            host.writeSettingsFile(save.c_str(), std::string("[Settings]\nversion=11\n[Display]\npanelTheme=") + theme +
                                                 "\n[RaceDeck]\nvisible=1\nshape=auto\noffsetX=" + std::to_string(rightX) +
                                                 "\noffsetY=" + std::to_string(y) + "\n");
            startDecks(host, save.c_str());
            openRace(host);
            host.draw();
            const auto e = host.hudScreenEdges("race_deck");
            REQUIRE(e.r * 1e-6 == doctest::Approx(1.0).epsilon(0.0001));
            REQUIRE((e.r - e.l) * 1e-6 > width);   // standing: one end more than Upright
            const std::string info = host.themeInfo(theme);
            const auto sprites = [&info](const char* key) {
                const size_t at = info.find(std::string(key) + "=");
                REQUIRE(at != std::string::npos);
                int a = 0, b = 0;
                REQUIRE(std::sscanf(info.c_str() + at + std::strlen(key) + 1, "%d,%d", &a, &b) == 2);
                return std::pair<int, int>(a, b);
            };
            const int plain = back ? sprites("leftEnd").second : sprites("leftEnd").first;
            const int turnedSprite = back ? sprites("turnedEnd").second : sprites("turnedEnd").first;
            REQUIRE(plain > 0);
            REQUIRE((turnedSprite > 0) == turned);
            const auto rects = host.hudQuadRects("race_deck");
            int ends = 0, plains = 0;
            for (size_t i = 0; i < rects.size(); ++i) {
                const int sprite = host.quadSprite("race_deck", static_cast<int>(i));
                plains += sprite == plain ? 1 : 0;
                if (sprite != (turned ? turnedSprite : plain)) continue;
                ++ends;
                // On the deck's left, its first corner turned with the picture
                CHECK(rects[i].l == doctest::Approx(e.l * 1e-6).epsilon(0.0001));
                float x = 0, vy = 0;
                REQUIRE(host.quadVertex("race_deck", static_cast<int>(i), 0, &x, &vy));
                CHECK(x == doctest::Approx(turned ? rects[i].r : rects[i].l));
                CHECK(vy == doctest::Approx(turned ? rects[i].b : rects[i].t));
            }
            CHECK(ends == 1);
            if (turned) CHECK(plains == 0);
            host.shutdown();
        }
    }
}

// THEME NONE NEVER LEANS (his pick, 2 Dec): its Upright is a flat fill, its
// leans would be Cabinet Dark's painted pictures -- the plain look mixed with
// a theme's. Every deck stands Upright under None, whatever its Shape, and
// keeps the Shape for the theme picked next. Fails if a Shape leans under
// None again, or the Shape is lost on the way.
TEST_CASE("decks: under Theme None every Shape stands Upright, and is kept") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\deck_shape_none\\";
    const std::string iniPath = save + "mxbmrp3\\mxbmrp3_settings.ini";
    stageCabinet(save);
    struct Look { size_t quads = 0; int textured = 0; PluginHost::ScreenEdges e; double title = -1.0; };
    const auto drawn = [&](const char* theme, const char* shape, float x, float y, bool keep = false) {
        INFO(theme << " " << shape << " at " << x << "," << y);
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        const std::string display = std::string(theme) == "None" ? "" : std::string("[Display]\npanelTheme=") + theme + "\n";
        host.writeSettingsFile(save.c_str(), "[Settings]\nversion=11\n" + display + "[RaceDeck]\nvisible=1\nshape=" + shape +
                                             "\noffsetX=" + std::to_string(x) + "\noffsetY=" + std::to_string(y) + "\n");
        startDecks(host, save.c_str());
        openRace(host);
        host.draw();
        Look l;
        l.quads = host.hudQuadRects("race_deck").size();
        l.textured = texturedQuads(host, "race_deck");
        l.e = host.hudScreenEdges("race_deck");
        const auto rows = host.hudStringRows("race_deck");
        if (!rows.empty()) l.title = rows.front().x - l.e.l * 1e-6;
        if (keep) REQUIRE(host.save());
        host.shutdown();
        return l;
    };
    // In from the edge and at it, top left and bottom right
    const std::pair<float, float> places[] = { { 0.0f, 0.05f }, { 0.2f, 0.05f }, { 0.6f, 0.6f } };
    for (const auto& p : places) {
        const Look upright = drawn("None", "upright", p.first, p.second);
        REQUIRE(upright.quads > 0);
        for (const char* shape : { "lean", "lean-back", "auto" }) {
            const Look l = drawn("None", shape, p.first, p.second);
            INFO(shape);
            CHECK(l.quads == upright.quads);
            CHECK(l.textured == upright.textured);
            CHECK(l.e.l == upright.e.l);
            CHECK(l.e.r == upright.e.r);
            CHECK(l.title == doctest::Approx(upright.title).epsilon(0.0001));
        }
    }
    // The Shape is kept, and leans again under a theme
    drawn("None", "lean", 0.2f, 0.05f, true);
    const ini::Map saved = ini::parse(ini::readFile(iniPath));
    auto it = saved.find({ "RaceDeck:Race", "shape" });
    if (it == saved.end()) it = saved.find({ "RaceDeck", "shape" });
    REQUIRE(it != saved.end());
    CHECK(it->second == "lean");
    const Look themedUp = drawn("cabinet-dark", "upright", 0.2f, 0.05f);
    const Look themedLean = drawn("cabinet-dark", "lean", 0.2f, 0.05f);
    CHECK(themedLean.e.r - themedLean.e.l != themedUp.e.r - themedUp.e.l);
}

// One colour setting, one part, in every theme and shape (his call, 9 Dec):
// the title and the gear in Primary, the labels in Tertiary (as on every
// classic HUD), the name tab's plate in Background. Each setting is pinned
// to a colour no theme uses, so a part drawn in anything else (a theme's own
// slot, or its own painted picture) shows. It failed while Carbon, Modern and
// Retro set their Upright titles to Primary over Cabinet's Accent (so a
// deck's title changed colour when Auto leaned it), drew the tab from their
// own pictures, and the gear was in Warning where the Gear widget has Primary.
TEST_CASE("decks: each colour setting draws the same deck part in every theme and shape") {
    const std::string save = "Z:\\tmp\\mxbmrp3-tests\\deck_colour_roles\\";
    stageStyles(save);
    // ABGR, each red channel its own: 0x40 + the slot's index
    const auto pinned = [](int slot) { return 0xFF571340UL + static_cast<unsigned long>(slot); };
    constexpr int PRIMARY = 0, TERTIARY = 2, BACKGROUND = 4;
    std::string colors = "[Colors]\n";
    const char* const keys[] = { "primary", "secondary", "tertiary", "muted", "background",
                                 "positive", "warning", "neutral", "negative", "accent" };
    for (int i = 0; i < 10; ++i) {
        char line[48];
        snprintf(line, sizeof(line), "%s=0x%08lX\n", keys[i], pinned(i));
        colors += line;
    }
    const auto rgb = [](unsigned long c) { return c & 0xFFFFFFUL; };
    for (const char* theme : { "cabinet-dark", "carbon-dark", "modern-dark", "retro-dark",
                               "cabinet-light", "carbon-light", "modern-light", "retro-light" }) {
        for (const char* shape : { "upright", "lean" }) {
            INFO(theme << " " << shape);
            PluginHost host(dllPath());
            REQUIRE(host.loaded());
            host.writeSettingsFile(save.c_str(), std::string("[Settings]\nversion=11\n[Display]\npanelTheme=") + theme +
                                                     "\n" + colors + "[Decks]\nshape=" + shape + "\n[SpeedDeck]\nvisible=1\n");
            startDecks(host, save.c_str());
            openRace(host);
            host.draw();
            const auto rows = host.hudStringRows("speed_deck");
            const auto colourOf = [&](const char* text) {
                for (size_t i = 0; i < rows.size(); ++i)
                    if (rows[i].text == text) return rgb(host.stringColor("speed_deck", static_cast<int>(i)));
                return 0UL;
            };
            CHECK_MESSAGE(colourOf("SPEED") == rgb(pinned(PRIMARY)), joined(rows));
            CHECK_MESSAGE(colourOf("3") == rgb(pinned(PRIMARY)), joined(rows));
            CHECK_MESSAGE(colourOf("MPH") == rgb(pinned(TERTIARY)), joined(rows));
            // The plate is the Background quad UNDER the title, and smaller than
            // the deck: in Cabinet the body is Background too, so "any
            // Background quad" could not fail there.
            const auto quadRects = host.hudQuadRects("speed_deck");
            const PluginHost::StringRow* title = nullptr;
            for (const auto& r : rows) if (r.text == "SPEED") title = &r;
            REQUIRE(title);
            const auto area = [](const PluginHost::QuadRect& q) { return (q.r - q.l) * (q.b - q.t); };
            double body = 0.0;
            for (const auto& q : quadRects) body = std::max(body, area(q));
            bool plate = false;
            for (int i = 0; i < static_cast<int>(quadRects.size()) && !plate; ++i) {
                const auto& q = quadRects[i];
                plate = rgb(host.quadColor("speed_deck", i)) == rgb(pinned(BACKGROUND))
                     && q.l <= title->x && title->x <= q.r && q.t <= title->y + 0.004 && title->y <= q.b
                     && area(q) < body * 0.5;
            }
            CHECK_MESSAGE(plate, "the name tab's plate (under the title) takes the Background setting");
            host.shutdown();
        }
    }
}
