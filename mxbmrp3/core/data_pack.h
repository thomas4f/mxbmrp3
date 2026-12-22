// ============================================================================
// core/data_pack.h
// Read the plugin's shipped data from ONE file, plugins\mxbmrp3_data.pkz, with
// any loose file under plugins\mxbmrp3_data\ taking precedence.
//
// WHY ONE FILE. The game itself reads .pkz archives (plain zips), and it reads
// the sprites and fonts we register from one: for a registered path
// "mxbmrp3_data\fonts\X.fnt" it looks, deepest folder first, in
// plugins\mxbmrp3_data\fonts.pkz, then plugins\mxbmrp3_data.pkz (entry
// "mxbmrp3_data/fonts/X.fnt"), then plugins.pkz - and a LOOSE file always wins
// over a packed one. Measured in the MX Bikes demo under Wine (12 Dec 2026): an
// UNCOMPRESSED pack loads exactly as fast as the loose folder, while a deflated
// one added ~10 s to the game's start (its inflate is slow), so the pack is
// stored, never deflated. One file instead of ~840 is what players see, and what
// installers, updates and virus scanners have to touch.
//
// WHY THE PLUGIN READS IT TOO. The game shares nothing it loads: Direct GL and
// the Companion decode the art themselves, the web overlay serves its files,
// discovery lists folders and text fitting reads .fnt widths. Every one of those
// reads through here, with the game's own rule (loose first, then the pack), so
// a file a player's Documents folder syncs in overrides the shipped one for the
// plugin exactly as it does for the game.
//
// THE PACK IS NEVER HELD OPEN. The index (name -> offset) is read once; every
// read opens, reads and closes. A held handle would stop the in-plugin updater
// moving the pack to its backup while the game runs. A pack replaced mid-session
// fails the per-read name + CRC check and reads as absent, never as wrong bytes.
//
// Portable (std + miniz; the Windows listing is behind _WIN32) because the
// software renderer and its unit tests read assets through it on Linux too.
// Pinned by tests/unit/test_data_pack.cpp.
// ============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace DataPack {

// Where the pack and the loose folder live, relative to the game's working
// directory (the folder holding the game's exe). Plugin code addresses assets as
// "plugins\mxbmrp3_data\..." exactly as before; only the reader changed.
const char* packPath();

// Read a whole file: loose first, else the pack. Paths may use '\' or '/', and
// may start with "plugins\" (the plugin's own paths) or not (the registered
// sprite paths). A path outside mxbmrp3_data is read loose only.
bool readFile(const std::string& path, std::vector<uint8_t>& out);
bool readFile(const std::string& path, std::string& out);

// The first `max` bytes only (font tables: the glyph widths precede the atlas).
// From the pack, a stored entry reads just those bytes (no CRC: that needs
// the whole entry), so header checks at discovery stay cheap.
bool readPrefix(const std::string& path, size_t max, std::vector<uint8_t>& out);

// A file exists loose or in the pack.
bool exists(const std::string& path);
// A folder exists loose or in the pack.
bool dirExists(const std::string& path);

// One folder's children, loose and packed merged (a loose name wins, compared
// case-insensitively like Windows), sorted case-insensitively so the order is
// the same whichever side a name came from. `pattern` is a Windows-style
// wildcard ("*", "*.tga") matched against the name, case-insensitively.
struct Entry {
    std::string name;
    bool isDir = false;
};
std::vector<Entry> list(const std::string& dir, const char* pattern = "*");

// Number of files the pack holds (0 = no pack, or not readable).
size_t packedFileCount();

// Startup housekeeping, game thread, before discovery:
//  0. Updaters from 1.37.1 to 1.38 moved the loose data folder into
//     plugins\mxbmrp3_update_backup\ (the next update deleted it), though since
//     the pack it holds only the player's files. Move its files back where the
//     loose folder has none by that name (the live copy wins; links are never
//     followed, a linked folder moved whole goes back whole). A misplaced pack
//     in it stays there. Nothing is deleted; step 2 then removes what was ours.
//  1. An updater from before the pack (1.37 and older) maps every non-.dlo file
//     of a release under mxbmrp3_data\, so it puts the pack at
//     plugins\mxbmrp3_data\mxbmrp3_data.pkz, where the game never looks. Move it
//     up to plugins\ (replacing an older pack there).
//  2. Remove the loose copies of files an earlier version shipped, which would
//     otherwise override the pack for the game and the plugin forever. A loose
//     file goes only if it is byte-identical to a file we shipped at that path
//     (the pack's history list, by size + fingerprint, every version since the
//     first release; a text file also matches in its CRLF form, which Windows
//     builds up to 1.37 shipped); files with a counterpart in the player's own asset
//     folder (`userDir`, synced from Documents) are skipped. Setup's old prefs
//     file in the data folder goes too (Setup now writes it beside the DLO). A file a player
//     edited never matches, so player files are never touched. Empty folders
//     left behind are removed, so a default install keeps no loose folder.
//     A data folder that is a junction or symbolic link is left alone, and
//     links inside it are never followed.
// Returns the number of files removed.
int housekeeping(const std::string& userDir);

// The name + hash format of the history list inside the pack. Exposed for the
// unit test and tools/datapack/pack.py's self-check; one line per shipped file
// version: "<size> <fingerprint hex> <path relative to mxbmrp3_data, '/'>".
// The fingerprint is CRC-32 << 32 | Adler-32, both zlib's: 64 bits, and fast in
// the build tool's Python (zlib) as well as here (miniz), where FNV-1a in pure
// Python made the build 20 s slower. With the size and the path it must match
// too, an edited file matching by chance is not a real risk.
constexpr const char* kHistoryEntry = "shipped_history.txt";
uint64_t fingerprint(const uint8_t* data, size_t size);

// Normalise a plugin asset path to the pack's key ("fonts/x.fnt", lower case),
// or "" when it does not address mxbmrp3_data. Pure; unit-tested.
std::string keyOf(const std::string& path);

// Windows-style wildcard match, case-insensitive. Pure; unit-tested.
bool wildcardMatch(const char* pattern, const char* name);

// Test seam: index another pack file (and loose root) in place of the game's.
// Rebuilds the index; not thread-safe, tests only.
void resetForTest(const std::string& packFile, const std::string& looseRoot);

}  // namespace DataPack
