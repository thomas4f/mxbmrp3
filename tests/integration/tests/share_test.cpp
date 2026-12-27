// ============================================================================
// tests/integration/tests/share_test.cpp
// SHARE (core/settings_share.cpp, Settings > Share): one player's
// layout, rumble, spotter, director and helmet tunes out as plain text, into
// another player's game as named presets.
//
// What it must hold, with the settings FILE as the oracle:
//   - a share carries each part's allow-list and nothing else: never a pad,
//     an on/off, a voice, hotkeys, units, accounts or the companion window;
//   - an import never loses the player's own: each part is kept as My ...
//     first, and picking My ... puts it back;
//   - every value lands inside its slider's range, whatever the text said;
//   - only what an import wrote can be removed, and a name never overwrites a
//     preset the player made or the plugin ships;
//   - Paste reads share text only: a path, even to a real share file, is
//     never opened (a UNC path would reach the sharer's machine over SMB).
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "ini.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

namespace {

constexpr int LAYOUT = 0, RUMBLE = 1, SPOTTER = 2, DIRECTOR = 3, HELMET = 4;
constexpr int ALL = 0x1F;
constexpr int MY_SETUP = 1, PRESET = 2, PRESET_CUSTOM = 3;
constexpr int READ_OK = 0, NOT_A_SHARE = 1, TOO_BIG = 2, EMPTY = 3;

int bit(int part) { return 1 << part; }

// A value, or "" where the file has none.
std::string get(const ini::Map& m, const char* section, const char* key) {
    const auto it = m.find({section, key});
    return it == m.end() ? std::string() : it->second;
}

const char* saveDir(const char* name) {
    static std::string paths[8];
    static int used = 0;
    std::string& p = paths[used++ % 8];
    p = std::string("Z:\\tmp\\mxbmrp3-tests\\share\\") + name + "\\";
    CreateDirectoryA("Z:\\tmp\\mxbmrp3-tests\\share", nullptr);
    CreateDirectoryA(p.c_str(), nullptr);
    return p.c_str();
}

std::string settingsPath(const char* save) { return std::string(save) + "mxbmrp3\\mxbmrp3_settings.ini"; }

// `text` with [section] key set to value (added at the section's end if absent).
std::string setKey(const std::string& text, const std::string& section, const std::string& key,
                   const std::string& value) {
    std::istringstream in(text);
    std::ostringstream out;
    std::string line, sec;
    bool done = false;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string t = ini::trim(line);
        if (!t.empty() && t[0] == '[') {
            if (sec == section && !done) { out << key << "=" << value << "\n"; done = true; }
            sec = t.substr(1, t.find(']') - 1);
        } else if (sec == section && !done && t.compare(0, key.size() + 1, key + "=") == 0) {
            out << key << "=" << value << "\n";
            done = true;
            continue;
        }
        out << line << "\n";
    }
    if (!done) {
        if (sec != section) out << "[" << section << "]\n";
        out << key << "=" << value << "\n";
    }
    return out.str();
}

// Every pack folder a case's imports add to the run's shared loose tree
// (plugins\mxbmrp3_data, CWD-relative), taken out again when the case ends, so a
// later file in the same run (preset_test, reset_tab_test) never lists them.
struct LooseTreeGuard {
    std::vector<std::string> before;
    static std::vector<std::string> folders() {
        std::vector<std::string> out;
        for (const char* root : {"presets", "rumble-presets", "spotter-presets", "director-presets", "helmet-presets"}) {
            const std::string dir = std::string("plugins\\mxbmrp3_data\\") + root + "\\";
            WIN32_FIND_DATAA fd;
            HANDLE h = FindFirstFileA((dir + "*").c_str(), &fd);
            if (h == INVALID_HANDLE_VALUE) continue;
            do {
                const std::string name = fd.cFileName;
                if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && name != "." && name != "..") out.push_back(dir + name);
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
        return out;
    }
    LooseTreeGuard() : before(folders()) {}
    ~LooseTreeGuard() {
        for (const std::string& dir : folders()) {
            if (std::find(before.begin(), before.end(), dir) != before.end()) continue;
            WIN32_FIND_DATAA fd;
            HANDLE h = FindFirstFileA((dir + "\\*").c_str(), &fd);
            if (h != INVALID_HANDLE_VALUE) {
                do {
                    if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileA((dir + "\\" + fd.cFileName).c_str());
                } while (FindNextFileA(h, &fd));
                FindClose(h);
            }
            RemoveDirectoryA(dir.c_str());
        }
    }
};

// The DLL's share hooks (core/test_hooks_share.cpp), by name.
struct Share {
    PluginHost& h;
    std::string build(const char* name, int parts) {
        auto f = h.sym<int (*)(const char*, int, char*, int)>("MXBMRP3_Test_ShareBuild");
        REQUIRE(f);
        const int n = f(name, parts, nullptr, 0);
        std::string out(static_cast<size_t>(n) + 1, '\0');
        f(name, parts, &out[0], n + 1);
        out.resize(static_cast<size_t>(n));
        return out;
    }
    int read(const std::string& pasted, std::string* name = nullptr, int* parts = nullptr, int* newer = nullptr) {
        auto f = h.sym<int (*)(const char*, char*, int, int*, int*)>("MXBMRP3_Test_ShareRead");
        REQUIRE(f);
        char buf[64] = {};
        int p = 0, nw = 0;
        const int r = f(pasted.c_str(), buf, sizeof(buf), &p, &nw);
        if (name) *name = buf;
        if (parts) *parts = p;
        if (newer) *newer = nw;
        return r;
    }
    int import(const std::string& pasted, int parts) {
        auto f = h.sym<int (*)(const char*, int)>("MXBMRP3_Test_ShareImport");
        REQUIRE(f);
        return f(pasted.c_str(), parts);
    }
    std::string missing(const std::string& pasted) {
        auto f = h.sym<int (*)(const char*, char*, int)>("MXBMRP3_Test_ShareMissingPacks");
        REQUIRE(f);
        char buf[256] = {};
        f(pasted.c_str(), buf, sizeof(buf));
        return buf;
    }
    std::string list(int part) {
        auto f = h.sym<int (*)(int, char*, int)>("MXBMRP3_Test_PartList");
        REQUIRE(f);
        char buf[2048] = {};
        f(part, buf, sizeof(buf));
        return buf;
    }
    bool apply(int part, const char* id) {
        auto f = h.sym<int (*)(int, const char*)>("MXBMRP3_Test_PartApply");
        REQUIRE(f);
        return f(part, id) == 1;
    }
    int state(int part, std::string* id = nullptr) {
        auto f = h.sym<int (*)(int, char*, int)>("MXBMRP3_Test_PartState");
        REQUIRE(f);
        char buf[64] = {};
        const int s = f(part, buf, sizeof(buf));
        if (id) *id = buf;
        return s;
    }
    bool remove(int part, const char* id) {
        auto f = h.sym<int (*)(int, const char*)>("MXBMRP3_Test_PartRemove");
        REQUIRE(f);
        return f(part, id) == 1;
    }
    bool hasMine(int part) {
        auto f = h.sym<int (*)(int)>("MXBMRP3_Test_PartHasMine");
        REQUIRE(f);
        return f(part) == 1;
    }
    void clipboard(bool use, const std::string& text = std::string()) {
        auto f = h.sym<void (*)(int, const char*)>("MXBMRP3_Test_ShareClipboard");
        REQUIRE(f);
        f(use ? 1 : 0, text.c_str());
    }
    std::string clipboardText() {
        auto f = h.sym<int (*)(char*, int)>("MXBMRP3_Test_ShareClipboardText");
        REQUIRE(f);
        const int n = f(nullptr, 0);
        std::string out(static_cast<size_t>(n) + 1, '\0');
        f(&out[0], n + 1);
        out.resize(static_cast<size_t>(n));
        return out;
    }
};

// A started host whose settings file got `edits` (section, key, value) and was
// read back in, as a player's own tune.
void startWith(PluginHost& host, const char* save,
               std::initializer_list<std::tuple<const char*, const char*, const char*>> edits) {
    REQUIRE(host.loaded());
    host.startup(save);
    REQUIRE(host.save());
    std::string text = ini::readFile(settingsPath(save));
    for (const auto& e : edits) text = setKey(text, std::get<0>(e), std::get<1>(e), std::get<2>(e));
    REQUIRE(ini::writeFile(settingsPath(save), text));
    host.loadSettings(save);
}

}  // namespace

TEST_CASE("share: a share carries each part's allow-list and nothing personal") {
    LooseTreeGuard loose;
    const char* save = saveDir("allow");
    PluginHost host(dllPath());
    // Sparse like a preset: what differs from the factory tune travels.
    startWith(host, save, {{"Rumble", "enabled", "1"}, {"Spotter", "volume", "37"},
                           {"Rumble", "susp_light_strength", "0.7"}, {"Spotter", "cat_timing", "0"},
                           {"Director", "holdSec", "9"}, {"HelmetOverlay", "helmetZoom", "0.2"}});
    Share share{host};
    const std::string text = share.build("Aiden", ALL);
    const ini::Map m = ini::parse(text);

    CHECK(m.at({"Share", "name"}) == "Aiden");
    CHECK(m.at({"Share", "parts"}) == "layout,rumble,spotter,director,helmet");
    CHECK(m.count({"Rumble", "susp_light_strength"}));
    CHECK(m.count({"Spotter", "cat_timing"}));
    CHECK(m.count({"Director", "holdSec"}));
    CHECK(m.count({"HelmetOverlay", "helmetZoom"}));
    // The player's own: their pad, their ears, their switches.
    for (const char* k : {"enabled", "use_per_bike_effects", "send_interval_ms", "controller"}) {
        CHECK_MESSAGE(!m.count({"Rumble", k}), k);
    }
    for (const char* k : {"enabled", "subtitles", "volume", "speed", "pack", "spoken_language", "tts_voice"}) {
        CHECK_MESSAGE(!m.count({"Spotter", k}), k);
    }
    CHECK_FALSE(m.count({"Director", "enabled"}));
    CHECK_FALSE(m.count({"HelmetOverlay", "visible"}));
    CHECK_FALSE(m.count({"HelmetOverlay", "helmetEnabled"}));
    for (const auto& e : m) {
        const std::string& sec = e.first.first;
        CHECK_MESSAGE(sec != "Hotkeys", e.first.second);
        CHECK_MESSAGE(sec != "Twitch", e.first.second);
        CHECK_MESSAGE(sec != "YouTube", e.first.second);
        CHECK_MESSAGE(sec != "Updates", e.first.second);
        CHECK_MESSAGE(e.first.second.compare(0, 9, "companion") != 0, e.first.second);
    }
    CHECK_FALSE(m.count({"Display", "speedUnit"}));
    CHECK_FALSE(m.count({"Display", "language"}));
    CHECK_FALSE(m.count({"General", "autoSave"}));

    // Only the ticked parts go.
    const ini::Map r = ini::parse(share.build("Aiden", bit(RUMBLE)));
    CHECK(r.at({"Share", "parts"}) == "rumble");
    for (const auto& e : r) {
        CHECK_MESSAGE((e.first.first == "Share" || e.first.first == "Settings" || e.first.first == "Rumble"),
                      e.first.first);
    }
    host.shutdown();
}

TEST_CASE("share: an import lands each part as a named preset and keeps the player's own") {
    LooseTreeGuard loose;
    const char* from = saveDir("from");
    std::string text;
    {
        PluginHost host(dllPath());
        startWith(host, from, {{"Rumble", "susp_light_strength", "0.7"}, {"Spotter", "cat_timing", "0"},
                               {"Director", "holdSec", "9"}, {"HelmetOverlay", "helmetZoom", "0.2"},
                               {"Display", "uiScale", "0.9"}});
        text = Share{host}.build("Lynds", ALL);
        host.shutdown();
    }

    const char* to = saveDir("to");
    PluginHost host(dllPath());
    startWith(host, to, {{"Rumble", "susp_light_strength", "0.2"}, {"Rumble", "enabled", "1"},
                         {"Spotter", "volume", "37"}, {"Director", "holdSec", "4"}});
    Share share{host};
    std::string name;
    int parts = 0;
    REQUIRE(share.read(text, &name, &parts) == READ_OK);
    CHECK(name == "Lynds");
    CHECK(parts == ALL);
    CHECK(share.import(text, ALL) == ALL);

    for (int p : {LAYOUT, RUMBLE, SPOTTER, DIRECTOR, HELMET}) {
        CAPTURE(p);
        CHECK(share.list(p).find("lynds=Lynds imported\n") != std::string::npos);
        std::string id;
        CHECK(share.state(p, &id) == PRESET);
        CHECK(id == "lynds");
    }
    REQUIRE(host.save());
    ini::Map m = ini::parse(ini::readFile(settingsPath(to)));
    CHECK(std::stof(m.at({"Rumble", "susp_light_strength"})) == doctest::Approx(0.7f));
    CHECK(m.at({"Spotter", "cat_timing"}) == "0");
    CHECK(m.at({"Director", "holdSec"}) == "9");
    CHECK(std::stof(m.at({"HelmetOverlay", "helmetZoom"})) == doctest::Approx(0.2f));
    CHECK(m.at({"Display", "uiScale"}) == "0.9");
    // The player's own switches came through untouched.
    CHECK(m.at({"Rumble", "enabled"}) == "1");
    CHECK(m.at({"Spotter", "volume"}) == "37");

    // My ... was kept before each pick, and comes back.
    CHECK(share.hasMine(RUMBLE));
    REQUIRE(share.apply(RUMBLE, "*my-setup"));
    REQUIRE(share.apply(DIRECTOR, "*my-setup"));
    CHECK(share.state(RUMBLE) == MY_SETUP);
    REQUIRE(host.save());
    m = ini::parse(ini::readFile(settingsPath(to)));
    CHECK(std::stof(m.at({"Rumble", "susp_light_strength"})) == doctest::Approx(0.2f));
    CHECK(m.at({"Director", "holdSec"}) == "4");

    // A change after the pick reads as custom.
    REQUIRE(share.apply(RUMBLE, "lynds"));
    REQUIRE(host.save());
    REQUIRE(ini::writeFile(settingsPath(to),
                           setKey(ini::readFile(settingsPath(to)), "Rumble", "susp_light_strength", "0.3")));
    host.loadSettings(to);
    CHECK(share.state(RUMBLE) == PRESET_CUSTOM);

    // It survives a restart as the active pick.
    host.shutdown();
    PluginHost again(dllPath());
    REQUIRE(again.loaded());
    again.startup(to);
    std::string id;
    Share{again}.state(SPOTTER, &id);
    CHECK(id == "lynds");
    again.shutdown();
}

TEST_CASE("share: values outside a slider's range land inside it, unknown keys stay out") {
    LooseTreeGuard loose;
    const char* save = saveDir("clamp");
    PluginHost host(dllPath());
    startWith(host, save, {});
    Share share{host};
    std::string text =
        "[Share]\nversion=1\nname=Wild\nparts=rumble,helmet\n\n[Settings]\nversion=13\n\n"
        "[Rumble]\nenabled=1\nsend_interval_ms=1\nsusp_light_strength=7\nsusp_max_input=-5\n"
        "rpm_max_input=inf\nadditive_blend=2\n\n"
        "[HelmetOverlay]\nvisible=1\nhelmetEnabled=FLIP\nhelmetZoom=99\nvisorTintOpacity=-1\n"
        "visorMode=42\nvisorTintColor=zz\n\n"
        "[Hotkeys]\ntoggle_all=F1\n\n[Updates]\ncheck=0\n";
    REQUIRE(host.save());
    const ini::Map before = ini::parse(ini::readFile(settingsPath(save)));
    // Both helmet switches the other way from the player's, so a leak would show.
    CHECK(get(before, "HelmetOverlay", "visible") == "0");
    text.replace(text.find("FLIP"), 4, get(before, "HelmetOverlay", "helmetEnabled") == "1" ? "0" : "1");
    CHECK(share.import(text, ALL) == (bit(RUMBLE) | bit(HELMET)));
    REQUIRE(host.save());
    const ini::Map m = ini::parse(ini::readFile(settingsPath(save)));

    CHECK(m.at({"Rumble", "enabled"}) == before.at({"Rumble", "enabled"}));
    CHECK(m.at({"Rumble", "send_interval_ms"}) == before.at({"Rumble", "send_interval_ms"}));
    CHECK(std::stof(m.at({"Rumble", "susp_light_strength"})) <= 1.0f);
    CHECK(std::stof(m.at({"Rumble", "susp_max_input"})) >= 0.0f);
    CHECK(std::isfinite(std::stof(m.at({"Rumble", "rpm_max_input"}))));
    CHECK(m.at({"HelmetOverlay", "visible"}) == before.at({"HelmetOverlay", "visible"}));
    CHECK(m.at({"HelmetOverlay", "helmetEnabled"}) == before.at({"HelmetOverlay", "helmetEnabled"}));
    CHECK(std::stof(m.at({"HelmetOverlay", "helmetZoom"})) < 99.0f);
    CHECK(std::stof(m.at({"HelmetOverlay", "visorTintOpacity"})) >= 0.0f);
    CHECK(std::atoi(m.at({"HelmetOverlay", "visorMode"}).c_str()) < 42);
    // A bad colour is the factory one, not garbage.
    CHECK(m.at({"HelmetOverlay", "visorTintColor"}) != "zz");
    CHECK(get(m, "Hotkeys", "toggle_all") == get(before, "Hotkeys", "toggle_all"));
    CHECK(get(m, "Updates", "check") == get(before, "Updates", "check"));
    host.shutdown();
}

TEST_CASE("share: Remove takes only what an import wrote, and a name never overwrites another's") {
    LooseTreeGuard loose;
    const char* save = saveDir("remove");
    // A preset the player put in Documents themselves, under the name a share
    // will arrive with.
    const std::string own = std::string(save) + "mxbmrp3\\rumble-presets\\aiden";
    CreateDirectoryA((std::string(save) + "mxbmrp3").c_str(), nullptr);
    CreateDirectoryA((std::string(save) + "mxbmrp3\\rumble-presets").c_str(), nullptr);
    CreateDirectoryA(own.c_str(), nullptr);
    REQUIRE(ini::writeFile(own + "\\rumble-preset.ini", "[pack]\nname=Aiden\n\n[Rumble]\nslide_heavy_strength=0.5\n"));

    PluginHost host(dllPath());
    startWith(host, save, {});
    Share share{host};
    host.reloadAssetLayouts();
    CHECK(share.list(RUMBLE).find("aiden=Aiden\n") != std::string::npos);

    const std::string text = "[Share]\nversion=1\nname=Aiden\n\n[Rumble]\nslide_heavy_strength=0.25\n";
    REQUIRE(share.import(text, ALL) == bit(RUMBLE));
    std::string id;
    CHECK(share.state(RUMBLE, &id) == PRESET);
    CHECK(id == "aiden-2");   // the player's own folder kept its name
    CHECK(share.list(RUMBLE).find("aiden-2=Aiden imported\n") != std::string::npos);

    // The same share again replaces the import, not another copy.
    REQUIRE(share.import(text, ALL) == bit(RUMBLE));
    CHECK(share.list(RUMBLE).find("aiden-3") == std::string::npos);

    CHECK_FALSE(share.remove(RUMBLE, "aiden"));   // the player's: refused
    CHECK(GetFileAttributesA((own + "\\rumble-preset.ini").c_str()) != INVALID_FILE_ATTRIBUTES);
    CHECK(share.remove(RUMBLE, "aiden-2"));
    CHECK(share.list(RUMBLE).find("aiden-2") == std::string::npos);
    CHECK(share.state(RUMBLE) != PRESET);   // back on the player's own
    CHECK(GetFileAttributesA((std::string(save) + "mxbmrp3\\rumble-presets\\aiden-2").c_str()) ==
          INVALID_FILE_ATTRIBUTES);
    host.shutdown();
}

TEST_CASE("share: Paste reads share text only, never a file it names") {
    LooseTreeGuard loose;
    const char* save = saveDir("paste");
    PluginHost host(dllPath());
    startWith(host, save, {});
    Share share{host};
    const std::string text = share.build("Smoksta", bit(DIRECTOR));

    // As pasted into a forum: fenced and with CRLF.
    std::string fenced = "```\r\n";
    for (char c : text) fenced += (c == '\n') ? std::string("\r\n") : std::string(1, c);
    fenced += "```\r\n";
    std::string name;
    int parts = 0;
    CHECK(share.read(fenced, &name, &parts) == READ_OK);
    CHECK(name == "Smoksta");
    CHECK(parts == bit(DIRECTOR));

    // A path to a real share file, as Explorer's "Copy as path" gives it, is
    // not opened: the paste is not share text, so it is refused as such.
    const std::string file = std::string(save) + "smoksta.txt";
    REQUIRE(ini::writeFile(file, text));
    CHECK(share.read("\"" + file + "\"") == NOT_A_SHARE);
    CHECK(share.read(file) == NOT_A_SHARE);
    CHECK(share.read("\\\\server\\share\\x.txt") == NOT_A_SHARE);
    CHECK(share.read("https://example.com/x.txt") == NOT_A_SHARE);

    CHECK(share.read("hello there") == NOT_A_SHARE);
    CHECK(share.read("[Rumble]\nenabled=1\n") == NOT_A_SHARE);   // a settings file is not a share
    CHECK(share.read("") == EMPTY);
    CHECK(share.read(std::string(300 * 1024, 'x')) == TOO_BIG);

    // Written by a newer plugin: what this one knows comes in.
    int newer = 0;
    const std::string future = "[Share]\nversion=9\nname=Next\n\n[Settings]\nversion=999\n\n"
                               "[Director]\nholdSec=7\nsomethingNew=1\n";
    CHECK(share.read(future, &name, &parts, &newer) == READ_OK);
    CHECK(newer == 1);
    CHECK(share.import(future, ALL) == bit(DIRECTOR));
    REQUIRE(host.save());
    CHECK(ini::parse(ini::readFile(settingsPath(save))).at({"Director", "holdSec"}) == "7");
    host.shutdown();
}

TEST_CASE("share: a layout that names packs this install lacks says so") {
    LooseTreeGuard loose;
    const char* save = saveDir("packs");
    PluginHost host(dllPath());
    startWith(host, save, {});
    Share share{host};
    const std::string text = "[Share]\nversion=1\nname=Art\n\n[Display]\npanelTheme=neon-nowhere\n\n"
                             "[GamepadWidget]\ngamepadPack=pad-nowhere\n";
    CHECK(share.missing(text) == "theme neon-nowhere, gamepad pad-nowhere");
    CHECK(share.missing("[Share]\nversion=1\nname=Plain\n\n[TimingHud]\nvisible=1\n").empty());
    host.shutdown();
}

TEST_CASE("share: Copy, Paste and Import from the Share tab") {
    LooseTreeGuard loose;
    const char* save = saveDir("menu");
    PluginHost host(dllPath());
    startWith(host, save, {{"Director", "holdSec", "8"}});
    Share share{host};
    share.clipboard(true);
    host.setActiveTab("Share");
    host.showSettings(true);
    host.draw();

    auto click = [&](const char* tooltip) {
        float x = 0, y = 0;
        REQUIRE_MESSAGE(host.settingsRegionCenter(tooltip, &x, &y), tooltip);
        host.clickAt(x, y);
    };
    click("share.copy");
    const std::string copied = share.clipboardText();
    CHECK(copied.find("[Share]") != std::string::npos);
    CHECK(copied.find("holdSec=8") != std::string::npos);
    // And saved as a file beside the settings.
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((std::string(save) + "mxbmrp3\\shared\\*.txt").c_str(), &fd);
    CHECK(h != INVALID_HANDLE_VALUE);
    if (h != INVALID_HANDLE_VALUE) FindClose(h);

    // Another player's director tune on the clipboard: Paste, then Import.
    share.clipboard(true, "[Share]\nversion=1\nname=Menu Pal\n\n[Director]\nholdSec=6\n");
    click("share.paste");
    click("share.import");
    std::string id;
    CHECK(share.state(DIRECTOR, &id) == PRESET);
    CHECK(id == "menu-pal");
    REQUIRE(host.save());
    CHECK(ini::parse(ini::readFile(settingsPath(save))).at({"Director", "holdSec"}) == "6");

    // The Director tab now opens with its Preset row, and Remove beside it: the
    // "x" at the end of that row (the Riders tab's mark), not a button on a row
    // of its own.
    host.showSettings(false);
    host.setActiveTab("Director");
    host.showSettings(true);
    host.draw();
    {
        float px = 0, py = 0, rx = 0, ry = 0;
        REQUIRE(host.settingsRegionCenter("share.preset", &px, &py));
        REQUIRE(host.settingsRegionCenter("share.remove", &rx, &ry));
        CHECK(ry == doctest::Approx(py));   // one row
        CHECK(rx > px);                     // at its end
    }
    click("share.remove");
    CHECK(share.list(DIRECTOR).find("menu-pal") == std::string::npos);
    share.clipboard(false);
    host.shutdown();
}

TEST_CASE("share: with Per-Bike rumble a rumble preset lands on the current bike") {
    LooseTreeGuard loose;
    const char* save = saveDir("perbike");
    PluginHost host(dllPath());
    startWith(host, save, {});
    Share share{host};
    host.eventInit("Share Track", "Rider", 1600.0f, 2, "Test 450");
    host.rumbleSetPerBike(true);
    REQUIRE(host.save());
    const std::string globalBefore = get(ini::parse(ini::readFile(settingsPath(save))), "Rumble", "susp_light_strength");

    REQUIRE(share.import("[Share]\nversion=1\nname=Bike Tune\n\n[Rumble]\nsusp_light_strength=0.55\n", ALL) ==
            bit(RUMBLE));
    // The bike's own tune took it (what the Effects table edits in Per-Bike) ...
    CHECK(host.rumbleActiveBumpsLight() == doctest::Approx(0.55f));
    std::string id;
    CHECK(share.state(RUMBLE, &id) == PRESET);
    CHECK(id == "bike-tune");
    // ... the global one did not.
    REQUIRE(host.save());
    CHECK(get(ini::parse(ini::readFile(settingsPath(save))), "Rumble", "susp_light_strength") == globalBefore);

    // Another bike has its own tune: the row reads that one, not the last bike's.
    host.eventInit("Share Track", "Rider", 1600.0f, 2, "Other 250");
    CHECK(host.rumbleActiveBumpsLight() != doctest::Approx(0.55f));
    CHECK(share.state(RUMBLE) != PRESET);
    host.shutdown();
}

// Every slider of a part's tab pushed to its end, shared and imported back: the
// values must come back as they were. A range in the share's allow-list
// narrower than the slider's would clamp a tune a player can set in the menu
// (the review's ask, 23 Dec 2026).
TEST_CASE("share: each tab's sliders, at both ends, survive a share") {
    LooseTreeGuard loose;
    const char* save = saveDir("ranges");
    PluginHost host(dllPath());
    // Live, so their sliders take clicks: subtitles alone wake the spotter's.
    startWith(host, save, {{"Spotter", "subtitles", "1"}, {"Director", "enabled", "1"}});
    Share share{host};
    struct Tab { std::string name; int part; const char* section; };
    for (const Tab& tab : {Tab{"Rumble", RUMBLE, "Rumble"}, Tab{"Helmet", HELMET, "HelmetOverlay"},
                           Tab{"Spotter", SPOTTER, "Spotter"}, Tab{"Director", DIRECTOR, "Director"}}) {
        for (bool up : {true, false}) {
            CAPTURE(tab.name);
            CAPTURE(up);
            // Tab before show(), so the menu opens with that tab's regions built.
            host.showSettings(false);
            host.setActiveTab(tab.name.c_str());
            host.showSettings(true);
            host.draw();
            const int sliders = host.sliderCount();
            REQUIRE(sliders > 0);
            for (int i = 0; i < sliders; ++i) {
                for (int step = 0; step < 400 && host.stepSlider(i, up); ++step) {}
            }
            REQUIRE(host.save());
            const ini::Map set = ini::parse(ini::readFile(settingsPath(save)));
            const std::string text = share.build(up ? "Ends Hi" : "Ends Lo", bit(tab.part));
            REQUIRE(share.import(text, bit(tab.part)) == bit(tab.part));
            REQUIRE(host.save());
            const ini::Map back = ini::parse(ini::readFile(settingsPath(save)));
            int moved = 0;
            for (const auto& e : ini::parse(text)) {
                if (e.first.first != tab.section) continue;
                ++moved;
                CAPTURE(e.first.second);
                const std::string a = get(set, tab.section, e.first.second.c_str());
                const std::string b = get(back, tab.section, e.first.second.c_str());
                char* end = nullptr;
                const double na = std::strtod(a.c_str(), &end);
                if (end && *end == '\0' && !a.empty()) CHECK(std::strtod(b.c_str(), nullptr) == doctest::Approx(na));
                else CHECK(b == a);
            }
            CHECK(moved >= 3);   // the walk moved the part's own sliders, not only Opacity and Scale
            REQUIRE(share.apply(tab.part, "*my-setup"));
        }
    }
    host.shutdown();
}

// Whatever is on the clipboard, Paste and Import neither crash nor write outside
// the allow-lists: a share cut short at every byte, and bytes that are not text.
TEST_CASE("share: a broken share is refused or partly read, never a crash") {
    LooseTreeGuard loose;
    const char* save = saveDir("broken");
    PluginHost host(dllPath());
    startWith(host, save, {});
    Share share{host};
    const std::string good = share.build("Cut", ALL);
    for (size_t n = 0; n < good.size(); n += 7) {
        const std::string cut = good.substr(0, n);
        const int r = share.read(cut);
        CHECK((r == READ_OK || r == NOT_A_SHARE || r == EMPTY));
    }
    uint32_t seed = 12345u;
    for (int i = 0; i < 200; ++i) {
        std::string junk = "[Share]\nname=";
        for (int k = 0; k < 300; ++k) {
            seed = seed * 1664525u + 1013904223u;
            junk += static_cast<char>((seed >> 24) & 0xFF);
        }
        share.read(junk);
        share.import(junk, ALL);
    }
    CHECK(share.import("[Share]\nname=" + std::string(5000, 'A') + "\n\n[Director]\nholdSec=" +
                       std::string(400, '9') + "\n", ALL) == bit(DIRECTOR));
    REQUIRE(host.save());
    const ini::Map m = ini::parse(ini::readFile(settingsPath(save)));
    CHECK(m.count({"Director", "holdSec"}));
    host.shutdown();
}

// Every id the name could take is the player's own: the part is refused, and none
// of their folders is written over.
TEST_CASE("share: with no free id the part is refused, never written over another") {
    LooseTreeGuard loose;
    const char* save = saveDir("full");
    const std::string root = std::string(save) + "mxbmrp3\\director-presets\\";
    CreateDirectoryA((std::string(save) + "mxbmrp3").c_str(), nullptr);
    CreateDirectoryA(root.c_str(), nullptr);
    for (int n = 1; n < 100; ++n) {
        const std::string id = n == 1 ? std::string("taken") : "taken-" + std::to_string(n);
        CreateDirectoryA((root + id).c_str(), nullptr);
        REQUIRE(ini::writeFile(root + id + "\\director-preset.ini", "[pack]\nname=Mine\n\n[Director]\nholdSec=5\n"));
    }
    PluginHost host(dllPath());
    startWith(host, save, {});
    Share share{host};
    CHECK(share.import("[Share]\nversion=1\nname=Taken\n\n[Director]\nholdSec=7\n", ALL) == 0);
    CHECK(ini::readFile(root + "taken-99\\director-preset.ini").find("holdSec=5") != std::string::npos);
    host.shutdown();
}

TEST_CASE("share: the Map's height options travel with the layout") {
    // They are per-HUD keys, so the layout part carries them like any other
    // Map setting; pinned because a player who shares a hilly-map layout would
    // otherwise hand over a flat one and nothing else would notice.
    LooseTreeGuard loose;
    const char* from = saveDir("height_from");
    std::string text;
    {
        PluginHost host(dllPath());
        startWith(host, from, {{"MapHud", "heightColor", "1"}, {"MapHud", "relief", "1"},
                               {"MapHud", "reliefSides", "1"}});
        text = Share{host}.build("Hills", bit(LAYOUT));
        host.shutdown();
    }
    const ini::Map sent = ini::parse(text);
    for (const char* k : {"heightColor", "relief", "reliefSides"}) {
        CAPTURE(k);
        REQUIRE(sent.count({"MapHud", k}));
        CHECK(sent.at({"MapHud", k}) == "1");
    }

    const char* to = saveDir("height_to");
    PluginHost host(dllPath());
    startWith(host, to, {});
    Share share{host};
    CHECK(share.import(text, bit(LAYOUT)) == bit(LAYOUT));
    REQUIRE(host.save());
    const ini::Map got = ini::parse(ini::readFile(settingsPath(to)));
    // A picked layout lands on every profile; the base section keeps the defaults.
    for (const char* profile : {"MapHud:Practice", "MapHud:Race"}) {
        for (const char* k : {"heightColor", "relief", "reliefSides"}) {
            CAPTURE(profile);
            CAPTURE(k);
            REQUIRE(got.count({profile, k}));
            CHECK(got.at({profile, k}) == "1");
        }
    }
    host.shutdown();
}
