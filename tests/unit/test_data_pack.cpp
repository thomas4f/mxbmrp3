// ============================================================================
// tests/unit/test_data_pack.cpp
// The pack reader (core/data_pack.h): the game's lookup rule, as the plugin
// reproduces it, and the startup cleanup of loose files an old version shipped.
//
// WHY THIS EXISTS. Two rules carry the whole design and each is a shipped bug if
// it flips. LOOSE BEATS PACKED is what lets a player's synced override reach the
// plugin exactly as it reaches the game; flipped, Direct GL and the Companion
// draw the shipped art while the game draws the player's. And the CLEANUP must
// remove only what we shipped, byte for byte: a loose file is what an override
// looks like, so a sweep one notch too eager deletes a player's work, and one
// too timid leaves every upgraded install reading last year's art forever (a
// loose file beats the new pack for the game too).
//
// Each case builds a real stored zip with miniz's writer in a scratch folder, so
// the reader runs the same bytes path it runs in game.
// ============================================================================
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "doctest.h"

#include "core/data_pack.h"
#include "vendor/miniz/miniz.h"

namespace fs = std::filesystem;

namespace {

struct Scratch {
    fs::path root;
    Scratch() {
        root = fs::temp_directory_path() / ("mxbmrp3_data_pack_" + std::to_string(::getpid()));
        fs::remove_all(root);
        fs::create_directories(root);
    }
    ~Scratch() {
        DataPack::resetForTest("", "plugins/mxbmrp3_data");
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    std::string pack() const { return (root / "mxbmrp3_data.pkz").string(); }
    std::string loose() const { return (root / "mxbmrp3_data").string(); }
    std::string user() const { return (root / "user").string(); }
};

void writeFile(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

std::string historyLine(const std::string& bytes, const std::string& path) {
    char line[256];
    snprintf(line, sizeof(line), "%zu %016llx %s\n", bytes.size(),
             static_cast<unsigned long long>(DataPack::fingerprint(
                 reinterpret_cast<const uint8_t*>(bytes.data()), bytes.size())),
             path.c_str());
    return line;
}

// A stored zip; names are given as they sit in the archive.
void writePack(const std::string& file, const std::vector<std::pair<std::string, std::string>>& entries) {
    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    REQUIRE(mz_zip_writer_init_file(&zip, file.c_str(), 0));
    for (const auto& e : entries) {
        REQUIRE(mz_zip_writer_add_mem(&zip, e.first.c_str(), e.second.data(), e.second.size(), MZ_NO_COMPRESSION));
    }
    REQUIRE(mz_zip_writer_finalize_archive(&zip));
    mz_zip_writer_end(&zip);
}

std::string read(const std::string& path) {
    std::string out;
    return DataPack::readFile(path, out) ? out : std::string("<absent>");
}

}  // namespace

TEST_CASE("keyOf: plugin and registered spellings meet on one key") {
    CHECK(DataPack::keyOf("plugins\\mxbmrp3_data\\fonts\\X.fnt") == "fonts/x.fnt");
    CHECK(DataPack::keyOf("mxbmrp3_data\\fonts\\X.fnt") == "fonts/x.fnt");
    CHECK(DataPack::keyOf("plugins/MXBMRP3_DATA/web/index.html") == "web/index.html");
    CHECK(DataPack::keyOf("./plugins/mxbmrp3_data/a") == "a");
    // Outside the data folder, or climbing out of it: not ours to resolve.
    CHECK(DataPack::keyOf("plugins\\mxbmrp3.dlo").empty());
    CHECK(DataPack::keyOf("plugins\\mxbmrp3_data\\..\\mxbikes.ini").empty());
    CHECK(DataPack::keyOf("C:\\Users\\x\\Documents\\mxbmrp3\\fonts\\a.fnt").empty());
}

TEST_CASE("fingerprint: the same value tools/datapack/pack.py writes") {
    // pack.py's selftest asserts the same two vectors from Python's zlib; if
    // either side changes, the cleanup silently stops matching anything.
    CHECK(DataPack::fingerprint(nullptr, 0) == 0x0000000000000001ull);
    CHECK(DataPack::fingerprint(reinterpret_cast<const uint8_t*>("a"), 1) == 0xe8b7be4300620062ull);
}

TEST_CASE("wildcardMatch: the FindFirstFile patterns discovery uses") {
    CHECK(DataPack::wildcardMatch("*", "anything"));
    CHECK(DataPack::wildcardMatch("*.tga", "Hud-LapLog.TGA"));
    CHECK_FALSE(DataPack::wildcardMatch("*.tga", "x.fnt"));
    CHECK(DataPack::wildcardMatch("*.*", "noext"));   // FindFirstFile's quirk
    CHECK(DataPack::wildcardMatch("a?c*", "abcdef"));
    CHECK_FALSE(DataPack::wildcardMatch("a?c", "ac"));
}

TEST_CASE("reads: packed when alone, loose when both, case-insensitive") {
    Scratch s;
    writePack(s.pack(), {{"mxbmrp3_data/fonts/A.fnt", "packed-a"},
                         {"mxbmrp3_data/fonts/b.fnt", "packed-b"},
                         {"mxbmrp3_data/web/index.html", "<html>"}});
    writeFile(fs::path(s.loose()) / "fonts" / "b.fnt", "loose-b");
    DataPack::resetForTest(s.pack(), s.loose());

    CHECK(DataPack::packedFileCount() == 3);
    CHECK(read("plugins\\mxbmrp3_data\\fonts\\a.fnt") == "packed-a");
    CHECK(read("mxbmrp3_data/FONTS/A.FNT") == "packed-a");
    CHECK(read("plugins\\mxbmrp3_data\\fonts\\b.fnt") == "loose-b");   // loose wins, as in the game
    CHECK(read("plugins\\mxbmrp3_data\\fonts\\none.fnt") == "<absent>");

    std::vector<uint8_t> head;
    REQUIRE(DataPack::readPrefix("plugins\\mxbmrp3_data\\fonts\\a.fnt", 3, head));
    CHECK(std::string(head.begin(), head.end()) == "pac");

    CHECK(DataPack::exists("plugins\\mxbmrp3_data\\web\\index.html"));
    CHECK(DataPack::dirExists("plugins\\mxbmrp3_data\\web"));
    CHECK(DataPack::dirExists("plugins\\mxbmrp3_data"));
    CHECK_FALSE(DataPack::dirExists("plugins\\mxbmrp3_data\\nope"));
}

TEST_CASE("list: loose and packed merged, one entry per name, sorted, filtered") {
    Scratch s;
    writePack(s.pack(), {{"mxbmrp3_data/icons/b.tga", "1"},
                         {"mxbmrp3_data/icons/A.tga", "2"},
                         {"mxbmrp3_data/icons/sub/c.tga", "3"},
                         {"mxbmrp3_data/icons/readme.txt", "4"}});
    writeFile(fs::path(s.loose()) / "icons" / "a.tga", "loose");    // same name, other case
    writeFile(fs::path(s.loose()) / "icons" / "mine.tga", "user");
    DataPack::resetForTest(s.pack(), s.loose());

    const auto all = DataPack::list("plugins\\mxbmrp3_data\\icons");
    REQUIRE(all.size() == 5);
    CHECK(all[0].name == "a.tga");      // the loose spelling won
    CHECK(all[1].name == "b.tga");
    CHECK(all[2].name == "mine.tga");
    CHECK(all[3].name == "readme.txt");
    CHECK(all[4].name == "sub");
    CHECK(all[4].isDir);

    const auto tgas = DataPack::list("plugins\\mxbmrp3_data\\icons", "*.tga");
    CHECK(tgas.size() == 3);
}

TEST_CASE("a pack changed under a running game reads as absent, never as other bytes") {
    Scratch s;
    writePack(s.pack(), {{"mxbmrp3_data/a.ini", "old"}});
    DataPack::resetForTest(s.pack(), s.loose());
    writePack(s.pack(), {{"mxbmrp3_data/zz/longer-name.ini", "new contents"}, {"mxbmrp3_data/a.ini", "new"}});
    CHECK(read("plugins\\mxbmrp3_data\\a.ini") == "<absent>");
    // A header-only read skips the CRC, but the name check still refuses it.
    std::vector<uint8_t> head;
    CHECK_FALSE(DataPack::readPrefix("plugins\\mxbmrp3_data\\a.ini", 2, head));
}

TEST_CASE("housekeeping: removes exactly the loose files a release shipped") {
    Scratch s;
    const std::string oldArt = "old shipped art";
    const std::string newArt = "new shipped art";
    std::string history;
    history += historyLine(oldArt, "textures/a.tga");
    history += historyLine(newArt, "textures/a.tga");
    history += historyLine(oldArt, "textures/b.tga");
    history += historyLine(oldArt, "textures/c.tga");
    history += historyLine("ini v1", "themes/x/theme.ini");
    writePack(s.pack(), {{"mxbmrp3_data/textures/a.tga", newArt},
                         {std::string("mxbmrp3_data/") + DataPack::kHistoryEntry, history}});

    const fs::path L(s.loose());
    writeFile(L / "textures" / "a.tga", oldArt);             // an old release's copy: goes
    writeFile(L / "textures" / "b.tga", "edited by player"); // shipped path, other bytes: stays
    writeFile(L / "textures" / "c.tga", oldArt);             // ours, but synced from Documents: stays
    writeFile(fs::path(s.user()) / "textures" / "c.tga", oldArt);
    writeFile(L / "textures" / "mine.tga", oldArt);          // bytes we shipped, path we never did: stays
    writeFile(L / "themes" / "x" / "theme.ini", "ini v1");   // goes, and its folders with it
    writeFile(L / "install_prefs.ini", "survey=1");          // Setup's old prefs spot: goes
    DataPack::resetForTest(s.pack(), s.loose());

    CHECK(DataPack::housekeeping(s.user()) == 3);
    CHECK_FALSE(fs::exists(L / "textures" / "a.tga"));
    CHECK(fs::exists(L / "textures" / "b.tga"));
    CHECK(fs::exists(L / "textures" / "c.tga"));
    CHECK(fs::exists(L / "textures" / "mine.tga"));
    CHECK_FALSE(fs::exists(L / "themes"));
    CHECK_FALSE(fs::exists(L / "install_prefs.ini"));
    // The pack now serves what the stale copy hid.
    CHECK(read("plugins\\mxbmrp3_data\\textures\\a.tga") == newArt);

    // A second start finds nothing more to do.
    CHECK(DataPack::housekeeping(s.user()) == 0);
}

TEST_CASE("housekeeping: an install with every old file ours ends with no loose folder") {
    Scratch s;
    const std::string art = "shipped";
    writePack(s.pack(), {{"mxbmrp3_data/fonts/a.fnt", art},
                         {std::string("mxbmrp3_data/") + DataPack::kHistoryEntry, historyLine(art, "fonts/a.fnt")}});
    writeFile(fs::path(s.loose()) / "fonts" / "a.fnt", art);
    DataPack::resetForTest(s.pack(), s.loose());

    CHECK(DataPack::housekeeping(std::string()) == 1);
    CHECK_FALSE(fs::exists(s.loose()));
}

TEST_CASE("housekeeping: without a pack the loose folder IS the data and is left alone") {
    Scratch s;
    writeFile(fs::path(s.loose()) / "fonts" / "a.fnt", "x");
    writeFile(fs::path(s.loose()) / "install_prefs.ini", "survey=1");
    DataPack::resetForTest(s.pack(), s.loose());   // no pack file written

    CHECK(DataPack::packedFileCount() == 0);
    CHECK(DataPack::housekeeping(std::string()) == 0);
    CHECK(fs::exists(fs::path(s.loose()) / "fonts" / "a.fnt"));
    CHECK(fs::exists(fs::path(s.loose()) / "install_prefs.ini"));
    CHECK(read("plugins\\mxbmrp3_data\\fonts\\a.fnt") == "x");
}

TEST_CASE("housekeeping: a pack without its history removes nothing") {
    Scratch s;
    writePack(s.pack(), {{"mxbmrp3_data/fonts/a.fnt", "x"}});
    writeFile(fs::path(s.loose()) / "fonts" / "a.fnt", "x");
    DataPack::resetForTest(s.pack(), s.loose());
    CHECK(DataPack::housekeeping(std::string()) == 0);
    CHECK(fs::exists(fs::path(s.loose()) / "fonts" / "a.fnt"));
}

TEST_CASE("housekeeping: a text file shipped with Windows line ends still matches") {
    // Windows builds up to 1.37 shipped git's LF text files with CRLF; the
    // history holds git's LF bytes. Missed, every upgraded install kept 1.37's
    // inis, overlay pages and language files over the new pack.
    Scratch s;
    const std::string lf = "[Theme]\nname=X\n";
    writePack(s.pack(), {{"mxbmrp3_data/themes/x/theme.ini", lf},
                         {std::string("mxbmrp3_data/") + DataPack::kHistoryEntry,
                          historyLine(lf, "themes/x/theme.ini") + historyLine(lf, "themes/x/edited.ini") +
                              historyLine(std::string("a\nb\0", 4), "textures/bin.tga")}});
    const fs::path L(s.loose());
    writeFile(L / "themes" / "x" / "theme.ini", "[Theme]\r\nname=X\r\n");          // ours, CRLF: goes
    writeFile(L / "themes" / "x" / "edited.ini", "[Theme]\r\nname=Mine\r\n");      // edited: stays
    writeFile(L / "textures" / "bin.tga", std::string("a\r\nb\0", 5));              // has a NUL: not text, stays
    DataPack::resetForTest(s.pack(), s.loose());

    CHECK(DataPack::housekeeping(std::string()) == 1);
    CHECK_FALSE(fs::exists(L / "themes" / "x" / "theme.ini"));
    CHECK(fs::exists(L / "themes" / "x" / "edited.ini"));
    CHECK(fs::exists(L / "textures" / "bin.tga"));
}

TEST_CASE("housekeeping: a linked data folder, or a link inside it, is never walked") {
    // A developer may link plugins\mxbmrp3_data to a repo checkout: deleting
    // "shipped" files through the link would delete the checkout's own files.
    Scratch s;
    const std::string art = "shipped";
    writePack(s.pack(), {{"mxbmrp3_data/fonts/a.fnt", art},
                         {std::string("mxbmrp3_data/") + DataPack::kHistoryEntry,
                          historyLine(art, "fonts/a.fnt") + historyLine(art, "linked/a.fnt")}});
    const fs::path repo = s.root / "repo";
    writeFile(repo / "fonts" / "a.fnt", art);
    fs::create_directory_symlink(repo, s.loose());
    DataPack::resetForTest(s.pack(), s.loose());
    CHECK(DataPack::housekeeping(std::string()) == 0);
    CHECK(fs::exists(repo / "fonts" / "a.fnt"));
    CHECK(fs::is_symlink(s.loose()));

    fs::remove(s.loose());
    const fs::path L(s.loose());
    writeFile(L / "fonts" / "a.fnt", art);
    fs::create_directory_symlink(repo / "fonts", L / "linked");
    DataPack::resetForTest(s.pack(), s.loose());
    CHECK(DataPack::housekeeping(std::string()) == 1);   // the real copy only
    CHECK(fs::exists(repo / "fonts" / "a.fnt"));
    CHECK(fs::is_symlink(L / "linked"));
}

TEST_CASE("housekeeping: puts back the loose folder an older updater moved to its backup") {
    // Updaters from 1.37.1 to 1.38 moved plugins\mxbmrp3_data\ into
    // mxbmrp3_update_backup\ with the DLO and the pack. Since the pack that folder
    // holds only the player's files, so they stopped applying, and the next
    // update's backup clear deleted them. The first start after such an update
    // moves them back; the sweep then removes whatever was ours.
    Scratch s;
    const std::string art = "shipped";
    writePack(s.pack(), {{"mxbmrp3_data/fonts/a.fnt", art},
                         {std::string("mxbmrp3_data/") + DataPack::kHistoryEntry, historyLine(art, "fonts/a.fnt")}});
    const fs::path B = s.root / "mxbmrp3_update_backup" / "mxbmrp3_data";
    const fs::path L(s.loose());
    writeFile(B / "fonts" / "a.fnt", art);                       // ours: back, then swept
    writeFile(B / "themes" / "mine" / "theme.ini", "player's");  // theirs: back for good
    writeFile(B / "textures" / "b.tga", "older copy");           // the live one wins
    writeFile(L / "textures" / "b.tga", "live copy");
    writeFile(B / "mxbmrp3_data.pkz", "an old misplaced pack");  // never back: it would replace the pack
    DataPack::resetForTest(s.pack(), s.loose());

    CHECK(DataPack::housekeeping(std::string()) == 1);
    CHECK_FALSE(fs::exists(L / "fonts"));
    CHECK(fs::exists(L / "themes" / "mine" / "theme.ini"));
    std::ifstream live(L / "textures" / "b.tga");
    CHECK(std::string(std::istreambuf_iterator<char>(live), {}) == "live copy");
    CHECK_FALSE(fs::exists(L / "mxbmrp3_data.pkz"));
    // What could not come back stays where it was; nothing is deleted.
    CHECK(fs::exists(B / "textures" / "b.tga"));
    CHECK(fs::exists(B / "mxbmrp3_data.pkz"));
    CHECK_FALSE(fs::exists(B / "themes"));
}
