// ============================================================================
// core/update_downloader.h
// Downloads and installs plugin updates
// ============================================================================
#pragma once

#include <string>
#include <thread>
#include <mutex>
#include "thread_safety.h"
#include <atomic>
#include <functional>
#include <vector>

class UpdateDownloader {
public:
    enum class State {
        IDLE,           // Not downloading
        DOWNLOADING,    // Downloading ZIP file
        VERIFYING,      // Checking file integrity
        EXTRACTING,     // Extracting ZIP contents
        READY,          // Update staged, restart needed
        FAILED          // Error occurred
    };

    // Installation steps for progress display
    enum class Step {
        DOWNLOAD,
        VERIFY,
        BACKUP,
        EXTRACT,
        INSTALL,
        STEP_COUNT  // Must be last
    };

    enum class StepStatus {
        PENDING,
        IN_PROGRESS,
        COMPLETE,
        SKIPPED
    };

    struct StepInfo {
        const char* label;
        StepStatus status;
        int percent;    // 0-100 while IN_PROGRESS on a step that counts; else -1
    };

    // Singleton access
    static UpdateDownloader& getInstance();

    // Start download from URL (runs asynchronously)
    // expectedSize is used for progress calculation and verification
    // checksumHash is REQUIRED in practice: an empty one fails the Verify step
    // (checksumError) and nothing is installed
    void startDownload(const std::string& url, size_t expectedSize,
                       const std::string& checksumHash = "");

    // Cancel in-progress download
    void cancelDownload();

    // Get current state
    State getState() const { return m_state; }

    // Get human-readable status text
    std::string getStatusText() const;

    // Get step-by-step progress info
    std::vector<StepInfo> getSteps() const;

    // Get error message (only valid when FAILED)
    std::string getErrorMessage() const;

    // Check if restart is pending
    bool isRestartPending() const { return m_state == State::READY; }

    // Set callback for state changes (called from worker thread!)
    void setStateChangeCallback(std::function<void()> callback);

    // Cleanup (call before shutdown)
    void shutdown();

    // Reset to IDLE state (e.g., after user dismisses error)
    void reset();

    // Debug mode: extracts to mxbmrp3_update_test/ subdirectory (for testing)
    void setDebugMode(bool enabled) { m_debugMode = enabled; }
    bool isDebugMode() const { return m_debugMode; }

    // Check for and clear the sentinel written after a successful auto-install,
    // confirming the new DLL is the one now running. Returns true once (deletes
    // the file), false on every subsequent call. Call on startup after
    // cleanupOldFiles(). Its one reader is the Fresh Coat achievement; the
    // post-update donation prompt it used to open is gone -- the plugin does
    // not ask for money (see the About page).
    bool checkAndClearUpdateInstalled();

    // Delete this plugin's own <name>.dlo.old an old updater left (call on startup)
    void cleanupOldFiles();

#if defined(MXBMRP3_TEST_BUILD)
    // Test-only: run the extract/install pipeline (backup → extract → verify →
    // rollback-on-failure) against a chosen directory with an in-memory ZIP,
    // bypassing the network download. Uses the real, non-debug path so the backup
    // and locked-file handling are exercised, unless debugMode asks for the
    // Updates tab's debug path. Returns extractAndInstall()'s result.
    bool testExtractAndInstall(const std::string& destDir,
                               const std::vector<char>& zipBytes, std::string& err,
                               bool debugMode = false) {
        setDebugMode(debugMode);
        { MutexLock lock(m_mutex); m_pluginPath = destDir; }
        return extractAndInstall(zipBytes, err);
    }
    // Test-only: the checksum gate the worker runs before extractAndInstall().
    const char* testChecksumError(const std::vector<char>& data, const std::string& expectedHash) {
        return checksumError(data, expectedHash);
    }
#endif

private:
    UpdateDownloader();
    ~UpdateDownloader();
    UpdateDownloader(const UpdateDownloader&) = delete;
    UpdateDownloader& operator=(const UpdateDownloader&) = delete;

    // Worker thread function
    void workerThread();

    // Download file from URL to memory (redirectDepth limits recursive redirects to prevent infinite loops)
    bool downloadFile(std::vector<char>& outData, std::string& outError, int redirectDepth = 0);
    static constexpr int MAX_REDIRECTS = 5;  // Limit redirect depth to prevent infinite loops

    // Extract ZIP from memory to plugin directory
    bool extractAndInstall(const std::vector<char>& zipData, std::string& outError);

    // Get plugin directory path
    std::string getPluginDirectory() const;

    // Backup/restore helpers for atomic updates
    bool createBackupDirectory(const std::string& backupDir);
    bool backupExistingFiles(const std::string& pluginDir, const std::string& backupDir);
    bool restoreFromBackup(const std::string& pluginDir, const std::string& backupDir,
                           const std::vector<std::string>& extractedFiles);
    void cleanupBackup(const std::string& backupDir);
    void cleanupExtractedFiles(const std::string& pluginDir, const std::vector<std::string>& files);
    bool verifyExtractedFiles(const std::string& pluginDir,
                              const std::vector<std::pair<std::string, size_t>>& expectedFiles);

    // Map ZIP filename to install path (handles .dlo vs data files)
    std::string mapToInstallPath(const std::string& zipFilename) const;

    // Notify state change
    void notifyStateChange();

    // Calculate SHA256 hash of data
    std::string calculateSHA256(const std::vector<char>& data);
    // The checksum gate before install: nullptr when verified, else the reason.
    const char* checksumError(const std::vector<char>& data, const std::string& expectedHash);

    // Step tracking helpers
    void resetSteps();
    void setStepStatus(Step step, StepStatus status);
    // Report how far the in-progress step is. Notifies (UI redraw) only when the
    // whole percentage changes, so a step costs at most ~100 redraws.
    void setStepProgress(size_t done, size_t total);
    // Steps slow enough to count 0-100% (Download, Extract, Install); the rest
    // are near-instant and just go from highlighted to OK.
    static bool stepCountsPercent(Step step) {
        return step == Step::DOWNLOAD || step == Step::EXTRACT || step == Step::INSTALL;
    }

    // Safely close all active HTTP handles (called from both shutdown and worker thread).
    // The mutex ensures exactly one caller closes the handles; the other gets nulls.
    void closeHttpHandles();

    std::atomic<State> m_state;
    std::atomic<bool> m_cancelRequested;
    std::atomic<bool> m_shutdownRequested;

    // Download parameters
    std::string m_downloadUrl MXB_GUARDED_BY(m_mutex);
    std::string m_checksumHash MXB_GUARDED_BY(m_mutex);
    // mt-plain: written by startDownload() on the game thread, which joins the previous worker first and only then starts the next; after that only the worker reads it
    size_t m_expectedSize;

    // Progress tracking
    std::atomic<size_t> m_bytesDownloaded;
    std::atomic<size_t> m_totalBytes;

    // Step-by-step progress tracking
    StepStatus m_stepStatus[static_cast<int>(Step::STEP_COUNT)] MXB_GUARDED_BY(m_mutex);
    // Percentage of the step currently IN_PROGRESS (-1 = that step doesn't count).
    // Only one step runs at a time, so one value serves them all.
    std::atomic<int> m_stepPercent;

    // Error message
    std::string m_errorMessage MXB_GUARDED_BY(m_mutex);

    // Threading
    mutable Mutex m_mutex;
    // joined-by: shutdown() (PluginManager::shutdown) + the re-arm join in
    // startDownload() before spawning a replacement.
    std::thread m_workerThread;
    // Copy under the lock, invoke OUTSIDE it (see notifyStateChange) — exactly the
    // shape the analysis should be pinning, so it carries the annotation.
    std::function<void()> m_stateChangeCallback MXB_GUARDED_BY(m_mutex);

    // HTTP handle tracking for cross-thread cancellation via WinHttpCloseHandle.
    // All three handles are stored so shutdown can close them explicitly rather than
    // relying on ambiguous cascade-close behavior when only the session is closed.
    Mutex m_httpHandleMutex;
    void* m_hHttpSession MXB_GUARDED_BY(m_httpHandleMutex) {nullptr};
    void* m_hHttpConnect MXB_GUARDED_BY(m_httpHandleMutex) {nullptr};
    void* m_hHttpRequest MXB_GUARDED_BY(m_httpHandleMutex) {nullptr};

    // Plugin path (cached)
    std::string m_pluginPath MXB_GUARDED_BY(m_mutex);

    // Debug mode: extract to test subdirectory
    std::atomic<bool> m_debugMode;

};
