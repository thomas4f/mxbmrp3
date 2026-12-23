// ============================================================================
// core/youtube_chat_manager.h
// Read-only YouTube live chat for the stream chat HUD (StreamChatHud), beside
// TwitchChatManager and on the same threading contract.
//
// One worker thread resolves the configured channel to its current live stream
// (GET its /live page), adds any other stream the channel has live at the same
// time (its Live tab), then polls each chat (POST get_live_chat) at the delay
// YouTube asks for, merging them into one queue. core/youtube_chat.h decides what every response means; this
// file only does the requests and the waiting. Messages reach the game thread
// through a small bounded queue, drained only when an atomic flag says there
// is something in it.
//
// UNOFFICIAL INTERFACE. This is the chat popout's own web interface, not the
// Data API (see youtube_chat.h for why). When a response is not in the shape
// this build knows, the status becomes UNAVAILABLE ("Unavailable") and
// the worker re-checks rarely; nothing here can reach Twitch.
//
// WHEN IT CONNECTS. While enabled ([YouTube] enabled, the Stream Chat tab's YouTube
// Status toggle) AND a channel is set, independent of the HUD's visibility --
// the same rule as Twitch. The worker is started lazily by tick() on the first
// Draw that wants it, never during plugin initialize().
//
// CANCELLATION. The requests are synchronous WinHTTP calls; a channel change,
// switching off or shutdown closes the one in flight from the calling thread
// (the documented way to abort synchronous WinHTTP). m_hActive is that handle,
// guarded by m_mutex so the worker and the canceller never both close it. Waits
// between polls are condition-variable waits, so they end at once too.
// ============================================================================
#pragma once

#include "thread_safety.h"
#include "chat_event.h"
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <string>
#include <thread>
#include <vector>

// Declared in youtube_chat.h; opaque here so this header stays free of the JSON parser.
namespace YouTubeChat { enum class SessionEnd : uint8_t; struct ChatStream; struct ChatStreams; }

class YouTubeChatManager {
public:
    static YouTubeChatManager& getInstance();

    enum class Status : uint8_t {
        OFF = 0,       // switched off, or no channel set
        CONNECTING,    // fetching the live page / the first poll
        CONNECTED,     // polling the chat
        NOT_LIVE,      // the channel exists but is not live; re-checked every YouTubeChat::NOT_LIVE_RECHECK_S
        NOT_FOUND,     // YouTube has no such channel or video
        RETRYING,      // a request failed (network, 429, 5xx); waiting out the backoff
        UNAVAILABLE,   // a response this build does not recognise
    };

    // GAME THREAD. Channel as typed or pasted; normalized with
    // YouTubeChat::normalizeChannel. A change reconnects and queues a ClearAll
    // so the HUD drops the previous channel's YouTube lines.
    void setChannel(const std::string& input);
    const std::string& getChannel() const { return m_channelGame; }

    // GAME THREAD. The master switch (default OFF). Persisted as [YouTube] enabled.
    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabledGame; }

    // GAME THREAD, every frame (from StreamChatHud::update): starts the worker
    // when enabled with a channel. One bool test and one atomic load when running.
    void tick();

    Status getStatus() const;

    // One stream the channel has live now, as the settings list shows it.
    struct LiveStream {
        std::string videoId;
        std::string title;  // UTF-8, as YouTube sends it
    };
    // GAME THREAD. The streams whose chat is being read (refreshed by tick());
    // empty when not connected.
    const std::vector<LiveStream>& getLiveStreams() const { return m_liveGame; }
    // GAME THREAD. "" = every stream's chat (the default); else only that
    // video's. Never saved: a new broadcast is a new video, so every stream
    // shows again, and the choice also clears when its stream ends or the
    // channel changes.
    void setOnlyStream(const std::string& videoId);
    const std::string& getOnlyStream() const { return m_onlyGame; }
    // GAME THREAD. Moves whenever the list or the choice changes (a redraw cue).
    uint32_t getLiveVersion() const { return m_liveSeen; }

    // GAME THREAD. Move every queued event into `out` (appended). Returns false
    // without locking when nothing is queued.
    bool drain(std::vector<Chat::Event>& out);

    // Orchestrated shutdown (PluginManager::shutdown): cancel, join.
    void shutdown();

#ifdef MXBMRP3_TEST_BUILD
    // Test-only: feed one get_live_chat response body through the same parse-
    // and-queue path the worker uses (minus the network). Returns the
    // YouTubeChat::PollResult; an Unrecognized body sets UNAVAILABLE exactly as
    // a real poll would.
    // `videoId`: the chat it came from ("" = none, never filtered out).
    int testInjectPoll(const std::string& body, const std::string& videoId = std::string());
    // Test-only: make getStatus() report `status` (-1 = the real one). While
    // forced, no worker is started.
    void testForceStatus(int status) { m_testStatus.store(status); }
    // Test-only: report these streams as live (the settings list), as the
    // worker would publish them.
    void testSetLiveStreams(const std::vector<LiveStream>& streams);
#endif

    static constexpr size_t MAX_QUEUED_EVENTS = 256;
    static constexpr long long RESTART_INTERVAL_MS = 5000;

private:
    YouTubeChatManager() = default;
    ~YouTubeChatManager();
    YouTubeChatManager(const YouTubeChatManager&) = delete;
    YouTubeChatManager& operator=(const YouTubeChatManager&) = delete;

    void ensureWorker();                      // game thread
    void cancelActive();                      // any thread
    void workerMain();
    // `connected`: whether the chat was read at least once (RecheckPolicy).
    YouTubeChat::SessionEnd runSession(const std::string& channel, uint32_t generation, bool& connected);
    // runSession's steps. SessionIo is one attempt's connection and request
    // (youtube_chat_manager.cpp); every chat the channel has live is one
    // ChatStream (youtube_chat.h).
    struct SessionIo;
    bool openChat(SessionIo& io, YouTubeChat::ChatStream& stream, YouTubeChat::SessionEnd& why);
    void addListedStreams(SessionIo& io, const std::string& channel, YouTubeChat::ChatStreams& chats,
                          const std::string& clientVersion, const std::string& visitorData);
    YouTubeChat::SessionEnd pollChats(SessionIo& io, const std::string& channel, YouTubeChat::ChatStreams& chats,
                                      bool& connected);
    // Parse one poll body (from `videoId`'s chat) and queue its events.
    // Returns the PollResult.
    int handlePoll(const std::string& body, uint32_t generation, const std::string& videoId,
                   std::string& continuation, int& delayMs);
    void pushEvents(std::vector<Chat::Event>&& events, uint32_t generation, const std::string& videoId);
    // Worker: the streams now being read, for the settings list (null = none).
    void publishStreams(const YouTubeChat::ChatStreams* chats, uint32_t generation);
    void setLiveLocked(std::vector<LiveStream>&& live) MXB_REQUIRES(m_mutex);
    // Wait `ms`, or less if the config changes or shutdown starts. True when
    // the full wait passed with nothing changed.
    bool waitFor(long long ms, uint32_t generation);
    bool stillCurrent(uint32_t generation);

    static long long nowMs();

    std::string m_channelGame;  // mt-plain: game thread only; the worker reads m_channel under m_mutex
    bool m_enabledGame = false;  // mt-plain: game thread only; the worker reads m_wanted under m_mutex
    long long m_lastRestartMs = 0;  // mt-plain: game thread only (ensureWorker's restart throttle)
    bool m_startRefused = false;    // mt-plain: game thread only (ensureWorker: the system refused the last start)
    std::vector<LiveStream> m_liveGame;  // mt-plain: game thread only; tick() copies m_live when m_liveVersion moves
    std::string m_onlyGame;              // mt-plain: game thread only; mirrors m_only
    uint32_t m_liveSeen = 0;             // mt-plain: game thread only (the m_liveVersion last copied)

    Mutex m_mutex;
    std::condition_variable m_cv;
    std::string m_channel MXB_GUARDED_BY(m_mutex);
    bool m_wanted MXB_GUARDED_BY(m_mutex) = false;  // mirrors m_enabledGame
    uint32_t m_generation MXB_GUARDED_BY(m_mutex) = 0;  // bumped on every config change
    void* m_hActive MXB_GUARDED_BY(m_mutex) = nullptr;  // HINTERNET currently blocking
    std::deque<Chat::Event> m_queue MXB_GUARDED_BY(m_mutex);
    std::vector<LiveStream> m_live MXB_GUARDED_BY(m_mutex);  // published by the worker
    std::string m_only MXB_GUARDED_BY(m_mutex);  // "" = every stream; set by the game thread
    std::atomic<uint32_t> m_liveVersion{ 0 };  // bumped on every change to m_live / m_only

    std::atomic<bool> m_hasPending{ false };
    std::atomic<uint8_t> m_status{ static_cast<uint8_t>(Status::OFF) };
#ifdef MXBMRP3_TEST_BUILD
    std::atomic<int> m_testStatus{ -1 };
#endif
    std::atomic<bool> m_run{ false };
    std::atomic<bool> m_workerFinished{ false };
    // joined-by: shutdown() (PluginManager::shutdown, and the initialize() rollback);
    // the destructor only spins-then-detaches (thread_detach_grace.h).
    std::thread m_thread;
};
