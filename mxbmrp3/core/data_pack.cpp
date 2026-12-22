// ============================================================================
// core/data_pack.cpp  — see data_pack.h
// ============================================================================
#include "data_pack.h"
#include <windows.h>

#include "plugin_names.h"
#include "../diagnostics/logger.h"
#include "../vendor/miniz/miniz.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <fstream>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

#ifndef _WIN32
#include <filesystem>
#endif

namespace DataPack {

namespace {

constexpr const char* kPackFile = "plugins\\" MXB_DATA_DIR_NAME ".pkz";
constexpr const char* kLooseRoot = "plugins\\" MXB_DATA_DIR_NAME;
// Where a pre-pack updater (1.37 and older) puts the pack: it maps every
// non-.dlo file of a release under the data folder.
constexpr const char* kMisplacedPack = "plugins\\" MXB_DATA_DIR_NAME "\\" MXB_DATA_DIR_NAME ".pkz";
// Setup up to 1.37 wrote its prefs inside the data folder; Setup now writes them
// beside the DLO (install_prefs.h), and rewrites them on every install.
constexpr const char* kOldInstallPrefs = "install_prefs.ini";

struct Packed {
    std::string name;        // exact entry name, for the per-read header check
    uint64_t headerOffset = 0;
    uint64_t compSize = 0;
    uint64_t size = 0;
    uint32_t crc = 0;
    uint16_t method = 0;     // 0 stored, 8 deflated (read, though never shipped)
};

struct Index {
    std::string packFile;
    std::string looseRoot;   // '/' separated, no trailing slash
    std::unordered_map<std::string, Packed> files;            // key -> entry
    std::unordered_map<std::string, std::vector<Entry>> dirs; // key of dir -> children
};

Index* g_index = nullptr;
std::once_flag g_once;
std::atomic<bool> g_staleLogged{false};

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string slashes(std::string s) {
    for (char& c : s) if (c == '\\') c = '/';
    return s;
}

bool lessNoCase(const std::string& a, const std::string& b) {
    // Upper-case compare: the order NTFS lists a folder in, so discovery keeps
    // the order it had when it read the folder itself.
    const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        const int ca = std::toupper(static_cast<unsigned char>(a[i]));
        const int cb = std::toupper(static_cast<unsigned char>(b[i]));
        if (ca != cb) return ca < cb;
    }
    return a.size() < b.size();
}

// True when `path` addresses the data folder (key "" = the folder itself).
bool toKey(const std::string& path, std::string& key) {
    std::string p = lower(slashes(path));
    if (p.compare(0, 2, "./") == 0) p.erase(0, 2);
    if (p.compare(0, 8, "plugins/") == 0) p.erase(0, 8);
    while (!p.empty() && p.back() == '/') p.pop_back();
    const std::string root = lower(MXB_DATA_DIR_NAME);
    if (p == root) {
        key.clear();
        return true;
    }
    if (p.compare(0, root.size() + 1, root + "/") != 0) return false;
    p.erase(0, root.size() + 1);
    if (p.find("..") != std::string::npos) return false;
    key = p;
    return true;
}

void buildIndex(Index& ix) {
    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    if (!mz_zip_reader_init_file(&zip, slashes(ix.packFile).c_str(), 0)) return;  // no pack: loose only

    const std::string prefix = lower(MXB_DATA_DIR_NAME "/");
    const mz_uint n = mz_zip_reader_get_num_files(&zip);
    for (mz_uint i = 0; i < n; ++i) {
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&zip, i, &st) || st.m_is_directory) continue;
        if (st.m_method != 0 && st.m_method != MZ_DEFLATED) continue;
        std::string key = lower(slashes(st.m_filename));
        if (key.compare(0, prefix.size(), prefix) != 0) continue;
        key.erase(0, prefix.size());
        if (key.empty() || key.find("..") != std::string::npos) continue;

        Packed p;
        p.name = st.m_filename;
        p.headerOffset = st.m_local_header_ofs;
        p.compSize = st.m_comp_size;
        p.size = st.m_uncomp_size;
        p.crc = st.m_crc32;
        p.method = static_cast<uint16_t>(st.m_method);

        // Register every folder on the way down with its child, keeping the
        // child's own spelling (the game and listings are case-insensitive).
        const std::string original = slashes(st.m_filename).substr(prefix.size());
        size_t from = 0;
        std::string dirKey;
        for (;;) {
            const size_t slash = key.find('/', from);
            const bool isDir = slash != std::string::npos;
            const std::string childKey = key.substr(from, isDir ? slash - from : std::string::npos);
            const std::string childName = original.substr(from, isDir ? slash - from : std::string::npos);
            std::vector<Entry>& kids = ix.dirs[dirKey];
            const bool seen = std::any_of(kids.begin(), kids.end(), [&](const Entry& e) {
                return lower(e.name) == childKey;
            });
            if (!seen) kids.push_back({childName, isDir});
            if (!isDir) break;
            dirKey = key.substr(0, slash);
            from = slash + 1;
        }
        ix.files.emplace(std::move(key), std::move(p));
    }
    mz_zip_reader_end(&zip);
}

Index& index() {
    std::call_once(g_once, [] {
        g_index = new Index();
        g_index->packFile = kPackFile;
        g_index->looseRoot = slashes(kLooseRoot);
        buildIndex(*g_index);
        if (!g_index->files.empty()) {
            DEBUG_INFO_F("DataPack: %zu files in %s", g_index->files.size(), kPackFile);
        }
    });
    return *g_index;
}

bool readLoose(const std::string& path, size_t max, std::vector<uint8_t>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size < 0) return false;
    in.seekg(0, std::ios::beg);
    const size_t want = std::min(static_cast<size_t>(size), max);
    out.resize(want);
    if (want > 0 && !in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(want))) {
        out.clear();
        return false;
    }
    return true;
}

uint16_t u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t u32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

void logStale() {
    if (!g_staleLogged.exchange(true)) {
        DEBUG_WARN_F("DataPack: %s changed since it was indexed (updated while running?) - restart the game",
                     kPackFile);
    }
}

bool readPacked(const Index& ix, const Packed& p, size_t max, std::vector<uint8_t>& out) {
    std::ifstream in(slashes(ix.packFile), std::ios::binary);
    if (!in) return false;
    uint8_t hdr[30];
    in.seekg(static_cast<std::streamoff>(p.headerOffset));
    if (!in.read(reinterpret_cast<char*>(hdr), sizeof(hdr)) || u32(hdr) != 0x04034b50u) {
        logStale();
        return false;
    }
    const uint16_t nameLen = u16(hdr + 26);
    const uint16_t extraLen = u16(hdr + 28);
    std::string name(nameLen, '\0');
    if (nameLen && !in.read(&name[0], nameLen)) return false;
    if (name != p.name) {
        logStale();
        return false;
    }
    in.seekg(extraLen, std::ios::cur);

    // A stored entry read for its header only (texture sizes, font tables,
    // video headers at discovery): read just those bytes. The name check above
    // still catches a replaced pack; the CRC needs the whole entry, so a
    // partial read skips it.
    if (p.method == 0 && max < p.size) {
        out.resize(max);
        if (max > 0 && !in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(max))) {
            out.clear();
            logStale();
            return false;
        }
        return true;
    }

    std::vector<uint8_t> raw(static_cast<size_t>(p.compSize));
    if (!raw.empty() && !in.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(raw.size()))) {
        logStale();
        return false;
    }
    if (p.method == 0) {
        out.swap(raw);
    } else {
        out.resize(static_cast<size_t>(p.size));
        const size_t got = tinfl_decompress_mem_to_mem(out.data(), out.size(), raw.data(), raw.size(),
                                                       TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
        if (got != out.size()) {
            out.clear();
            return false;
        }
    }
    if (mz_crc32(MZ_CRC32_INIT, out.data(), out.size()) != p.crc) {
        logStale();
        out.clear();
        return false;
    }
    if (out.size() > max) out.resize(max);
    return true;
}

// The loose file a key maps to.
std::string loosePath(const Index& ix, const std::string& key) {
    return ix.looseRoot + "/" + key;
}

bool readAny(const std::string& path, size_t max, std::vector<uint8_t>& out) {
    std::string key;
    if (!toKey(path, key) || key.empty()) return readLoose(path, max, out);
    const Index& ix = index();
    if (readLoose(loosePath(ix, key), max, out)) return true;
    auto it = ix.files.find(key);
    return it != ix.files.end() && readPacked(ix, it->second, max, out);
}

bool looseIsFile(const std::string& path, bool wantDir) {
#ifdef _WIN32
    const DWORD a = GetFileAttributesA(path.c_str());
    if (a == INVALID_FILE_ATTRIBUTES) return false;
    return ((a & FILE_ATTRIBUTE_DIRECTORY) != 0) == wantDir;
#else
    std::error_code ec;
    return wantDir ? std::filesystem::is_directory(path, ec) : std::filesystem::is_regular_file(path, ec);
#endif
}

void listLoose(const std::string& dir, std::vector<Entry>& out) {
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA((dir + "\\*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) continue;
        // A link could point anywhere; real assets are never reparse points (the
        // same guard the Documents sync applies).
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
        out.push_back({fd.cFileName, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0});
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    std::error_code ec;
    for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
        if (e.is_symlink(ec)) continue;
        out.push_back({e.path().filename().string(), e.is_directory(ec)});
    }
#endif
}

// A junction or symbolic link. The cleanup never walks or removes one: a data
// folder linked to a repo checkout must not have the checkout's files deleted
// through it, and RemoveDirectory would delete the link itself.
bool isLink(const std::string& path) {
#ifdef _WIN32
    const DWORD a = GetFileAttributesA(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    std::error_code ec;
    return std::filesystem::is_symlink(path, ec);
#endif
}

// True when `bytes` has CRLF line ends and no NUL (so it is text): a Windows
// build ships git's LF text files with CRLF (1.37 and older did), and the
// history records git's LF bytes. Writes the LF form to `lf`.
bool crlfToLf(const std::vector<uint8_t>& bytes, std::vector<uint8_t>& lf) {
    if (std::find(bytes.begin(), bytes.end(), 0) != bytes.end()) return false;
    lf.clear();
    lf.reserve(bytes.size());
    bool any = false;
    for (size_t i = 0; i < bytes.size(); ++i) {
        if (bytes[i] == '\r' && i + 1 < bytes.size() && bytes[i + 1] == '\n') {
            any = true;
            continue;
        }
        lf.push_back(bytes[i]);
    }
    return any;
}

bool removeLooseFile(const std::string& path) {
#ifdef _WIN32
    return DeleteFileA(path.c_str()) != 0;
#else
    std::error_code ec;
    return std::filesystem::remove(path, ec);
#endif
}

bool removeEmptyDir(const std::string& path) {
#ifdef _WIN32
    return RemoveDirectoryA(path.c_str()) != 0;   // fails unless empty: never removes content
#else
    std::error_code ec;
    return std::filesystem::is_empty(path, ec) && std::filesystem::remove(path, ec);
#endif
}

bool moveReplacing(const std::string& from, const std::string& to) {
#ifdef _WIN32
    return MoveFileExA(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
    std::error_code ec;
    std::filesystem::rename(from, to, ec);
    return !ec;
#endif
}

bool makeDir(const std::string& path) {
#ifdef _WIN32
    return CreateDirectoryA(path.c_str(), nullptr) != 0 || GetLastError() == ERROR_ALREADY_EXISTS;
#else
    std::error_code ec;
    std::filesystem::create_directory(path, ec);
    return !ec;
#endif
}

// Moves, never replaces: the caller has checked `to` is free.
bool moveKeeping(const std::string& from, const std::string& to) {
#ifdef _WIN32
    return MoveFileExA(from.c_str(), to.c_str(), 0) != 0;
#else
    std::error_code ec;
    std::filesystem::rename(from, to, ec);
    return !ec;
#endif
}

// Moves every file under `from` to the same place under `to` where `to` has
// nothing by that name (the live copy wins), creating folders as needed. Links
// are never followed (listLoose skips them, so they stay in `from`). Returns the
// number of files moved.
int putBack(const std::string& from, const std::string& to, bool top) {
    std::vector<Entry> kids;
    listLoose(from, kids);
    int moved = 0;
    for (const Entry& e : kids) {
        const std::string src = from + "/" + e.name;
        const std::string dst = to + "/" + e.name;
        if (e.isDir) {
            if (looseIsFile(dst, false) || isLink(dst) || !makeDir(dst)) continue;
            moved += putBack(src, dst, false);
            removeEmptyDir(src);
            continue;
        }
        // A pack a pre-pack updater misplaced: put back, the next start would move
        // it up over the current pack (housekeeping step 1).
        if (top && lower(e.name) == lower(MXB_DATA_DIR_NAME ".pkz")) continue;
        if (looseIsFile(dst, false) || looseIsFile(dst, true)) continue;
        if (moveKeeping(src, dst)) ++moved;
    }
    return moved;
}

// Step 0 of housekeeping (data_pack.h).
int putBackFromUpdateBackup(const std::string& looseRoot) {
    const size_t slash = looseRoot.find_last_of('/');
    const std::string parent = slash == std::string::npos ? std::string() : looseRoot.substr(0, slash + 1);
    const std::string backup = parent + MXB_UPDATE_BACKUP_DIR_NAME "/" MXB_DATA_DIR_NAME;
    if (!looseIsFile(backup, true)) return 0;
    if (isLink(backup)) {
        // The player's own linked data folder, moved whole: move the link back.
        if (!looseIsFile(looseRoot, true) && !looseIsFile(looseRoot, false) && moveKeeping(backup, looseRoot)) {
            DEBUG_INFO_F("DataPack: put the linked %s back from the update backup", kLooseRoot);
        }
        return 0;
    }
    if (isLink(looseRoot) || looseIsFile(looseRoot, false) || !makeDir(looseRoot)) return 0;
    const int moved = putBack(backup, looseRoot, true);
    removeEmptyDir(backup);
    if (moved > 0) {
        DEBUG_INFO_F("DataPack: put back %d file(s) an update had moved to the backup", moved);
    }
    return moved;
}

struct Version { uint64_t size; uint64_t hash; };

// "<size> <hex> <path>" lines -> path key -> versions.
std::unordered_map<std::string, std::vector<Version>> parseHistory(const std::string& text) {
    std::unordered_map<std::string, std::vector<Version>> out;
    size_t pos = 0;
    while (pos < text.size()) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string::npos) eol = text.size();
        std::string line = text.substr(pos, eol - pos);
        pos = eol + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t s1 = line.find(' ');
        const size_t s2 = s1 == std::string::npos ? s1 : line.find(' ', s1 + 1);
        if (s2 == std::string::npos) continue;
        try {
            Version v{std::stoull(line.substr(0, s1)), std::stoull(line.substr(s1 + 1, s2 - s1 - 1), nullptr, 16)};
            out[lower(line.substr(s2 + 1))].push_back(v);
        } catch (...) {
            continue;   // a malformed line removes nothing
        }
    }
    return out;
}

void sweep(const std::string& looseDir, const std::string& keyDir, const std::string& userDir,
           const std::unordered_map<std::string, std::vector<Version>>& history, int& removed) {
    std::vector<Entry> kids;
    listLoose(looseDir, kids);
    for (const Entry& e : kids) {
        const std::string path = looseDir + "/" + e.name;
        const std::string key = keyDir.empty() ? lower(e.name) : keyDir + "/" + lower(e.name);
        if (e.isDir) {
            sweep(path, key, userDir, history, removed);
            removeEmptyDir(path);
            continue;
        }
        // Synced from the player's own folder: theirs, whatever its bytes.
        if (!userDir.empty() && looseIsFile(userDir + "/" + key, false)) continue;

        bool ours = keyDir.empty() && key == kOldInstallPrefs;
        if (!ours) {
            auto it = history.find(key);
            if (it == history.end()) continue;
            std::vector<uint8_t> bytes;
            if (!readLoose(path, SIZE_MAX, bytes)) continue;
            auto shipped = [&](const std::vector<uint8_t>& b) {
                const uint64_t h = fingerprint(b.data(), b.size());
                return std::any_of(it->second.begin(), it->second.end(), [&](const Version& v) {
                    return v.size == b.size() && v.hash == h;
                });
            };
            std::vector<uint8_t> lf;
            ours = shipped(bytes) || (crlfToLf(bytes, lf) && shipped(lf));
        }
        if (ours && removeLooseFile(path)) ++removed;
    }
}

}  // namespace

const char* packPath() { return kPackFile; }

uint64_t fingerprint(const uint8_t* data, size_t size) {
    const uint64_t crc = mz_crc32(MZ_CRC32_INIT, data, size);
    const uint64_t adler = mz_adler32(MZ_ADLER32_INIT, data, size);
    return (crc << 32) | adler;
}

std::string keyOf(const std::string& path) {
    std::string key;
    return toKey(path, key) ? key : std::string();
}

bool wildcardMatch(const char* pattern, const char* name) {
    // Iterative glob with single-star backtracking; "*.*" also matches names
    // without a dot, as FindFirstFile does.
    if (strcmp(pattern, "*.*") == 0) return true;
    const char* star = nullptr;
    const char* resume = nullptr;
    while (*name) {
        const char pc = static_cast<char>(std::tolower(static_cast<unsigned char>(*pattern)));
        const char nc = static_cast<char>(std::tolower(static_cast<unsigned char>(*name)));
        if (*pattern == '*') {
            star = pattern++;
            resume = name;
        } else if (*pattern && (pc == nc || *pattern == '?')) {
            ++pattern;
            ++name;
        } else if (star) {
            pattern = star + 1;
            name = ++resume;
        } else {
            return false;
        }
    }
    while (*pattern == '*') ++pattern;
    return *pattern == '\0';
}

bool readFile(const std::string& path, std::vector<uint8_t>& out) {
    return readAny(path, SIZE_MAX, out);
}

bool readFile(const std::string& path, std::string& out) {
    std::vector<uint8_t> bytes;
    if (!readAny(path, SIZE_MAX, bytes)) return false;
    out.assign(bytes.begin(), bytes.end());
    return true;
}

bool readPrefix(const std::string& path, size_t max, std::vector<uint8_t>& out) {
    return readAny(path, max, out);
}

bool exists(const std::string& path) {
    std::string key;
    if (!toKey(path, key) || key.empty()) return looseIsFile(path, false);
    const Index& ix = index();
    return looseIsFile(loosePath(ix, key), false) || ix.files.count(key) != 0;
}

bool dirExists(const std::string& path) {
    std::string key;
    if (!toKey(path, key)) return looseIsFile(path, true);
    const Index& ix = index();
    return looseIsFile(key.empty() ? ix.looseRoot : loosePath(ix, key), true) || ix.dirs.count(key) != 0;
}

std::vector<Entry> list(const std::string& dir, const char* pattern) {
    std::vector<Entry> all;
    std::string key;
    if (!toKey(dir, key)) {
        listLoose(dir, all);
    } else {
        const Index& ix = index();
        listLoose(key.empty() ? ix.looseRoot : loosePath(ix, key), all);
        auto it = ix.dirs.find(key);
        if (it != ix.dirs.end()) {
            std::unordered_set<std::string> seen;
            for (const Entry& e : all) seen.insert(lower(e.name));
            for (const Entry& e : it->second) {
                if (seen.insert(lower(e.name)).second) all.push_back(e);
            }
        }
    }
    std::vector<Entry> out;
    out.reserve(all.size());
    for (Entry& e : all) {
        if (wildcardMatch(pattern, e.name.c_str())) out.push_back(std::move(e));
    }
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return lessNoCase(a.name, b.name); });
    return out;
}

size_t packedFileCount() { return index().files.size(); }

int housekeeping(const std::string& userDir) {
    // 1. A pack the old updater misplaced. Before the index is built, so it
    //    indexes the pack the game is about to read.
    if (looseIsFile(kMisplacedPack, false)) {
        if (moveReplacing(kMisplacedPack, kPackFile)) {
            DEBUG_INFO_F("DataPack: moved %s up to %s", kMisplacedPack, kPackFile);
        } else {
            DEBUG_WARN_F("DataPack: could not move %s to %s", kMisplacedPack, kPackFile);
        }
    }

    const Index& ix = index();
    // 0. The loose folder an older updater moved to its backup. Before the sweep,
    //    so what was shipped goes and what is the player's stays.
    putBackFromUpdateBackup(ix.looseRoot);
    if (ix.files.empty() || !looseIsFile(ix.looseRoot, true)) return 0;   // no pack: the loose folder IS the data
    if (isLink(ix.looseRoot)) {
        DEBUG_INFO_F("DataPack: %s is a link, left as it is", kLooseRoot);
        return 0;
    }

    std::vector<uint8_t> histBytes;
    auto hit = ix.files.find(kHistoryEntry);
    if (hit == ix.files.end() || !readPacked(ix, hit->second, SIZE_MAX, histBytes)) return 0;
    const auto history = parseHistory(std::string(histBytes.begin(), histBytes.end()));

    int removed = 0;
    sweep(ix.looseRoot, "", slashes(userDir), history, removed);
    removeEmptyDir(ix.looseRoot);
    if (removed > 0) {
        DEBUG_INFO_F("DataPack: removed %d loose file(s) an earlier version shipped (now read from %s)",
                     removed, kPackFile);
    }
    return removed;
}

void resetForTest(const std::string& packFile, const std::string& looseRoot) {
    index();   // make sure call_once has run, so it never runs again over ours
    Index* fresh = new Index();
    fresh->packFile = packFile;
    fresh->looseRoot = slashes(looseRoot);
    buildIndex(*fresh);
    delete g_index;
    g_index = fresh;
    g_staleLogged = false;
}

}  // namespace DataPack
