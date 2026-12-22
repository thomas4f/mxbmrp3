// ============================================================================
// core/update_downloader_install.cpp
// Update installation — backup / restore / extract-and-install: the second half
// of the update flow that runs after the .zip has been downloaded (invoked by
// UpdateDownloader::workerThread via extractAndInstall). Extracted verbatim from
// update_downloader.cpp when that file grew past ~1.5k lines; the class,
// members, and public API are unchanged — only where these method bodies (and
// their file-local filesystem helpers) live moves. Same byte-identical-
// extraction pattern as the plugin_data / http_server splits.
// ============================================================================
#include "update_downloader.h"
#include "plugin_names.h"
#include "atomic_file_writer.h"
#include "plugin_constants.h"
#include "plugin_manager.h"
#include "update_checker.h"
#include "update_link.h"
#include "../game/game_config.h"
#include "../diagnostics/logger.h"
#include "i18n_mark.h"

#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>

#include "../vendor/miniz/miniz.h"

#include <cstring>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <iomanip>
#include <cctype>

// Forward declaration for recursive delete (defined later in this file, used by
// createBackupDirectory above its definition).
static bool deleteDirectoryRecursive(const std::string& dir);

bool UpdateDownloader::createBackupDirectory(const std::string& backupDir) {
    // Remove existing backup directory if present (recursively)
    deleteDirectoryRecursive(backupDir);

    // Create fresh backup directory
    if (!CreateDirectoryA(backupDir.c_str(), NULL)) {
        DWORD err = GetLastError();
        if (err != ERROR_ALREADY_EXISTS) {
            DEBUG_WARN_F("UpdateDownloader: Failed to create backup directory (error %lu)", err);
            return false;
        }
    }
    DEBUG_INFO_F("UpdateDownloader: Created backup directory: %s", backupDir.c_str());
    return true;
}

// Helper to create directories recursively (like mkdir -p)
static bool createDirectoriesRecursive(const std::string& path) {
    // Try to create the directory
    if (CreateDirectoryA(path.c_str(), NULL)) {
        return true;
    }

    DWORD err = GetLastError();
    if (err == ERROR_ALREADY_EXISTS) {
        return true;
    }

    if (err == ERROR_PATH_NOT_FOUND) {
        // Parent doesn't exist, create it first
        size_t lastSlash = path.find_last_of('\\');
        if (lastSlash != std::string::npos && lastSlash > 0) {
            std::string parent = path.substr(0, lastSlash);
            if (createDirectoriesRecursive(parent)) {
                // Now try again
                return CreateDirectoryA(path.c_str(), NULL) || GetLastError() == ERROR_ALREADY_EXISTS;
            }
        }
    }

    return false;
}

// Recursively copy a directory
static bool copyDirectoryRecursive(const std::string& srcDir, const std::string& dstDir) {
    // Create destination directory
    if (!createDirectoriesRecursive(dstDir)) {
        return false;
    }

    WIN32_FIND_DATAA findData;
    std::string searchPath = srcDir + "*";
    HANDLE hFind = FindFirstFileA(searchPath.c_str(), &findData);

    if (hFind == INVALID_HANDLE_VALUE) {
        return true;  // Empty or non-existent directory is ok
    }

    bool success = true;
    do {
        if (strcmp(findData.cFileName, ".") == 0 || strcmp(findData.cFileName, "..") == 0) {
            continue;
        }

        std::string srcPath = srcDir + findData.cFileName;
        std::string dstPath = dstDir + findData.cFileName;

        if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            // Recurse into subdirectory
            if (!copyDirectoryRecursive(srcPath + "\\", dstPath + "\\")) {
                success = false;
                break;
            }
        } else {
            // Copy file
            if (!CopyFileA(srcPath.c_str(), dstPath.c_str(), FALSE)) {
                DEBUG_WARN_F("UpdateDownloader: Failed to copy %s", srcPath.c_str());
                success = false;
                break;
            }
        }
    } while (FindNextFileA(hFind, &findData));

    FindClose(hFind);
    return success;
}

// A junction or directory symbolic link: a name for another folder. The rule,
// and why a cloud placeholder isn't one, is in update_link.h. For a reparse
// point, dwReserved0 is its tag.
static_assert(UpdateLink::ATTR_DIRECTORY == FILE_ATTRIBUTE_DIRECTORY, "update_link.h");
static_assert(UpdateLink::ATTR_REPARSE_POINT == FILE_ATTRIBUTE_REPARSE_POINT, "update_link.h");
static_assert(IsReparseTagNameSurrogate(UpdateLink::TAG_NAME_SURROGATE) &&
              !IsReparseTagNameSurrogate(~UpdateLink::TAG_NAME_SURROGATE), "update_link.h");

static bool isDirectoryLink(const WIN32_FIND_DATAA& fd) {
    return UpdateLink::isDirectoryLink(fd.dwFileAttributes, fd.dwReserved0);
}

// Recursively delete a directory and its contents. A link is removed itself
// and never entered, so only the plugin's own files are deleted. Pinned by
// updater_test.cpp's "links are removed, never followed".
static bool deleteDirectoryRecursive(const std::string& dir) {
    {
        const std::string self = dir.substr(0, dir.find_last_not_of('\\') + 1);
        WIN32_FIND_DATAA selfData;
        HANDLE hSelf = FindFirstFileA(self.c_str(), &selfData);
        if (hSelf != INVALID_HANDLE_VALUE) {
            FindClose(hSelf);
            if (isDirectoryLink(selfData)) {
                RemoveDirectoryA(self.c_str());
                return true;
            }
        }
    }

    WIN32_FIND_DATAA findData;
    std::string searchPath = dir + "*";
    HANDLE hFind = FindFirstFileA(searchPath.c_str(), &findData);

    if (hFind == INVALID_HANDLE_VALUE) {
        return true;  // Already gone
    }

    do {
        if (strcmp(findData.cFileName, ".") == 0 || strcmp(findData.cFileName, "..") == 0) {
            continue;
        }

        std::string path = dir + findData.cFileName;

        if (isDirectoryLink(findData)) {
            RemoveDirectoryA(path.c_str());   // the link, not what it points to
        } else if (findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            deleteDirectoryRecursive(path + "\\");
        } else {
            DeleteFileA(path.c_str());
        }
    } while (FindNextFileA(hFind, &findData));

    FindClose(hFind);
    RemoveDirectoryA(dir.c_str());
    return true;
}

namespace {
// Push one freshly extracted file's data to disk. miniz writes through the cache,
// so without this a power loss seconds after "installed" could leave a .dlo or
// pack whose name is on disk but whose bytes are not - the game then silently
// skips the plugin (a player's PC blue-screened exactly then). Best effort: a
// file that can't be reopened is logged, not a failed install.
void flushToDisk(const std::string& path) {
    HANDLE f = CreateFileA(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        DEBUG_WARN_F("UpdateDownloader: cannot reopen to flush (err %lu): %s",
                     static_cast<unsigned long>(GetLastError()), path.c_str());
        return;
    }
    if (!FlushFileBuffers(f)) {
        DEBUG_WARN_F("UpdateDownloader: flush failed (err %lu): %s",
                     static_cast<unsigned long>(GetLastError()), path.c_str());
    }
    CloseHandle(f);
}

// MoveFileA with bounded retry + escalating backoff. A loaded DLL can itself be
// renamed on Windows, so a move failure here is a TRANSIENT external lock — an
// AV scanner mid-scan or a second handle — surfacing as ERROR_SHARING_VIOLATION /
// ERROR_ACCESS_DENIED / ERROR_LOCK_VIOLATION. The original code aborted the whole
// update on the first such failure; retry a few times (~1.5s total) so a brief
// lock doesn't lose the user their install. Non-transient errors fail fast.
bool moveFileWithRetry(const std::string& src, const std::string& dst) {
    constexpr int kMaxAttempts = 6;
    DWORD delayMs = 50;
    for (int attempt = 1; ; ++attempt) {
        if (MoveFileA(src.c_str(), dst.c_str())) return true;
        const DWORD err = GetLastError();
        const bool transient = (err == ERROR_SHARING_VIOLATION ||
                                err == ERROR_ACCESS_DENIED ||
                                err == ERROR_LOCK_VIOLATION);
        if (attempt >= kMaxAttempts || !transient) {
            DEBUG_WARN_F("UpdateDownloader: MoveFile '%s' -> '%s' failed (error %lu, attempt %d/%d)",
                         src.c_str(), dst.c_str(), err, attempt, kMaxAttempts);
            return false;
        }
        Sleep(delayMs);
        delayMs *= 2;
    }
}
}  // namespace

bool UpdateDownloader::backupExistingFiles(const std::string& pluginDir, const std::string& backupDir) {
    // Move the entire plugin installation to backup:
    // Windows allows moving loaded DLLs, so we can move even the running plugin!
    // This is faster and more atomic than copying.

    // Move the .dlo file (works even while loaded!)
    std::string dloSrc = pluginDir + GAME_DLO_NAME;
    std::string dloDst = backupDir + GAME_DLO_NAME;
    DWORD attrs = GetFileAttributesA(dloSrc.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES) {
        if (!moveFileWithRetry(dloSrc, dloDst)) {
            DEBUG_WARN_F("UpdateDownloader: Failed to move %s to backup (error %lu)", GAME_DLO_NAME, GetLastError());
            return false;
        }
        DEBUG_INFO_F("UpdateDownloader: Moved %s to backup", GAME_DLO_NAME);
    }

    // Move the data pack (the game and the plugin read it per file and never hold
    // it open, so it moves while the game runs, like the DLO).
    std::string packSrc = pluginDir + MXB_DATA_DIR_NAME ".pkz";
    std::string packDst = backupDir + MXB_DATA_DIR_NAME ".pkz";
    attrs = GetFileAttributesA(packSrc.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES) {
        if (!moveFileWithRetry(packSrc, packDst)) {
            DEBUG_WARN_F("UpdateDownloader: Failed to move the data pack to backup (error %lu)", GetLastError());
            if (!moveFileWithRetry(dloDst, dloSrc)) {
                DEBUG_WARN_F("UpdateDownloader: CRITICAL - Failed to restore %s (error %lu) - DO NOT delete backup!",
                    GAME_DLO_NAME, GetLastError());
            }
            return false;
        }
        DEBUG_INFO("UpdateDownloader: Moved the data pack to backup");
    }

    // The loose data folder (plugins\mxbmrp3_data\) stays where it is. Since the
    // pack it holds only the player's own files: ones they added or edited there,
    // and copies synced from Documents (the startup cleanup removes everything we
    // shipped, data_pack.h). Moving it here took those out of use, and the next
    // update's createBackupDirectory deleted them. Nothing is unpacked into it
    // either (releaseInstallName), so neither the install nor a rollback touches it.

    return true;
}

bool UpdateDownloader::restoreFromBackup(const std::string& pluginDir, const std::string& backupDir,
                                         const std::vector<std::string>& extractedFiles) {
    DEBUG_WARN("UpdateDownloader: Restoring from backup...");

    // First, delete any files we extracted
    for (const auto& relativePath : extractedFiles) {
        std::string filePath = pluginDir + relativePath;
        DeleteFileA(filePath.c_str());
    }

    // Move the .dlo file back from backup. This is the critical one — if it
    // fails the install is left without a plugin, so its result drives the return
    // value (callers/logs can tell a clean rollback from a broken one).
    bool restoredOk = true;
    std::string dloSrc = backupDir + GAME_DLO_NAME;
    std::string dloDst = pluginDir + GAME_DLO_NAME;
    DWORD attrs = GetFileAttributesA(dloSrc.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES) {
        // Delete any partial .dlo that might have been extracted
        DeleteFileA(dloDst.c_str());
        if (moveFileWithRetry(dloSrc, dloDst)) {
            DEBUG_INFO_F("UpdateDownloader: Restored %s", GAME_DLO_NAME);
        } else {
            DEBUG_WARN_F("UpdateDownloader: CRITICAL - Failed to restore %s (error %lu) - backup kept",
                         GAME_DLO_NAME, GetLastError());
            restoredOk = false;
        }
    }

    // Move the data pack back from backup
    std::string packSrc = backupDir + MXB_DATA_DIR_NAME ".pkz";
    std::string packDst = pluginDir + MXB_DATA_DIR_NAME ".pkz";
    if (GetFileAttributesA(packSrc.c_str()) != INVALID_FILE_ATTRIBUTES) {
        DeleteFileA(packDst.c_str());
        if (moveFileWithRetry(packSrc, packDst)) {
            DEBUG_INFO("UpdateDownloader: Restored the data pack");
        } else {
            DEBUG_WARN_F("UpdateDownloader: Failed to restore the data pack (error %lu)", GetLastError());
            restoredOk = false;
        }
    }

    DEBUG_INFO("UpdateDownloader: Restore complete");
    return restoredOk;
}

void UpdateDownloader::cleanupBackup(const std::string& backupDir) {
    deleteDirectoryRecursive(backupDir);
    DEBUG_INFO("UpdateDownloader: Cleaned up backup directory");
}

void UpdateDownloader::cleanupExtractedFiles(const std::string& pluginDir, const std::vector<std::string>& files) {
    for (const auto& relativePath : files) {
        std::string filePath = pluginDir + relativePath;
        DeleteFileA(filePath.c_str());
    }
}

bool UpdateDownloader::verifyExtractedFiles(const std::string& pluginDir,
                                            const std::vector<std::pair<std::string, size_t>>& expectedFiles) {
    size_t checked = 0;
    for (const auto& [relativePath, expectedSize] : expectedFiles) {
        std::string filePath = pluginDir + relativePath;

        // Check file exists
        HANDLE hFile = CreateFileA(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                   NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (hFile == INVALID_HANDLE_VALUE) {
            DEBUG_WARN_F("UpdateDownloader: Verify failed - file missing: %s", relativePath.c_str());
            return false;
        }

        // Check file size
        LARGE_INTEGER fileSize;
        if (!GetFileSizeEx(hFile, &fileSize)) {
            CloseHandle(hFile);
            DEBUG_WARN_F("UpdateDownloader: Verify failed - can't get size: %s", relativePath.c_str());
            return false;
        }
        CloseHandle(hFile);

        if (static_cast<size_t>(fileSize.QuadPart) != expectedSize) {
            DEBUG_WARN_F("UpdateDownloader: Verify failed - size mismatch for %s: expected %zu, got %lld",
                        relativePath.c_str(), expectedSize, fileSize.QuadPart);
            return false;
        }
        setStepProgress(++checked, expectedFiles.size());
    }

    DEBUG_INFO_F("UpdateDownloader: Verified %zu files successfully", expectedFiles.size());
    return true;
}

// Where a release zip entry is installed, relative to the plugin folder, or
// nullptr to skip it. A release installs exactly two files, side by side: this
// game's DLO and the data pack. Everything else is skipped: the readme and the
// licence notices at the zip's root (the OFL fonts' and the gamepad art's
// licences travel INSIDE the pack, beside the files they cover,
// tools/datapack/pack.py; the root copies are for a person reading the zip), the
// other games' DLOs, and anything unknown, so an update never writes into the
// player's loose data folder (data_pack.h).
static const char* releaseInstallName(const char* zipEntry) {
    const char* name = zipEntry;
    // A zip may wrap everything in one top folder ("mxbmrp3-v1.38.0/").
    if (const char* slash = std::strchr(name, '/')) {
        if (std::string(name, slash).find("mxbmrp3") != std::string::npos) {  // name-literal: release zip's top folder
            name = slash + 1;
        }
    }
    if (std::strcmp(name, GAME_DLO_NAME) == 0) return GAME_DLO_NAME;
    if (std::strcmp(name, MXB_DATA_DIR_NAME ".pkz") == 0) return MXB_DATA_DIR_NAME ".pkz";
    return nullptr;
}

// NOLINTNEXTLINE(readability-function-size): predates the 250-line cap; split it, never grow it
bool UpdateDownloader::extractAndInstall(const std::vector<char>& zipData, std::string& outError) {
    std::string pluginDir;
    {
        MutexLock lock(m_mutex);
        pluginDir = m_pluginPath;
    }

    if (pluginDir.empty()) {
        outError = "Cannot determine plugin directory";
        return false;
    }

    DEBUG_INFO_F("UpdateDownloader: Target directory: %s", pluginDir.c_str());
    DEBUG_INFO("UpdateDownloader: Scanning release...");

    // Initialize ZIP reader
    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));

    if (!mz_zip_reader_init_mem(&zip, zipData.data(), zipData.size(), 0)) {
        outError = "Failed to open ZIP";
        return false;
    }

    int numFiles = static_cast<int>(mz_zip_reader_get_num_files(&zip));
    DEBUG_INFO_F("UpdateDownloader: ZIP contains %d files", numFiles);

    // First pass: collect all files we'll extract and their expected sizes
    std::vector<std::string> filesToBackup;
    std::vector<std::pair<std::string, size_t>> expectedFiles;  // relative path -> expected size
    size_t totalExtractBytes = 0;  // Extract step's 100%

    for (int i = 0; i < numFiles; i++) {
        mz_zip_archive_file_stat fileStat;
        if (!mz_zip_reader_file_stat(&zip, i, &fileStat)) {
            continue;
        }

        if (mz_zip_reader_is_file_a_directory(&zip, i)) {
            continue;
        }

        const char* installName = releaseInstallName(fileStat.m_filename);
        if (!installName) {
            DEBUG_INFO_F("UpdateDownloader: Skipping %s", fileStat.m_filename);
            continue;
        }
        const std::string installPath = installName;

        filesToBackup.push_back(installPath);
        expectedFiles.push_back({installPath, static_cast<size_t>(fileStat.m_uncomp_size)});
        totalExtractBytes += static_cast<size_t>(fileStat.m_uncomp_size);
    }

    if (filesToBackup.empty()) {
        mz_zip_reader_end(&zip);
        outError = "ZIP contains no valid files";
        return false;
    }

    DEBUG_INFO_F("UpdateDownloader: Will extract %zu files", filesToBackup.size());

    // Early check: verify ZIP contains this game's DLO before doing any backup/extraction
    // This prevents unnecessary backup operations if the ZIP is for a different game
    bool hasGameDlo = false;
    for (const auto& file : filesToBackup) {
        if (file == GAME_DLO_NAME) {
            hasGameDlo = true;
            break;
        }
    }
    if (!hasGameDlo) {
        mz_zip_reader_end(&zip);
        DEBUG_WARN_F("UpdateDownloader: ZIP does not contain %s - invalid release for this game!", GAME_DLO_NAME);
        outError = "Release not for " GAME_NAME;
        return false;
    }
    DEBUG_INFO_F("UpdateDownloader: Found %s in ZIP", GAME_DLO_NAME);

    // In debug mode, skip backup since we're extracting to an empty test directory
    std::string backupDir;
    if (!m_debugMode) {
        // Backup step
        setStepStatus(Step::BACKUP, StepStatus::IN_PROGRESS);

        // Create backup directory
        backupDir = pluginDir + MXB_UPDATE_BACKUP_DIR_NAME "\\";
        if (!createBackupDirectory(backupDir)) {
            mz_zip_reader_end(&zip);
            outError = "Failed to create backup directory";
            return false;
        }

        // Backup existing files (moves the game's .dlo and the data pack to backup)
        if (!backupExistingFiles(pluginDir, backupDir)) {
            mz_zip_reader_end(&zip);
            // DO NOT cleanupBackup here - the DLO might still be in backup if restore failed!
            // The backup dir will be cleaned up on next successful update attempt.
            outError = "Backup failed - try manual update";
            return false;
        }

        setStepStatus(Step::BACKUP, StepStatus::COMPLETE);
    } else {
        DEBUG_INFO("UpdateDownloader: DEBUG MODE - Skipping backup (test directory)");
        setStepStatus(Step::BACKUP, StepStatus::SKIPPED);
    }

    // Extract step
    setStepStatus(Step::EXTRACT, StepStatus::IN_PROGRESS);
    DEBUG_INFO("UpdateDownloader: Extracting files...");

    // Track what we've extracted for potential rollback
    std::vector<std::string> extractedFiles;
    size_t extractedBytes = 0;
    bool extractionFailed = false;
    std::string extractError;

    // Second pass: extract files
    for (int i = 0; i < numFiles && !extractionFailed; i++) {
        if (m_cancelRequested || m_shutdownRequested) {
            extractionFailed = true;
            extractError = "Cancelled";
            break;
        }

        mz_zip_archive_file_stat fileStat;
        if (!mz_zip_reader_file_stat(&zip, i, &fileStat)) {
            continue;
        }

        if (mz_zip_reader_is_file_a_directory(&zip, i)) {
            continue;
        }

        const char* installName = releaseInstallName(fileStat.m_filename);
        if (!installName) continue;   // logged by the first pass
        const std::string installPath = installName;
        std::string outputPath = pluginDir + installPath;

        // Extract file (existing files have been moved to backup, so path should be clear)
        if (!mz_zip_reader_extract_to_file(&zip, i, outputPath.c_str(), 0)) {
            extractionFailed = true;
            extractError = "Failed to extract: " + installPath;
            break;
        }
        flushToDisk(outputPath);

        extractedFiles.push_back(installPath);
        DEBUG_INFO_F("UpdateDownloader: Extracted %s", installPath.c_str());
        extractedBytes += static_cast<size_t>(fileStat.m_uncomp_size);
        setStepProgress(extractedBytes, totalExtractBytes);
    }

    mz_zip_reader_end(&zip);

    // Handle extraction failure
    if (extractionFailed) {
        DEBUG_WARN_F("UpdateDownloader: Extraction failed: %s", extractError.c_str());
        if (!m_debugMode && !restoreFromBackup(pluginDir, backupDir, extractedFiles)) {
            // Rollback couldn't put the original .dlo back — the install is broken
            // and the backup is the only copy. Surface it so the user knows to
            // recover from mxbmrp3_update_backup\ rather than assuming a clean revert.
            DEBUG_WARN("UpdateDownloader: CRITICAL - rollback incomplete; backup retained for manual recovery");
            outError = extractError + " (rollback incomplete - recover from mxbmrp3_update_backup)";
            return false;
        }
        // In debug mode, leave files in test dir - cleanup causes crashes
        outError = extractError;
        return false;
    }

    // Extract complete (DLO presence was verified before backup started)
    setStepStatus(Step::EXTRACT, StepStatus::COMPLETE);

    // Install step (verification)
    setStepStatus(Step::INSTALL, StepStatus::IN_PROGRESS);

    // Verify all extracted files (skip in debug mode)
    if (!m_debugMode && !verifyExtractedFiles(pluginDir, expectedFiles)) {
        DEBUG_WARN("UpdateDownloader: Verification failed, restoring backup");
        if (!restoreFromBackup(pluginDir, backupDir, extractedFiles)) {
            DEBUG_WARN("UpdateDownloader: CRITICAL - rollback incomplete; backup retained for manual recovery");
            outError = "File verification failed (rollback incomplete - recover from mxbmrp3_update_backup)";
            return false;
        }
        outError = "File verification failed";
        return false;
    }
    // Debug mode skips the verify that counts this step, so it would read 0% then
    // OK; land on 100% first like a verified install (a no-op when verified).
    setStepProgress(1, 1);

    // Install complete!
    setStepStatus(Step::INSTALL, StepStatus::COMPLETE);

    // Success!
    if (!m_debugMode) {
        // Intentionally keep backup until the next update for manual recovery if needed.
        // The backup directory is cleaned up by createBackupDirectory() when a new update starts,
        // allowing users to manually recover files even after multiple game restarts.
        DEBUG_INFO_F("UpdateDownloader: Extraction complete. Backup kept at: %s", backupDir.c_str());
    } else {
        DEBUG_INFO_F("UpdateDownloader: DEBUG MODE - Extraction complete at: %s", pluginDir.c_str());
    }
    return true;
}

// The download's checksum gate. Returns nullptr when the data matches the
// release's published SHA-256, else the (untranslated) reason to show. An
// empty expected hash fails: GitHub's release API publishes a digest for every
// asset, so only what can be checked is installed. Pinned by updater_test.cpp's
// "the checksum gate" case.
const char* UpdateDownloader::checksumError(const std::vector<char>& data,
                                            const std::string& expectedHash) {
    if (expectedHash.empty()) {
        DEBUG_WARN("UpdateDownloader: release API provided no SHA256 digest - refusing to install unverified download");
        return N_("SHA256 verification failed (no checksum published)");
    }
    DEBUG_INFO("UpdateDownloader: Verifying SHA256 checksum...");
    const std::string actualHash = calculateSHA256(data);
    if (actualHash.empty()) {
        DEBUG_WARN("UpdateDownloader: SHA256 calculation failed - refusing to install unverified download");
        return N_("SHA256 verification failed (could not compute hash)");
    }
    if (actualHash != expectedHash) {
        DEBUG_WARN_F("UpdateDownloader: SHA256 mismatch! Expected: %s, Got: %s",
                     expectedHash.c_str(), actualHash.c_str());
        return N_("SHA256 checksum mismatch");
    }
    DEBUG_INFO_F("UpdateDownloader: SHA256 verified: %s", actualHash.c_str());
    return nullptr;
}

std::string UpdateDownloader::calculateSHA256(const std::vector<char>& data) {
    BCRYPT_ALG_HANDLE hAlg = NULL;
    BCRYPT_HASH_HANDLE hHash = NULL;
    std::string result;

    // Open algorithm provider
    NTSTATUS status = BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, NULL, 0);
    if (!BCRYPT_SUCCESS(status)) {
        return result;
    }

    // Get hash object size
    DWORD hashObjSize = 0;
    DWORD cbData = 0;
    status = BCryptGetProperty(hAlg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&hashObjSize, sizeof(DWORD), &cbData, 0);
    if (!BCRYPT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return result;
    }

    // Get hash size (should be 32 for SHA256)
    DWORD hashSize = 0;
    status = BCryptGetProperty(hAlg, BCRYPT_HASH_LENGTH, (PUCHAR)&hashSize, sizeof(DWORD), &cbData, 0);
    if (!BCRYPT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return result;
    }

    // Allocate hash object
    std::vector<UCHAR> hashObj(hashObjSize);
    std::vector<UCHAR> hash(hashSize);

    // Create hash object
    status = BCryptCreateHash(hAlg, &hHash, hashObj.data(), hashObjSize, NULL, 0, 0);
    if (!BCRYPT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return result;
    }

    // Hash the data
    status = BCryptHashData(hHash, (PUCHAR)data.data(), static_cast<ULONG>(data.size()), 0);
    if (!BCRYPT_SUCCESS(status)) {
        BCryptDestroyHash(hHash);
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return result;
    }

    // Finish hash
    status = BCryptFinishHash(hHash, hash.data(), hashSize, 0);
    if (!BCRYPT_SUCCESS(status)) {
        BCryptDestroyHash(hHash);
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return result;
    }

    // Convert to hex string (lowercase)
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (DWORD i = 0; i < hashSize; i++) {
        oss << std::setw(2) << static_cast<int>(hash[i]);
    }
    result = oss.str();

    // Cleanup
    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    return result;
}
