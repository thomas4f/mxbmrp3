// ============================================================================
// tests/integration/tests/html_ui_test.cpp
// THE SETTINGS MENU AS PAGES OF MX BIKES HTML-UI, THROUGH A STAND-IN FOR IT.
//
// HTML-UI is another author's plugin; MXBMRP3 only attaches to it when the game
// already loaded it (core/html_ui_bridge.h). Here a table of the published
// API (version 1) stands in: MXBMRP3_Test_HtmlUiAttach connects the bridge to
// it, every Publish is captured, and the test sends events through the callback
// the bridge registered -- the path HTML-UI's frame takes.
//
// What can go wrong, and what each case pins:
//   - a page with no items, or two items sharing an id (the page could not
//     tell them apart, and a click would change the wrong row);
//   - an event that changes nothing, or changes a different row than the one
//     shown (the change goes through the menu's own click regions, so a shifted
//     region index is exactly this bug);
//   - a malformed or unknown event that does something (it must do nothing);
//   - the floating window and the menu both open on the same rows;
//   - a detach that leaves HTML-UI calling into an unregistered handle;
//   - a Reset that resets nothing, a change made elsewhere never reaching the
//     page, or the open menu left on the page's tab after a change.
// The menu-time look (a thread timer) outliving a DLL unloaded without
// Shutdown() is pinned in teardown_test.cpp, whose case waits for the workers
// to park first.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"

#include <cctype>
#include <set>
#include <string>
#include <vector>

namespace {

using json = nlohmann::json;

// HTML-UI's plugin API, version 1, as published (html_ui_bridge.h declares the same).
using EventFn = void (*)(int handle, const char* eventJson, void* user);
struct FakeApi {
    int version;
    int (*Register)(const char*, const char*, const char*, const char*);
    void (*Publish)(int, const char*);
    int (*Poll)(int, char*, int);
    int (*IsShown)(int);
    void (*Unregister)(int);
    void (*SetCallback)(int, EventFn, void*);
    // Versions 2-4, laid out as published; only GetInputCapture is called.
    int (*ShowWindow)(int, const char*);
    int (*GetUiHidden)();
    int (*SetUiHidden)(int, int);
    int (*ToggleUiHidden)(int);
    int (*AddUiListener)(void (*)(int, const char*, void*), void*);
    void (*RemoveUiListener)(void (*)(int, const char*, void*), void*);
    int (*OpenWindow)(int, const char*);
    int (*CloseWindow)(int);
    int (*GetWindowState)(int, void*);
    int (*GetInputCapture)();
};

constexpr int FAKE_HANDLE = 7;
std::string g_registeredId;
std::string g_lastPublish;
int g_publishCount = 0;
int g_unregistered = 0;
int g_shown = 1;
EventFn g_callback = nullptr;
void* g_user = nullptr;

int fakeRegister(const char* id, const char*, const char*, const char*) {
    g_registeredId = id ? id : "";
    return FAKE_HANDLE;
}
void fakePublish(int handle, const char* jsonText) {
    if (handle != FAKE_HANDLE || !jsonText) return;
    g_lastPublish = jsonText;
    ++g_publishCount;
}
int fakePoll(int, char*, int) { return 0; }
int fakeIsShown(int) { return g_shown; }
void fakeUnregister(int handle) { if (handle == FAKE_HANDLE) ++g_unregistered; }
void fakeSetCallback(int handle, EventFn fn, void* user) {
    if (handle != FAKE_HANDLE) return;
    g_callback = fn;
    g_user = user;
}

int g_capture = 0;   // what GetInputCapture answers
int fakeGetInputCapture() { return g_capture; }

// Version 1 for the pages (nothing past SetCallback is read); version 4 for the
// input question; version 3 for an HTML-UI too old to be asked it.
const FakeApi g_api = { 1, &fakeRegister, &fakePublish, &fakePoll, &fakeIsShown, &fakeUnregister, &fakeSetCallback,
                        nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };
const FakeApi g_api4 = { 4, &fakeRegister, &fakePublish, &fakePoll, &fakeIsShown, &fakeUnregister, &fakeSetCallback,
                         nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                         &fakeGetInputCapture };
// A version-3 table with something in the version-4 slot, standing for the
// memory past a real one's end.
const FakeApi g_api3 = { 3, &fakeRegister, &fakePublish, &fakePoll, &fakeIsShown, &fakeUnregister, &fakeSetCallback,
                         nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                         &fakeGetInputCapture };

// Send one event as HTML-UI would; the bridge answers with a Publish.
json send(const json& event) {
    REQUIRE(g_callback != nullptr);
    const std::string text = event.dump();
    g_callback(FAKE_HANDLE, text.c_str(), g_user);
    return json::parse(g_lastPublish);
}

const json* findItem(const json& page, const std::string& id) {
    for (const json& it : page["items"]) {
        if (it.value("id", std::string()) == id) return &it;
    }
    return nullptr;
}

}  // namespace

TEST_CASE("HTML-UI pages describe the menu and apply changes through it") {
    const char* saveWin = "Z:\\tmp\\mxbmrp3-tests\\html_ui\\";
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup(saveWin);
    REQUIRE_MESSAGE(host.hasHtmlUi(), "MXBMRP3_Test_HtmlUiAttach not exported (test build?)");

    host.htmlUiAttach(&g_api);
    REQUIRE(g_callback != nullptr);
    CHECK(g_registeredId == "mxbmrp3");

    // ON ATTACH: the page list only (a page's rows are walked when it opens).
    const json first = json::parse(g_lastPublish);
    REQUIRE(first["pages"].is_array());
    REQUIRE(first["pages"].size() >= 5);
    CHECK_FALSE(first.contains("items"));
    CHECK(first["pages"][0].value("group", std::string()) == "Global");
    CHECK(first["profiles"]["list"].size() >= 2);

    // EVERY PAGE has rows, each row id is unique on its page, and every
    // interactive row carries one.
    std::vector<std::string> pageIds;
    for (const json& p : first["pages"]) pageIds.push_back(p.value("id", std::string()));
    for (const std::string& pid : pageIds) {
        CAPTURE(pid);
        const json page = send({ { "type", "page" }, { "page", pid } });
        CHECK(page.value("page", std::string()) == pid);
        REQUIRE(page["items"].is_array());
        CHECK(page["items"].size() >= 1);
        std::set<std::string> ids;
        for (const json& it : page["items"]) {
            const std::string type = it.value("type", std::string());
            if (type == "heading" || type == "note") continue;
            const std::string id = it.value("id", std::string());
            CAPTURE(it.dump());
            CHECK_FALSE(id.empty());
            CHECK(ids.insert(id).second);
        }
        // Every row of a long tab, not only those its list scrolls into view.
        if (pid == "Widgets") {
            int toggles = 0;
            for (const json& it : page["items"]) toggles += it.value("type", std::string()) == "toggle";
            CHECK(toggles >= 40);
        }
    }

    SUBCASE("a toggle set from the page flips that row, and only on a change") {
        bool done = false;
        for (const std::string& pid : pageIds) {
            const json page = send({ { "type", "page" }, { "page", pid } });
            for (const json& it : page["items"]) {
                if (it.value("type", std::string()) != "toggle" || !it.value("enabled", true)) continue;
                const std::string id = it["id"];
                const bool was = it.value("value", false);
                CAPTURE(pid);
                CAPTURE(id);
                // Setting the value it already has is not a click.
                const json same = send({ { "type", "set" }, { "id", id }, { "value", was } });
                REQUIRE(findItem(same, id));
                CHECK(findItem(same, id)->value("value", !was) == was);
                const json flipped = send({ { "type", "set" }, { "id", id }, { "value", !was } });
                REQUIRE(findItem(flipped, id));
                CHECK(findItem(flipped, id)->value("value", was) == !was);
                const json back = send({ { "type", "set" }, { "id", id }, { "value", was } });
                REQUIRE(findItem(back, id));
                CHECK(findItem(back, id)->value("value", !was) == was);
                done = true;
                break;
            }
            if (done) break;
        }
        CHECK_MESSAGE(done, "no page offered an enabled toggle");
    }

    SUBCASE("a choice set from the page picks that entry") {
        bool done = false;
        for (const std::string& pid : pageIds) {
            const json page = send({ { "type", "page" }, { "page", pid } });
            for (const json& it : page["items"]) {
                if (it.value("type", std::string()) != "choice" || !it.value("enabled", true)) continue;
                const std::string id = it["id"];
                const int was = it.value("value", 0);
                const int want = (was + 1) % static_cast<int>(it["options"].size());
                CAPTURE(pid);
                CAPTURE(id);
                const json picked = send({ { "type", "set" }, { "id", id }, { "value", want } });
                REQUIRE(findItem(picked, id));
                CHECK(findItem(picked, id)->value("value", -1) == want);
                const json back = send({ { "type", "set" }, { "id", id }, { "value", was } });
                REQUIRE(findItem(back, id));
                CHECK(findItem(back, id)->value("value", -1) == was);
                done = true;
                break;
            }
            if (done) break;
        }
        CHECK_MESSAGE(done, "no page offered an enabled choice");
    }

    SUBCASE("no row is a stepper the page can change: the menu has no arrows") {
        // A "stepper" is a row the page shows but cannot change (a status, a
        // slider wider than the page's 1000 positions). Every setting is a
        // toggle, a choice, a number, a colour, text or a key.
        for (const std::string& pid : pageIds) {
            const json page = send({ { "type", "page" }, { "page", pid } });
            for (const json& it : page["items"]) {
                if (it.value("type", std::string()) != "stepper") continue;
                CAPTURE(pid);
                CAPTURE(it.dump());
                CHECK_FALSE(it.value("enabled", true));
            }
        }
    }

    SUBCASE("the web server port is typed: a port in range takes, anything else is refused") {
        const std::string id = "General/general.web_port";
        const json page = send({ { "type", "page" }, { "page", "General" } });
        const json* field = findItem(page, id);
        REQUIRE(field);
        CHECK(field->value("type", std::string()) == "text");
        const std::string was = field->value("value", std::string());
        const json set = send({ { "type", "set" }, { "id", id }, { "value", "9001" } });
        REQUIRE(findItem(set, id));
        CHECK(findItem(set, id)->value("value", std::string()) == "9001");
        for (const char* bad : { "80", "abc", "70000", "" }) {
            CAPTURE(bad);
            const json refused = send({ { "type", "set" }, { "id", id }, { "value", bad } });
            CHECK(findItem(refused, id)->value("value", std::string()) == "9001");
        }
        send({ { "type", "set" }, { "id", id }, { "value", was } });
    }

    SUBCASE("unknown ids and malformed events change nothing") {
        const json before = send({ { "type", "page" }, { "page", pageIds[0] } });
        const json after = send({ { "type", "set" }, { "id", "no_such_row" }, { "value", true } });
        CHECK(after["items"] == before["items"]);
        const int count = g_publishCount;
        g_callback(FAKE_HANDLE, "{not json", g_user);
        g_callback(FAKE_HANDLE, R"({"type":"hover","id":"x"})", g_user);   // no event of ours
        g_callback(FAKE_HANDLE + 1, R"({"type":"page","page":"General"})", g_user);   // not our handle
        CHECK(g_publishCount == count);

        // A field of the wrong type is ignored, not thrown across the page.
        for (const json& it : before["items"]) {
            if (it.value("type", std::string()) != "toggle" || !it.value("enabled", true)) continue;
            const std::string id = it["id"];
            const int published = g_publishCount;
            const json typed = send({ { "type", "set" }, { "id", id }, { "value", "yes" } });
            CHECK(g_publishCount == published + 1);   // ignored, not thrown: the page still gets an answer
            REQUIRE(findItem(typed, id));
            CHECK(findItem(typed, id)->value("value", false) == it.value("value", false));
            send({ { "type", "step" }, { "id", id }, { "dir", 1 } });   // a type the page no longer sends
            send({ { "type", "set" }, { "id", id }, { "value", it.value("value", false) } });
            break;
        }
    }

    SUBCASE("an id names its page: unique across pages, applied to that page") {
        std::set<std::string> all;
        for (const std::string& pid : pageIds) {
            const json page = send({ { "type", "page" }, { "page", pid } });
            for (const json& it : page["items"]) {
                const std::string type = it.value("type", std::string());
                if (type == "heading" || type == "note") continue;
                CAPTURE(it.dump());
                CHECK(all.insert(it.value("id", std::string())).second);
            }
        }
        // A toggle of one page, set while another page is shown that has a row of
        // the same name ("common.visible"): the page in the id decides which.
        const auto bare = [](const std::string& id) { return id.substr(id.find('/') + 1); };
        bool done = false;
        for (size_t a = 0; a < pageIds.size() && !done; ++a) {
            const json own = send({ { "type", "page" }, { "page", pageIds[a] } });
            for (const json& it : own["items"]) {
                if (it.value("type", std::string()) != "toggle" || !it.value("enabled", true)) continue;
                const std::string id = it["id"];
                for (size_t b = 0; b < pageIds.size() && !done; ++b) {
                    if (b == a) continue;
                    const json other = send({ { "type", "page" }, { "page", pageIds[b] } });
                    const json* twin = findItem(other, pageIds[b] + "/" + bare(id));
                    if (!twin || twin->value("type", std::string()) != "toggle") continue;
                    CAPTURE(id);
                    const bool was = it.value("value", false);
                    const json after = send({ { "type", "set" }, { "id", id }, { "value", !was } });
                    CHECK(after.value("page", std::string()) == pageIds[a]);
                    REQUIRE(findItem(after, id));
                    CHECK(findItem(after, id)->value("value", was) == !was);
                    const json otherAfter = send({ { "type", "page" }, { "page", pageIds[b] } });
                    CHECK(otherAfter["items"] == other["items"]);   // the shown page's twin untouched
                    send({ { "type", "set" }, { "id", id }, { "value", was } });
                    done = true;
                }
                break;
            }
        }
        CHECK_MESSAGE(done, "no toggle shares its name with another page's");
    }

    SUBCASE("a change from the page leaves an open menu open, on its own tab") {
        host.showSettings(true);
        host.draw();
        REQUIRE(host.settingsVisible());
        const std::string menuTab = host.activeTab();
        const json page = send({ { "type", "page" }, { "page", pageIds.back() } });
        const auto flipTwice = [&]() {
            for (const json& it : page["items"]) {
                if (it.value("type", std::string()) != "toggle" || !it.value("enabled", true)) continue;
                const std::string id = it["id"];
                const bool was = it.value("value", false);
                send({ { "type", "set" }, { "id", id }, { "value", !was } });
                send({ { "type", "set" }, { "id", id }, { "value", was } });
                return;
            }
        };
        flipTwice();   // once first, so the footer's Save/Saved has settled
        host.draw();
        const std::string regions = host.regionSignature();
        REQUIRE_FALSE(regions.empty());
        flipTwice();
        // The open menu's own panel, before any frame: its clicks land where it shows.
        CHECK(host.regionSignature() == regions);
        host.draw();
        CHECK(host.settingsVisible());
        CHECK(host.activeTab() == menuTab);
        host.showSettings(false);
    }

    SUBCASE("a page's Reset puts its rows back") {
        bool done = false;
        for (const std::string& pid : pageIds) {
            const json page = send({ { "type", "page" }, { "page", pid } });
            if (!findItem(page, pid + "/reset_tab")) continue;
            for (const json& it : page["items"]) {
                if (it.value("type", std::string()) != "toggle" || !it.value("enabled", true)) continue;
                const std::string id = it["id"];
                const bool was = it.value("value", false);
                CAPTURE(id);
                const json flipped = send({ { "type", "set" }, { "id", id }, { "value", !was } });
                REQUIRE(findItem(flipped, id));
                REQUIRE(findItem(flipped, id)->value("value", was) == !was);
                const json reset = send({ { "type", "press" }, { "id", pid + "/reset_tab" } });
                REQUIRE(findItem(reset, id));
                CHECK(findItem(reset, id)->value("value", !was) == was);
                done = true;
                break;
            }
            if (done) break;
        }
        CHECK_MESSAGE(done, "no page with a Reset offered an enabled toggle");
    }

    SUBCASE("the profile chooser switches the active profile") {
        const json page = send({ { "type", "page" }, { "page", pageIds[0] } });
        const int was = page["profiles"].value("active", 0);
        const int other = was == 0 ? 1 : 0;
        const json switched = send({ { "type", "profile" }, { "index", other } });
        CHECK(switched["profiles"].value("active", -1) == other);
        const json back = send({ { "type", "profile" }, { "index", was } });
        CHECK(back["profiles"].value("active", -1) == was);
    }

    SUBCASE("the floating window hides the menu while it is open, and gives it back") {
        host.showSettings(true);
        host.draw();
        REQUIRE(host.settingsVisible());
        send({ { "type", "preview" }, { "on", true }, { "page", pageIds[0] } });
        CHECK_FALSE(host.settingsVisible());
        send({ { "type", "preview" }, { "on", false } });
        CHECK(host.settingsVisible());
        host.showSettings(false);
    }

    SUBCASE("a window closed without its preview-off still gives the menu back") {
        host.showSettings(true);
        host.draw();
        send({ { "type", "preview" }, { "on", true }, { "page", pageIds[0] } });
        CHECK_FALSE(host.settingsVisible());
        g_callback(FAKE_HANDLE, R"({"type":"close"})", g_user);
        CHECK(host.settingsVisible());
        host.showSettings(false);
    }

    SUBCASE("a slider is set to a value, as a drag sets it") {
        bool done = false;
        for (const std::string& pid : pageIds) {
            const json page = send({ { "type", "page" }, { "page", pid } });
            for (const json& it : page["items"]) {
                if (it.value("type", std::string()) != "number" || !it.value("enabled", true)) continue;
                CHECK(it.value("slider", false));
                const double lo = it["min"], hi = it["max"], was = it["value"];
                CHECK(hi > lo);
                CHECK(it.value("step", 0.0) > 0.0);
                const double target = (was > lo) ? lo : hi;
                const std::string id = it["id"];
                CAPTURE(id);
                const json moved = send({ { "type", "set" }, { "id", id }, { "value", target } });
                REQUIRE(findItem(moved, id));
                CHECK(findItem(moved, id)->value("value", was) == doctest::Approx(target).epsilon(1e-4));
                CHECK(findItem(moved, id)->value("text", std::string()) != it.value("text", std::string()));
                const json back = send({ { "type", "set" }, { "id", id }, { "value", was } });
                CHECK(findItem(back, id)->value("value", lo) == doctest::Approx(was).epsilon(1e-4));
                done = true;
                break;
            }
            if (done) break;
        }
        CHECK_MESSAGE(done, "no slider on any page");
    }

    SUBCASE("a hotkey takes a key and a pad button") {
        const json page = send({ { "type", "page" }, { "page", "Hotkeys" } });
        REQUIRE(page.value("page", std::string()) == "Hotkeys");
        const json* key = nullptr;
        const json* pad = nullptr;
        for (const json& it : page["items"]) {
            if (!key && it.value("type", std::string()) == "key") key = &it;
            if (!pad && it.value("type", std::string()) == "choice" &&
                it.value("id", std::string()).find(".gamepad") != std::string::npos) pad = &it;
        }
        REQUIRE(key);
        REQUIRE(pad);
        const std::string keyId = (*key)["id"], padId = (*pad)["id"];
        CHECK(keyId.find(".keyboard") != std::string::npos);
        const json bound = send({ { "type", "bind" }, { "id", keyId }, { "key", "F7" }, { "vk", 0x76 } });
        REQUIRE(findItem(bound, keyId));
        CHECK(findItem(bound, keyId)->value("text", std::string()) == "F7");
        // A key a binding cannot take (Escape), or a bind sent to a list: nothing.
        send({ { "type", "bind" }, { "id", keyId }, { "key", "Esc" }, { "vk", 0x1B } });
        const json kept = send({ { "type", "bind" }, { "id", padId }, { "key", "F8" }, { "vk", 0x77 } });
        CHECK(findItem(kept, keyId)->value("text", std::string()) == "F7");
        CHECK(*findItem(kept, padId) == *findItem(bound, padId));

        const json& options = (*findItem(bound, padId))["options"];
        REQUIRE(options.size() == 15);   // None and every bindable button
        const json picked = send({ { "type", "set" }, { "id", padId }, { "value", 11 } });
        CHECK(findItem(picked, padId)->value("value", -1) == 11);
        const json cleared = send({ { "type", "set" }, { "id", padId }, { "value", 0 } });
        CHECK(findItem(cleared, padId)->value("value", -1) == 0);
    }

    SUBCASE("a chat channel is set from its text field, as a commit sets it") {
        const json page = send({ { "type", "page" }, { "page", "Stream Chat" } });
        const json* field = nullptr;
        for (const json& it : page["items"]) {
            if (it.value("type", std::string()) == "text" &&
                it.value("id", std::string()).find("twitch.channel") != std::string::npos) field = &it;
        }
        REQUIRE(field);
        const std::string id = (*field)["id"];
        const json set = send({ { "type", "set" }, { "id", id }, { "value", "https://twitch.tv/Some_Name\t" } });
        REQUIRE(findItem(set, id));
        CHECK(findItem(set, id)->value("value", std::string()) == "some_name");   // the commit's normalizing
        const json cleared = send({ { "type", "set" }, { "id", id }, { "value", "" } });
        CHECK(findItem(cleared, id)->value("value", std::string()).empty());
    }

    SUBCASE("the share's name is set from its text field, as the menu's filter takes it") {
        const json page = send({ { "type", "page" }, { "page", "Share" } });
        const json* field = nullptr;
        for (const json& it : page["items"]) {
            if (it.value("type", std::string()) == "text" &&
                it.value("id", std::string()).find("share.name") != std::string::npos) field = &it;
        }
        REQUIRE(field);
        CHECK(field->value("maxlen", 0) == 24);
        const std::string id = (*field)["id"];
        // ';' would start an INI comment; past 24 characters is cut.
        const json set = send({ { "type", "set" }, { "id", id }, { "value", "  Race;night setup with a long tail  " } });
        REQUIRE(findItem(set, id));
        CHECK(findItem(set, id)->value("value", std::string()) == "Racenight setup with a l");
    }

    SUBCASE("the Rumble grid: every cell a slider, a split opening Front and Rear") {
        const json page = send({ { "type", "page" }, { "page", "Rumble" } });
        for (const char* cell : { "Rumble/bumps.light", "Rumble/bumps.heavy", "Rumble/bumps.min", "Rumble/bumps.max",
                                  "Rumble/surface.max" }) {
            CAPTURE(cell);
            REQUIRE(findItem(page, cell));
            CHECK(findItem(page, cell)->value("type", std::string()) == "number");
        }
        REQUIRE(findItem(page, "Rumble/bumps.split"));
        CHECK(findItem(page, "Rumble/bumps.split")->value("value", true) == false);
        const json split = send({ { "type", "set" }, { "id", "Rumble/bumps.split" }, { "value", true } });
        CHECK(findItem(split, "Rumble/bumps.split")->value("value", false) == true);
        CHECK(findItem(split, "Rumble/bumps_front.light"));
        CHECK(findItem(split, "Rumble/bumps_rear.max"));
        CHECK_FALSE(findItem(split, "Rumble/bumps.light"));
        const json merged = send({ { "type", "set" }, { "id", "Rumble/bumps.split" }, { "value", false } });
        CHECK(findItem(merged, "Rumble/bumps.light"));
    }

    SUBCASE("the Riders lists: track a server player, colour and remove them") {
        host.addEntry(12, "Page Rider");
        const json page = send({ { "type", "page" }, { "page", "Riders" } });
        const std::string player = "Riders/player.page_rider";
        REQUIRE(findItem(page, player));
        CHECK(findItem(page, player)->value("value", true) == false);
        const json tracked = send({ { "type", "set" }, { "id", player }, { "value", true } });
        CHECK(findItem(tracked, player)->value("value", false) == true);
        const std::string color = "Riders/tracked.page_rider.color";
        const std::string remove = "Riders/tracked.page_rider.remove";
        // The rider's colour: a palette (every entry a swatch), picked in either case.
        REQUIRE(findItem(tracked, color));
        const json& swatch = *findItem(tracked, color);
        CHECK(swatch.value("type", std::string()) == "color");
        const json& palette = swatch["palette"];
        REQUIRE(palette.size() >= 2);
        const std::string other = palette[0] == swatch["value"] ? palette[1] : palette[0];
        std::string upper = other;
        for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        const json picked = send({ { "type", "set" }, { "id", color }, { "value", upper } });
        CHECK(findItem(picked, color)->value("value", std::string()) == other);
        const json off = send({ { "type", "set" }, { "id", color }, { "value", "#123457" } });   // not in it
        CHECK(findItem(off, color)->value("value", std::string()) == other);
        CHECK(findItem(tracked, "Riders/tracked.page_rider.shape"));
        REQUIRE(findItem(tracked, remove));
        const json gone = send({ { "type", "press" }, { "id", remove } });
        CHECK_FALSE(findItem(gone, remove));
        CHECK(findItem(gone, player)->value("value", true) == false);
    }

    SUBCASE("the footer: Save while there is something to save, then Saved") {
        const json page = send({ { "type", "page" }, { "page", pageIds[0] } });
        for (const json& it : page["items"]) {
            if (it.value("type", std::string()) != "toggle" || !it.value("enabled", true)) continue;
            const std::string id = it["id"];
            const bool was = it.value("value", false);
            send({ { "type", "set" }, { "id", id }, { "value", !was } });
            const json dirty = send({ { "type", "set" }, { "id", id }, { "value", was } });
            REQUIRE(dirty.contains("actions"));
            CHECK(dirty["actions"][0].value("id", std::string()) == "save");
            CHECK_FALSE(dirty.contains("status"));
            const json saved = send({ { "type", "action" }, { "id", "save" }, { "page", pageIds[0] } });
            CHECK_FALSE(saved.contains("actions"));
            CHECK(saved.value("status", std::string()) == "Saved");
            break;
        }
    }

    SUBCASE("a change made elsewhere is republished while the page shows, and only then") {
        send({ { "type", "open" }, { "page", pageIds[0] } });
        const int count = g_publishCount;
        host.draw();   // nothing changed: no publish
        CHECK(g_publishCount == count);
        host.showSettings(true);   // the menu's own state is no setting either
        host.draw();
        host.showSettings(false);
        host.draw();
        CHECK(g_publishCount == count);

        REQUIRE(host.injectHotkey("standings"));   // a setting (Standings on/off), changed by its hotkey
        host.draw();
        host.draw();
        CHECK(g_publishCount == count + 1);
        // A change made in the menu marks the settings changed; the HUDs' on/off
        // stays as it was, so only the change serial can tell.
        REQUIRE(host.setHudOpacity("standings_hud", 0.5f));
        host.markDirty();
        host.draw();
        host.draw();
        CHECK(g_publishCount == count + 2);

        g_shown = 0;   // nobody looking: no description built
        REQUIRE(host.injectHotkey("standings"));
        host.markDirty();
        host.draw();
        host.draw();
        CHECK(g_publishCount == count + 2);
        g_shown = 1;   // shown again: caught up once
        host.draw();
        host.draw();
        CHECK(g_publishCount == count + 3);
    }

    // DETACH unregisters exactly once.
    const int before = g_unregistered;
    host.htmlUiAttach(nullptr);
    CHECK(g_unregistered == before + 1);
    host.shutdown();
}

// While HTML-UI's own interface has the input (its chat line, its plugin
// window), a key the player presses there is not a hotkey of ours: the plugin
// treats it as it treats another program's key. A version-1 HTML-UI has no
// such question and changes nothing.
TEST_CASE("HTML-UI: no hotkey fires while its interface has the input") {
    constexpr int VK_F10_KEY = 0x79;
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.hasKeyHooks());
    REQUIRE(host.hasSetSettingsKey());
    CreateDirectoryA("Z:\\tmp\\mxbmrp3-tests\\html_ui_keys", nullptr);
    host.startup("Z:\\tmp\\mxbmrp3-tests\\html_ui_keys\\");
    host.injectKeys(true);
    host.setSettingsKey(VK_F10_KEY, 0);
    host.forceFocus(1);
    const auto press = [&host]() {
        host.draw();   // a frame with the key up first: the baseline a returning focus takes
        host.holdKey(VK_F10_KEY, true);
        host.draw();
        host.draw();   // processed on the frame after the press
        host.holdKey(VK_F10_KEY, false);
        host.draw();
    };
    host.draw();
    host.draw();

    g_capture = 1;   // the keyboard is HTML-UI's
    host.htmlUiAttach(&g_api4);
    press();
    CHECK_FALSE(host.settingsVisible());
    g_capture = 2;   // the controller is, too: its window navigated by pad
    press();
    CHECK_FALSE(host.settingsVisible());

    g_capture = 0;   // given back: the same press is ours again
    press();
    CHECK(host.settingsVisible());
    host.showSettings(false);
    host.draw();

    // An HTML-UI of version 3 is never asked: its table ends before the
    // question, so the slot is past its end. Here the slot holds an answer of 1,
    // which only a reader that ignores the version would take.
    g_capture = 1;
    host.htmlUiAttach(&g_api3);
    press();
    CHECK(host.settingsVisible());

    host.htmlUiAttach(nullptr);
    g_capture = 0;
    host.shutdown();
}
