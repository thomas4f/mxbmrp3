// ============================================================================
// tests/integration/tests/updater_test.cpp
// Update install pipeline under a locked/in-use target — the "files being locked
// during updates" concern. Drives the real backup → extract → verify → rollback
// path (UpdateDownloader::extractAndInstall) against a temp directory with an
// in-memory ZIP, via the MXBMRP3_Test_ExtractAndInstall hook (no network).
//
// Three cases:
//   A. happy path — a valid release installs; the .dlo and a data file land with
//      the new content.
//   B. target locked for the whole attempt — the backup move can't proceed, so
//      the install aborts and the ORIGINAL .dlo is left intact (no half-install).
//   C. transient lock — the target is locked, then released ~300ms in; the move's
//      retry/backoff catches the release and the install SUCCEEDS. This is the
//      red→green for the retry: a single-shot MoveFile would have failed at B's
//      first attempt and lost the user their install.
//
// Another case pins that an update installs the data pack beside the DLO and
// unpacks none of the zip's loose docs (the licences ride inside the pack).
//
// A third case pins that clearing the old backup removes a folder link (junction
// or directory symlink) itself and leaves what it points to alone. A fourth pins
// the checksum gate the download worker runs before extractAndInstall(): no
// published digest, a wrong one and a right one.
//
// Wine honors an exclusive (FILE_SHARE_NONE) handle against MoveFile — a locked
// source yields ERROR_SHARING_VIOLATION — so the lock is real under the harness.
// A second case pins the Updates tab's step percentages: Extract and Install
// count 0 → 100% and only then read OK (the rows used to jump straight from
// nothing to OK), Install too under the Updates tab's debug mode, which skips
// the verify that counts it, while the near-instant Backup shows no percentage. Download's
// counter goes through the same setStepProgress() but needs WinHTTP, so no
// headless test reaches it.
//
// The last two cases pin the STARTUP CHECK. It sat at the tail of
// loadSettingsImpl, which returns early when there is no settings file -- the
// first launch of every new install -- so that launch never checked and the
// Updates tab read "Update check pending..." all session (1.36.2, 1.37.0). It now
// runs from the loadSettings wrapper, beside applyInstallPrefs(), which had the
// same trap. The test build never fetches (update_checker.cpp), so a started
// check fails at once: IDLE means "never started".
//
// The last cases pin the cleanup an update leaves for the next start
// (DataPack::housekeeping) through the Windows file calls; see their block.
//
// Self-contained doctest; see run_tests.sh.
// ============================================================================
#include "doctest.h"
#include "integration_main.h"
#include "plugin_host.h"
#include "ini.h"        // readFile / writeFile (binary)
#include "zipwrite.h"   // build a stored ZIP in memory
#include <cstdint>
#include <cstdio>
#include <thread>
#include <string>

// The cross-build is MX Bikes, so the release .dlo is named this.
static const char* DLO = "mxbmrp3.dlo";

namespace {

std::string join(const std::string& dir, const char* leaf) { return dir + leaf; }

void mkdirW(const std::string& winPath) { CreateDirectoryA(winPath.c_str(), nullptr); }

bool exists(const std::string& winPath) {
    return GetFileAttributesA(winPath.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// Open an exclusive (no-share) handle on a file → blocks MoveFile on it.
HANDLE lockExclusive(const std::string& winPath) {
    return CreateFileA(winPath.c_str(), GENERIC_READ, 0 /*no sharing*/, nullptr,
                       OPEN_EXISTING, 0, nullptr);
}

// A two-file release: the plugin .dlo and the data pack, both beside each
// other. "NEWDLO-v2" is the marker we assert got installed.
std::string releaseZip() {
    return zipw::build({
        { DLO,                "NEWDLO-v2" },
        { "mxbmrp3_data.pkz", "NEW-PACK" },
    });
}

}  // namespace

TEST_CASE("updater: install survives a locked/in-use target with rollback + retry") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\updater\\");

    const std::string root = "Z:\\tmp\\mxbmrp3-tests\\updater\\";
    const std::string zip = releaseZip();
    std::string err;

    // --- A: happy path — a valid release installs -----------------------------
    {
        const std::string dir = root + "a\\";
        mkdirW(dir);
        ini::writeFile(join(dir, DLO), "ORIG-DLO");        // an existing install to back up
        mkdirW(dir + "mxbmrp3_data");
        ini::writeFile(dir + "mxbmrp3_data\\old.txt", "old");

        const int r = host.extractAndInstall(dir.c_str(), zip, err);
        REQUIRE_MESSAGE(r != -1, "MXBMRP3_Test_ExtractAndInstall not exported");
        INFO("err: " << err);
        CHECK(r == 1);
        CHECK(ini::readFile(join(dir, DLO)) == "NEWDLO-v2");                 // new .dlo installed
        CHECK(ini::readFile(dir + "mxbmrp3_data.pkz") == "NEW-PACK");
    }

    // --- B: locked for the whole attempt — abort, original intact ------------
    {
        const std::string dir = root + "b\\";
        mkdirW(dir);
        ini::writeFile(join(dir, DLO), "ORIG-DLO");

        HANDLE lock = lockExclusive(join(dir, DLO));
        REQUIRE(lock != INVALID_HANDLE_VALUE);

        const int r = host.extractAndInstall(dir.c_str(), zip, err);
        CloseHandle(lock);

        CHECK(r == 0);                                                       // install aborted
        CHECK(ini::readFile(join(dir, DLO)) == "ORIG-DLO");                  // original untouched
        CHECK_FALSE(exists(dir + "mxbmrp3_data.pkz"));                       // nothing half-extracted
    }

    // --- C: transient lock released mid-attempt — retry succeeds -------------
    {
        const std::string dir = root + "c\\";
        mkdirW(dir);
        ini::writeFile(join(dir, DLO), "ORIG-DLO");

        HANDLE lock = lockExclusive(join(dir, DLO));
        REQUIRE(lock != INVALID_HANDLE_VALUE);
        // Release the lock ~300ms in; the move's backoff window (~1.5s) catches it.
        std::thread releaser([lock] { Sleep(300); CloseHandle(lock); });

        const int r = host.extractAndInstall(dir.c_str(), zip, err);
        releaser.join();

        INFO("err: " << err);
        CHECK(r == 1);                                                       // retry caught the release
        CHECK(ini::readFile(join(dir, DLO)) == "NEWDLO-v2");                 // installed after retry
    }

    host.shutdown();
}

// The release ZIP carries the DLO and mxbmrp3_data.pkz at its root, plus
// LICENSE, THIRD_PARTY_LICENSES.md and README.txt for manual installs. The
// licence notices travel INSIDE the pack (tools/datapack/pack.py), beside the
// fonts and art they cover, so an update installs the pack beside the DLO and
// unpacks none of the loose docs, nor anything else. The old DLO and pack go to
// the backup, so a failed update can put both back. The loose data folder stays
// where it is: since the pack it holds only the player's files, and moving it to
// the backup (1.37.1 to 1.38) took them out of use until the next update's
// backup clear deleted them. Fails if the pack lands inside mxbmrp3_data\ (where
// the game never looks, as the 1.37 updater put it), the docs come out loose, or
// the player's file moves or changes.
TEST_CASE("updater: an update installs the data pack beside the DLO") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\updater_notices\\");

    const std::string dir = "Z:\\tmp\\mxbmrp3-tests\\updater_notices\\install\\";
    mkdirW("Z:\\tmp\\mxbmrp3-tests\\updater_notices\\");
    mkdirW(dir);
    ini::writeFile(join(dir, DLO), "ORIG-DLO");
    ini::writeFile(dir + "mxbmrp3_data.pkz", "OLD-PACK");
    mkdirW(dir + "mxbmrp3_data");
    ini::writeFile(dir + "mxbmrp3_data\\LICENSE", "OLD-LICENSE");
    const std::string zip = zipw::build({
        { DLO,                       "NEWDLO-v2" },
        { "mxbmrp3_data.pkz",        "NEW-PACK" },
        { "LICENSE",                 "NEW-LICENSE" },
        { "THIRD_PARTY_LICENSES.md", "NEW-NOTICES" },
        { "README.txt",              "INSTALL-GUIDE" },
        { "themes/x/theme.ini",      "NOT-INSTALLED" },
    });
    std::string err;
    const int r = host.extractAndInstall(dir.c_str(), zip, err);
    REQUIRE_MESSAGE(r != -1, "MXBMRP3_Test_ExtractAndInstall not exported");
    INFO("err: " << err);
    CHECK(r == 1);
    CHECK(ini::readFile(join(dir, DLO)) == "NEWDLO-v2");
    CHECK(ini::readFile(dir + "mxbmrp3_data.pkz") == "NEW-PACK");
    CHECK_FALSE(exists(dir + "mxbmrp3_data\\mxbmrp3_data.pkz"));
    CHECK_FALSE(exists(dir + "LICENSE"));
    CHECK_FALSE(exists(dir + "THIRD_PARTY_LICENSES.md"));
    CHECK_FALSE(exists(dir + "README.txt"));
    CHECK(ini::readFile(dir + "mxbmrp3_update_backup\\mxbmrp3_data.pkz") == "OLD-PACK");
    CHECK(ini::readFile(dir + "mxbmrp3_data\\LICENSE") == "OLD-LICENSE");      // the player's, in place
    CHECK_FALSE(exists(dir + "mxbmrp3_update_backup\\mxbmrp3_data"));
    CHECK_FALSE(exists(dir + "mxbmrp3_data\\themes"));
    host.shutdown();
}

TEST_CASE("updater: links are removed, never followed") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\updater\\");

    const std::string root = "Z:\\tmp\\mxbmrp3-tests\\updater\\";
    const std::string dir = root + "links\\";
    const std::string outside = root + "links-outside\\";
    const std::string zip = releaseZip();
    std::string err;

    mkdirW(outside);
    ini::writeFile(outside + "keep.txt", "KEEP");
    mkdirW(dir);
    ini::writeFile(join(dir, DLO), "ORIG-DLO");

    // First install: leaves mxbmrp3_update_backup\ behind, as a real update does.
    REQUIRE(host.extractAndInstall(dir.c_str(), zip, err) == 1);
    const std::string backup = dir + "mxbmrp3_update_backup\\";
    REQUIRE(exists(backup));

    // A link inside the backup, pointing outside the plugin folder.
    const std::string link = backup + "linked";
    const std::string target = outside.substr(0, outside.size() - 1);
    CreateSymbolicLinkA(link.c_str(), target.c_str(), SYMBOLIC_LINK_FLAG_DIRECTORY);
    // Wine 9 answers CreateSymbolicLink with success and makes nothing, so a
    // link that does not resolve means this Wine cannot exercise the case: say
    // so rather than pass it on nothing. Windows and a Wine with reparse points
    // run it in full. The link rule itself is pinned by test_update_link.cpp.
    if (ini::readFile(link + "\\keep.txt") != "KEEP") {
        MESSAGE("this Wine cannot create directory links: case not exercised");
        host.shutdown();
        return;
    }

    // Second install clears the old backup first.
    INFO("err: " << err);
    CHECK(host.extractAndInstall(dir.c_str(), zip, err) == 1);
    CHECK_FALSE(exists(link));                                   // the link is gone
    CHECK(ini::readFile(outside + "keep.txt") == "KEEP");       // what it pointed to is not

    host.shutdown();
}

TEST_CASE("updater: the checksum gate") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\updater\\");

    // SHA-256("abc"), the FIPS 180-2 test vector, as the release API's digest
    // field carries it after "sha256:".
    const std::string data = "abc";
    const char* right = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    std::string err;

    REQUIRE_MESSAGE(host.updaterChecksum(data, right, err) != -1, "MXBMRP3_Test_UpdaterChecksum not exported");
    CHECK(host.updaterChecksum(data, right, err) == 1);
    CHECK(err.empty());

    // No digest published: refused, never installed on trust.
    CHECK(host.updaterChecksum(data, "", err) == 0);
    CHECK(err == "SHA256 verification failed (no checksum published)");

    // A digest that does not match: refused.
    CHECK(host.updaterChecksum("abd", right, err) == 0);
    CHECK(err == "SHA256 checksum mismatch");

    host.shutdown();
}

TEST_CASE("updater: slow steps count 0 to 100 percent before OK") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.startup("Z:\\tmp\\mxbmrp3-tests\\updater\\");

    // The two files a release installs, of different sizes, so Extract (by
    // bytes) and Install (by file) both pass through a value between 0 and 100.
    const std::string zip = zipw::build({
        { DLO,                std::string(4000, 'D') },
        { "mxbmrp3_data.pkz", std::string(3000, 'p') },
    });
    const std::string root = "Z:\\tmp\\mxbmrp3-tests\\updater\\";
    enum { BACKUP = 2, EXTRACT = 3, INSTALL = 4 };  // UpdateDownloader::Step

    auto run = [&](const char* leaf, int step, bool debugMode = false) {
        const std::string dir = root + leaf;
        mkdirW(dir);
        ini::writeFile(join(dir, DLO), "ORIG-DLO");
        int ok = 0;
        std::vector<int> trace = host.updaterStepTrace(dir.c_str(), zip, step, ok, debugMode);
        REQUIRE_MESSAGE(ok != -1, "MXBMRP3_Test_UpdaterStepTrace not exported");
        CHECK(ok == 1);
        return trace;
    };

    for (int step : { EXTRACT, INSTALL }) {
        const std::vector<int> t = run(step == EXTRACT ? "pe\\" : "pi\\", step);
        INFO("step " << step << ", " << t.size() << " samples");
        REQUIRE(t.size() >= 4);                  // 0, something in between, 100, OK
        CHECK(t.front() == 0);                   // starts at 0%, not blank
        CHECK(t[t.size() - 2] == 100);           // reaches 100% ...
        CHECK(t.back() == 101);                  // ... and only then reads OK
        bool between = false;
        for (size_t i = 1; i + 1 < t.size(); ++i) {
            CHECK(t[i] > t[i - 1]);              // only counts up
            if (t[i] > 0 && t[i] < 100) between = true;
        }
        CHECK(between);
    }

    // Backup is two renames: no percentage, straight to OK.
    const std::vector<int> b = run("pb\\", BACKUP);
    REQUIRE(b.size() == 2);
    CHECK(b[0] == -1);
    CHECK(b[1] == 101);

    // Debug mode skips the verify that counts Install, and the row read 0% then
    // OK. It still lands on 100% first.
    const std::vector<int> d = run("pd\\", INSTALL, true);
    REQUIRE(d.size() == 3);
    CHECK(d[0] == 0);
    CHECK(d[1] == 100);
    CHECK(d[2] == 101);

    host.shutdown();
}

// The plugins folder is shared. An updater of old renamed the running DLL to
// <name>.dlo.old, and startup used to delete EVERY *.dlo.old there, so another
// plugin's backup went too (found by the MXB Facts author check, 1.36). Now
// only this plugin's own goes.
TEST_CASE("updater: startup removes only its own .dlo.old") {
    const std::string ours = std::string(dllPath()) + ".old";
    const std::string theirs = "otherplugin.dlo.old";
    ini::writeFile(ours, "OURS");
    ini::writeFile(theirs, "THEIRS");
    REQUIRE(exists(ours));
    REQUIRE(exists(theirs));
    {
        PluginHost host(dllPath());
        REQUIRE(host.loaded());
        host.startup("Z:\\tmp\\mxbmrp3-tests\\updater\\");
        CHECK_FALSE(exists(ours));
        CHECK(ini::readFile(theirs) == "THEIRS");
        host.shutdown();
    }
    DeleteFileA(theirs.c_str());
    DeleteFileA(ours.c_str());
}

// --- the startup update check ---------------------------------------------
namespace {

constexpr int kIdle = 0;   // UpdateChecker::Status::IDLE
const char* kSave = "Z:\\tmp\\mxbmrp3-tests\\updater\\";

void removeSettingsFile() {
    DeleteFileA((std::string(kSave) + "mxbmrp3\\mxbmrp3_settings.ini").c_str());
}
}  // namespace

TEST_CASE("startup update check: a fresh install checks on its first launch") {
    removeSettingsFile();
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    REQUIRE(host.startup(kSave) >= 0);
    REQUIRE_MESSAGE(host.updateStatus() >= 0, "MXBMRP3_Test_UpdateStatus not exported (test build?)");
    CHECK_MESSAGE(host.updateStatus() != kIdle,
                  "no settings file and no update check started: the Updates tab "
                  "would read 'Update check pending...' for the whole session");
    host.shutdown();
}

TEST_CASE("startup update check: switched off, a launch does not check") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    host.writeSettingsFile(kSave, "[Settings]\nversion=12\n\n[Updates]\nupdateMode=off\n");
    REQUIRE(host.startup(kSave) >= 0);
    CHECK(host.updateStatus() == kIdle);
    host.shutdown();
    removeSettingsFile();
}

// ---------------------------------------------------------------------------
// THE CLEANUP AFTER AN UPDATE (DataPack::housekeeping): the loose copies of
// files an earlier version shipped, which would override the new pack forever.
// test_data_pack.cpp pins the rule natively, through the std::filesystem
// branch; the shipped build runs FindFirstFileA / DeleteFileA /
// RemoveDirectoryA / MoveFileExA instead, which only Wine reaches. Two things
// exist only there: a case-insensitive file system, so a Documents copy named
// in other case still marks a file the player's; and the misplaced-pack move,
// which works on the game folder's relative paths. A linked data folder is
// still unpinned here: Wine 9 makes no directory links (see the backup-link case).
namespace {

const char* kPackRoot = "Z:\\tmp\\mxbmrp3-tests\\datapack\\";

// CRC-32 << 32 | Adler-32, as DataPack::fingerprint and tools/datapack/pack.py
uint64_t packFingerprint(const std::string& b) {
    uint32_t a = 1, s = 0;
    for (unsigned char c : b) {
        a = (a + c) % 65521u;
        s = (s + a) % 65521u;
    }
    return (static_cast<uint64_t>(zipw::crc32(b)) << 32) | ((s << 16) | a);
}

std::string historyLine(const std::string& bytes, const char* path) {
    char line[256];
    snprintf(line, sizeof(line), "%llu %016llx %s\n", static_cast<unsigned long long>(bytes.size()),
             static_cast<unsigned long long>(packFingerprint(bytes)), path);
    return line;
}

// Writes a file, making its folders (Windows path, '\' separated)
void putFile(const std::string& path, const std::string& text) {
    for (size_t i = 3; i < path.size(); ++i) {
        if (path[i] == '\\') mkdirW(path.substr(0, i));
    }
    REQUIRE(ini::writeFile(path, text));
}

}  // namespace

TEST_CASE("update cleanup: the Windows file calls remove exactly the loose files a release shipped") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    const std::string root = std::string(kPackRoot) + "sweep\\";
    const std::string loose = root + "mxbmrp3_data\\";
    const std::string user = root + "user";
    const std::string pack = root + "mxbmrp3_data.pkz";

    const std::string oldArt = "old shipped art";
    const std::string lfText = "line one\nline two\n";
    std::string history;
    history += historyLine(oldArt, "textures/a.tga");
    history += historyLine(oldArt, "textures/b.tga");
    history += historyLine(oldArt, "textures/c.tga");
    history += historyLine(lfText, "themes/x/theme.ini");
    putFile(pack, zipw::build({ { "mxbmrp3_data/textures/a.tga", "new shipped art" },
                                { "mxbmrp3_data/shipped_history.txt", history } }));
    putFile(loose + "textures\\a.tga", oldArt);                // an old release's copy: goes
    putFile(loose + "textures\\b.tga", "edited by player");    // shipped path, other bytes: stays
    putFile(loose + "textures\\c.tga", oldArt);                // ours, but synced from Documents: stays
    putFile(user + "\\Textures\\C.TGA", oldArt);               // ...named in other case there
    putFile(loose + "textures\\mine.tga", oldArt);             // bytes we shipped, path we never did: stays
    putFile(loose + "themes\\x\\theme.ini", "line one\r\nline two\r\n");   // a Windows build's CRLF copy: goes
    putFile(loose + "install_prefs.ini", "survey=1");          // Setup's old prefs spot: goes

    const int removed = host.dataPackHousekeeping(pack, loose.substr(0, loose.size() - 1), user);
    REQUIRE_MESSAGE(removed != -1, "MXBMRP3_Test_DataPackHousekeeping not exported (test build?)");
    CHECK(removed == 3);
    CHECK_FALSE(exists(loose + "textures\\a.tga"));
    CHECK(ini::readFile(loose + "textures\\b.tga") == "edited by player");
    CHECK(exists(loose + "textures\\c.tga"));
    CHECK(exists(loose + "textures\\mine.tga"));
    CHECK_FALSE(exists(loose + "themes"));                     // emptied folders go too
    CHECK_FALSE(exists(loose + "install_prefs.ini"));
    CHECK(host.dataPackHousekeeping(pack, loose.substr(0, loose.size() - 1), user) == 0);   // nothing left to do

    host.dataPackRestore();
    host.shutdown();
}

TEST_CASE("update cleanup: a pack the old updater put inside the data folder moves up beside it") {
    PluginHost host(dllPath());
    REQUIRE(host.loaded());
    // The move works on the game folder's relative paths, so run it from a
    // stand-in game folder.
    const std::string game = std::string(kPackRoot) + "game\\";
    putFile(game + "plugins\\mxbmrp3_data\\mxbmrp3_data.pkz", "NEW-PACK");
    putFile(game + "plugins\\mxbmrp3_data.pkz", "OLD-PACK");
    char cwd[MAX_PATH] = {0};
    REQUIRE(GetCurrentDirectoryA(MAX_PATH, cwd) > 0);
    REQUIRE(SetCurrentDirectoryA(game.c_str()));

    const int r = host.dataPackHousekeeping(game + "none.pkz", game + "none", "");
    SetCurrentDirectoryA(cwd);
    REQUIRE_MESSAGE(r != -1, "MXBMRP3_Test_DataPackHousekeeping not exported (test build?)");
    CHECK(ini::readFile(game + "plugins\\mxbmrp3_data.pkz") == "NEW-PACK");   // replaces the old one
    CHECK_FALSE(exists(game + "plugins\\mxbmrp3_data\\mxbmrp3_data.pkz"));

    host.dataPackRestore();
    host.shutdown();
}
