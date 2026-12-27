// ============================================================================
// diagnostics/logger.cpp
// Unified logging system - file logging in all builds, console in debug builds
// ============================================================================
#include "logger.h"
#include "../core/plugin_names.h"
#include <chrono>
#include <cstring>
#include <ctime>
#include <iostream>
#include <windows.h>
#include <shlobj.h>
#include "../core/atomic_file_writer.h"
#include "../core/plugin_constants.h"
#include "host_build_stamp.h"

namespace {
    constexpr const char* LOG_SUBDIRECTORY = MXB_USER_DIR_NAME;
    constexpr const char* LOG_FILENAME = "mxbmrp3_log.txt";
    // Reserved once for both buffers: a second of a busy session's logging, so
    // the steady state never grows them.
    constexpr size_t BUFFER_RESERVE = 64 * 1024;
    // Past this much unwritten, log() writes it out itself: the writer thread
    // should have long since, so something is holding it up, and the buffer must
    // not grow without bound meanwhile.
    constexpr size_t PENDING_FLUSH_BYTES = 256 * 1024;

    // ONE FILE, EARLIER SESSIONS KEPT. Every launch appends, under a dated
    // header line, so the log a player sends still holds the launch BEFORE the
    // one where they noticed something. What bounds it is a trim at launch
    // only: when the sessions already in the file exceed EARLIER_SESSIONS_CAP,
    // the oldest are dropped WHOLE until the rest fit. The running session is
    // never trimmed, so the file is at most the cap plus this session.
    // A real session is 25-35 KB (three player logs, Dec 2026), so the cap
    // holds some sixty of them. The header is written raw, without the
    // "[time] [LEVEL]" every logged line starts with, so no message can pass
    // for one.
    constexpr const char SESSION_HEADER[] = "==== Session ";
    constexpr const char SESSION_HEADER_AT_LINE_START[] = "\n==== Session ";
    constexpr long long EARLIER_SESSIONS_CAP = 2 * 1024 * 1024;
    // A file a trim could not shrink (see trimEarlierSessions) is appended to
    // as it is, up to this; past it the log starts over, as every launch did
    // before, so nothing can make it grow without end.
    constexpr long long LOG_HARD_CAP = 4 * EARLIER_SESSIONS_CAP;

    constexpr DWORD LOG_SHARE = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

    // Drop the oldest whole sessions from the log at `path` when it holds more
    // than the cap. Returns true when the file should be STARTED OVER by the
    // caller's open: no kept session fits, or the trim failed on a file past
    // the hard cap. On any other failure the file is left exactly as it was
    // and simply appended to; the next launch tries again.
    //
    // One read of at most the cap and one write of less, once per launch,
    // before the game has drawn a frame. The kept tail goes to a temp file
    // that is then moved over the log, so a crash or power cut mid-trim leaves
    // either the old file or the new one, never half of each.
    // If a second copy of the game is running on the same save folder, it
    // holds this file open; a trim then moves a new file over it and that
    // copy's later lines go to the old, replaced one. Rare, and only its log.
    bool trimEarlierSessions(const std::string& path) {
        // Closes on every way out, a throw included.
        struct Closer {
            HANDLE h = INVALID_HANDLE_VALUE;
            ~Closer() { close(); }
            void close() { if (h != INVALID_HANDLE_VALUE) { CloseHandle(h); h = INVALID_HANDLE_VALUE; } }
        } closer;
        try {
            const HANDLE in = closer.h = CreateFileA(path.c_str(), GENERIC_READ, LOG_SHARE, nullptr,
                                          OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (in == INVALID_HANDLE_VALUE) return false;   // no log yet
            LARGE_INTEGER size;
            size.QuadPart = 0;
            if (!GetFileSizeEx(in, &size) || size.QuadPart <= EARLIER_SESSIONS_CAP) return false;
            const bool pastHardCap = size.QuadPart > LOG_HARD_CAP;

            // The last cap's worth of the file: a session that starts inside it
            // fits, with everything after it.
            std::string window(static_cast<size_t>(EARLIER_SESSIONS_CAP), '\0');
            LARGE_INTEGER from;
            from.QuadPart = size.QuadPart - EARLIER_SESSIONS_CAP;
            size_t got = 0;
            bool readOk = SetFilePointerEx(in, from, nullptr, FILE_BEGIN) != FALSE;
            while (readOk && got < window.size()) {
                DWORD n = 0;
                readOk = ReadFile(in, &window[got], static_cast<DWORD>(window.size() - got), &n, nullptr) != FALSE;
                if (n == 0) break;
                got += n;
            }
            closer.close();   // before the move below, which replaces this file
            if (!readOk) return pastHardCap;
            window.resize(got);

            // A header counts only at the start of a line.
            const size_t at = window.find(SESSION_HEADER_AT_LINE_START);
            if (at == std::string::npos) return true;   // the newest session alone is past the cap
            const size_t keepFrom = at + 1;

            const std::string temp = path + ".tmp";
            const HANDLE out = CreateFileA(temp.c_str(), GENERIC_WRITE, 0, nullptr,
                                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (out == INVALID_HANDLE_VALUE) return pastHardCap;
            DWORD written = 0;
            const DWORD want = static_cast<DWORD>(window.size() - keepFrom);
            const bool wrote = WriteFile(out, window.data() + keepFrom, want, &written, nullptr) != FALSE
                               && written == want;
            CloseHandle(out);
            if (wrote && MoveFileExA(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) return false;
            DeleteFileA(temp.c_str());
            return pastHardCap;
        } catch (...) {
            return false;   // out of memory for the window: append, try again next launch
        }
    }

    // Set while THIS thread is inside the Logger's locked code. The crash filter
    // runs on the faulting thread, and if that thread faulted in here, a
    // try_lock is no protection: MSVC's std::mutex may hand a plain mutex back
    // to the thread that already owns it, and the buffer may be mid-append.
    thread_local bool t_inLogger = false;
    struct InLogger {
        InLogger() { t_inLogger = true; }
        ~InLogger() { t_inLogger = false; }
    };
}

Logger& Logger::getInstance() {
    static Logger instance;
    return instance;
}

std::string Logger::getLogFilePath(const char* savePath) const {
    std::string path;

    if (!savePath || savePath[0] == '\0') {
        // Use relative path when savePath is not provided
        path = std::string(".\\") + LOG_SUBDIRECTORY;
    } else {
        path = savePath;
        // Ensure path ends with backslash
        if (!path.empty() && path.back() != '/' && path.back() != '\\') {
            path += '\\';
        }
        path += LOG_SUBDIRECTORY;
    }

    // Create directory if it doesn't exist
    if (!CreateDirectoryA(path.c_str(), NULL)) {
        DWORD error = GetLastError();
        if (error != ERROR_ALREADY_EXISTS) {
            // Can't log this error since logger isn't initialized yet
            // Just continue - file open will fail with clearer message
        }
    }

    path += '\\';
    path += LOG_FILENAME;
    return path;
}

void Logger::initialize(const char* savePath) {
    if (m_initialized) return;

#ifdef _DEBUG
    initializeConsole();
#endif

    // Open the log file to APPEND (the note at SESSION_HEADER has why, and what
    // bounds it). Shared for read and write so the crash handler's CopyFileA and
    // a user's editor can open it while we hold it.
    //
    // Under the locks, and the scope is deliberately tight: neither is
    // recursive (see the caution in log()), and every info()/warn() below takes
    // them — holding them across those would deadlock on the startup banner. So
    // the open happens here and the results are carried out in locals; nothing
    // below this block touches the guarded members.
    bool opened = false;
    std::string logPath;
    {
        MutexLock fileLock(m_fileMutex);
        m_logFilePath = getLogFilePath(savePath);
        const bool startOver = trimEarlierSessions(m_logFilePath);
        m_file = CreateFileA(m_logFilePath.c_str(), GENERIC_WRITE, LOG_SHARE, nullptr,
                             startOver ? CREATE_ALWAYS : OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (m_file == INVALID_HANDLE_VALUE) m_file = nullptr;
        if (m_file != nullptr) {
            // To the end, then this session's header: the date the lines below
            // it lack, and where a later trim may cut. A blank line sets it off
            // from the session before.
            LARGE_INTEGER end;
            end.QuadPart = 0;
            LARGE_INTEGER at;
            at.QuadPart = 0;
            SetFilePointerEx(m_file, end, &at, FILE_END);
            SYSTEMTIME now;
            GetLocalTime(&now);
            char header[64];
            const int len = snprintf(header, sizeof(header), "%s%s%04d-%02d-%02d %02d:%02d:%02d ====\r\n",
                                     at.QuadPart > 0 ? "\r\n" : "", SESSION_HEADER,
                                     now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond);
            DWORD written = 0;
            if (len > 0) WriteFile(m_file, header, static_cast<DWORD>(len), &written, nullptr);
        }
        opened = (m_file != nullptr);
        logPath = m_logFilePath;
        m_writing.reserve(BUFFER_RESERVE);
        MutexLock lock(m_mutex);
        m_pending.reserve(BUFFER_RESERVE);
        // Before the first line: the banner's "Log file:" path is scrubbed too.
        resolveScrubFolders();
    }

    if (!opened) {
        // In debug builds, warn via console
#ifdef _DEBUG
        std::cerr << "WARNING: Failed to open log file: " << logPath << std::endl;
#endif
        // Continue without file logging - at least debug console works
    }

    m_initialized = true;

    // Log startup banner
    info("========================================");
    char banner[128];
    snprintf(banner, sizeof(banner), "%s v%s",
             PluginConstants::PLUGIN_DISPLAY_NAME,
             PluginConstants::PLUGIN_VERSION);
    info(banner);
    // Also what keeps SOURCE_NOTICE in the binary (core/plugin_version.cpp):
    // without this reference the linker strips it from release builds.
    info(PluginConstants::SOURCE_NOTICE);
    info("========================================");
    info("Logger initialized");

    // Host executable build fingerprint (diagnostics/host_build_stamp.h has
    // why it is the PE TimeDateStamp, and why it is read from the file).
    {
        char exeName[MAX_PATH] = { 0 };
        GetModuleFileNameA(nullptr, exeName, MAX_PATH);
        const char* baseName = strrchr(exeName, '\\');
        baseName = baseName ? baseName + 1 : exeName;
        if (const unsigned long stamp = HostBuildStamp::get()) {
            info("Host build: %s TimeDateStamp=0x%08lX",
                 baseName[0] ? baseName : "(unknown)", stamp);
        }
    }

    if (opened) {
        info("Log file: %s", logPath.c_str());
    } else {
        warn("File logging disabled (could not open log file)");
    }
}

void Logger::resolveScrubFolders() {  // MXB_REQUIRES(m_mutex)
    char folder[MAX_PATH] = { 0 };
    if (SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_PERSONAL, nullptr, SHGFP_TYPE_CURRENT, folder))) {
        LogScrub::setPrefix(m_scrub[0], folder, "<Documents>");
    }
    const DWORD n = GetEnvironmentVariableA("USERPROFILE", folder, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        LogScrub::setPrefix(m_scrub[1], folder, "%USERPROFILE%");
    }
}

void Logger::shutdown() {
    if (!m_initialized) return;

    info("Logger shutting down...");

    // Write out what is buffered, then close the file and clear the flag under
    // both locks. Today the locking is redundant (PluginManager joins every
    // background thread before shutting the logger down last), but a future
    // thread that logs past this point would otherwise race the close.
    {
        MutexLock fileLock(m_fileMutex);
        {
            MutexLock lock(m_mutex);
            m_writing.swap(m_pending);
            m_initialized = false;
        }
        writeOut();
        if (m_file != nullptr) {
            CloseHandle(m_file);
            m_file = nullptr;
        }
    }

#ifdef _DEBUG
    shutdownConsole();
#endif
}

void Logger::info(const char* message) {
    log("INFO", message);
}

void Logger::warn(const char* message) {
    log("WARN", message);
}

void Logger::error(const char* message) {
    log("ERROR", message);
}

void Logger::log(const char* level, const char* message) {
    if (!m_initialized) return;

    // Serialize concurrent log() calls from the game thread and the
    // background threads (HttpServer, Discord, UpdateChecker, RecordsHud,
    // UpdateDownloader). Without this, simultaneous appends to the line
    // buffer are UB and lines mangle in practice.
    //
    // CAUTION: m_mutex is not recursive. Do not call log() (or anything
    // that may transitively call log()) from inside any code path that
    // already holds it — e.g. don't route an exception's what() through
    // a logger that itself logs. Doing so will deadlock the calling
    // thread. The crash filter in crash_handler.cpp only ever TRY-locks
    // (flushForCrash) for this reason.
    bool writeNow = false;
    {
        InLogger inLogger;
        MutexLock lock(m_mutex);

        char timestamp[16];
        getCurrentTimestamp(timestamp, sizeof(timestamp));

        // The user folder never reaches the file (log_scrub.h). Wider than the
        // 1024-char format buffer: the label can be longer than the folder it
        // replaces, and a line naming it more than once must not lose its tail.
        char scrubbed[1280];
        LogScrub::scrub(message, scrubbed, sizeof(scrubbed), m_scrub, sizeof(m_scrub) / sizeof(m_scrub[0]));

        // Format the log line. CRLF by hand: the file is written raw, and the logs
        // users send are read in Notepad.
        char logLine[1360];  // scrubbed message + timestamp + level + formatting
        int len = snprintf(logLine, sizeof(logLine) - 2, "[%s] [%s] %s", timestamp, level, scrubbed);
        if (len < 0) len = 0;
        if (len > static_cast<int>(sizeof(logLine)) - 3) len = static_cast<int>(sizeof(logLine)) - 3;
        logLine[len++] = '\r';
        logLine[len++] = '\n';
        m_pending.append(logLine, static_cast<size_t>(len));

        // Inline while the writer thread is down, or when it has fallen far behind.
        writeNow = !AtomicFileWriter::isRunning() || m_pending.size() >= PENDING_FLUSH_BYTES;

#ifdef _DEBUG
        // Also write to console in debug builds
        if (m_consoleInitialized) {
            // Set colors based on log level
            if (strcmp(level, "ERROR") == 0) {
                std::cout << "\033[31m"; // Red
            } else if (strcmp(level, "WARN") == 0) {
                std::cout << "\033[33m"; // Yellow
            } else {
                std::cout << "\033[37m"; // White
            }

            std::cout.write(logLine, len - 2);   // the CRLF is the file's; endl below
            std::cout << "\033[0m"; // Reset color
            std::cout << std::endl;
        }
#endif
    }

    if (writeNow) {
        flushPending();
    } else if (level[0] == 'W' || level[0] == 'E') {
        // WARN / ERROR: on disk now, not at the next tick -- the line that says
        // what went wrong is the one a crash right after must not lose.
        AtomicFileWriter::wakeForLog();
    }
}

void Logger::flushPending() {
    if (!m_initialized) return;   // shutdown() wrote out the last of it
    InLogger inLogger;
    MutexLock fileLock(m_fileMutex);
    {
        MutexLock lock(m_mutex);
        if (m_pending.empty()) return;
        m_writing.swap(m_pending);   // both keep their capacity
    }
    writeOut();
}

void Logger::writeOut() {  // MXB_REQUIRES(m_fileMutex)
    if (m_file != nullptr && !m_writing.empty()) {
        DWORD written = 0;
        WriteFile(m_file, m_writing.data(), static_cast<DWORD>(m_writing.size()), &written, nullptr);
    }
    m_writing.clear();
}

// MXB_NO_TSA (declared in the header): TSA cannot follow capabilities taken by
// try_lock through the branches below.
void Logger::flushForCrash() {
    if (t_inLogger) return;
    if (!m_fileMutex.try_lock()) return;
    if (m_mutex.try_lock()) {
        if (m_file != nullptr && !m_pending.empty()) {
            DWORD written = 0;
            WriteFile(m_file, m_pending.data(), static_cast<DWORD>(m_pending.size()), &written, nullptr);
            m_pending.clear();
        }
        m_mutex.unlock();
    }
    m_fileMutex.unlock();
}

void Logger::getCurrentTimestamp(char* buffer, size_t bufferSize) {  // MXB_REQUIRES(m_mutex)
    // Cache timestamp at millisecond granularity to avoid expensive
    // system clock calls and localtime_s conversions on every log statement
    auto now = std::chrono::system_clock::now();
    auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()).count();

    // Only regenerate timestamp if millisecond changed
    if (nowMs != m_lastTimestampMs) {
        auto time_t = std::chrono::system_clock::to_time_t(now);
        auto ms = nowMs % 1000;

        struct tm timeinfo;
        // localtime_s writes timeinfo (output param); cppcheck can't model that.
        // cppcheck-suppress uninitvar
        localtime_s(&timeinfo, &time_t);

        snprintf(m_cachedTimestamp, sizeof(m_cachedTimestamp), "%02d:%02d:%02d.%03d",
            timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec, (int)ms);

        m_lastTimestampMs = nowMs;
    }

    // Copy cached timestamp to output buffer
    strncpy_s(buffer, bufferSize, m_cachedTimestamp, _TRUNCATE);
}

#ifdef _DEBUG
void Logger::initializeConsole() {
    if (m_consoleInitialized) return;

    // Check if a console already exists (e.g., when loaded by mxbmrp3_replay)
    HWND consoleWindow = GetConsoleWindow();
    bool consoleAlreadyExists = (consoleWindow != NULL);

    if (!consoleAlreadyExists) {
        // Allocate a console for this GUI application
        AllocConsole();

        // Redirect stdout, stdin, stderr to console
        freopen_s((FILE**)stdout, "CONOUT$", "w", stdout);
        freopen_s((FILE**)stderr, "CONOUT$", "w", stderr);
        freopen_s((FILE**)stdin, "CONIN$", "r", stdin);

        // Set console title dynamically from constants
        std::wstring title = std::wstring(L"") +
            std::wstring(PluginConstants::PLUGIN_DISPLAY_NAME, PluginConstants::PLUGIN_DISPLAY_NAME + strlen(PluginConstants::PLUGIN_DISPLAY_NAME)) +
            L" v" +
            std::wstring(PluginConstants::PLUGIN_VERSION, PluginConstants::PLUGIN_VERSION + strlen(PluginConstants::PLUGIN_VERSION));
        SetConsoleTitle(title.c_str());

        m_ownConsole = true;
    } else {
        m_ownConsole = false;
    }

    // Get console handle and set colors
    HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hConsole != INVALID_HANDLE_VALUE) {
        DWORD dwMode = 0;
        GetConsoleMode(hConsole, &dwMode);
        dwMode |= ENABLE_VIRTUAL_TERMINAL_PROCESSING;
        SetConsoleMode(hConsole, dwMode);
    }

    m_consoleInitialized = true;

    if (consoleAlreadyExists) {
        std::cout << "(Using existing console)\n";
    }
}

void Logger::shutdownConsole() {
    if (!m_consoleInitialized) return;

    // Only free the console if we created it
    if (m_ownConsole) {
        FreeConsole();
    }

    m_consoleInitialized = false;
}
#endif
