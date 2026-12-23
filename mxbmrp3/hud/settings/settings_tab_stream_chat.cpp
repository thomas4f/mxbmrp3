// ============================================================================
// hud/settings/settings_tab_stream_chat.cpp
// Tab renderer and click handler for the stream chat (GLOBAL tab, "Stream
// Chat"): the Twitch and YouTube connections and the chat HUD they feed.
//
// Everything here persists in [Twitch] and [YouTube]
// (settings_manager_stream_chat.cpp), not the per-profile cache, because the chat
// HUD is global. The tab returns the HUD so the positioning preview and the
// standard Appearance rows reach it.
//
// THE CHANNEL FIELDS are the plugin's only text inputs. Clicking one starts a
// HotkeyManager TEXT capture (typing, Ctrl+V, cursor keys) and records
// which field it is for (SettingsHud::m_textField); Enter or a second click
// commits, ESC cancels -- the commit is picked up in SettingsHud::update() and
// normalized by that platform's manager, so a pasted URL is reduced there.
// ============================================================================
#include "settings_layout.h"
#include "../settings_hud.h"
#include "../stream_chat_hud.h"
#include "../../core/hud_manager.h"
#include "../../core/hotkey_manager.h"
#include "../../core/twitch_chat_manager.h"
#include "../../core/twitch_irc.h"
#include "../../core/youtube_chat_manager.h"
#include "../../core/youtube_chat.h"
#include "../../core/text_edit.h"
#include "../../core/color_config.h"
#include "../../core/plugin_utils.h"
#include "../../core/platform_caps.h"
#include "../../core/plugin_constants.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

using namespace PluginConstants;

bool SettingsHud::handleClickTabStreamChat(const ClickRegion& region) {
    const bool twitchEdit = region.type == ClickRegion::TWITCH_CHANNEL_EDIT;
    const bool youtubeEdit = region.type == ClickRegion::YOUTUBE_CHANNEL_EDIT;
    if (!twitchEdit && !youtubeEdit) return false;
    const TextField field = twitchEdit ? TextField::TWITCH_CHANNEL : TextField::YOUTUBE_CHANNEL;
    HotkeyManager& hk = HotkeyManager::getInstance();
    if (hk.isCapturing() && hk.getCaptureType() == CaptureType::TEXT && m_textField == field) {
        hk.commitTextCapture();  // second click = Enter
    } else {
        // A key-binding capture, or the other field's typing, ends here unsaved.
        hk.cancelCapture();
        m_textField = field;
        if (twitchEdit) {
            hk.startTextCapture(TwitchChatManager::getInstance().getChannel(), TwitchIrc::MAX_CHANNEL_LEN, TextKeys::NAME);
        } else {
            // A handle is edited without its '@' (the field shows one), so the
            // typed part is at most 30 characters; a pasted URL goes through the
            // paste path, which is capped separately (HotkeyManager).
            hk.startTextCapture(YouTubeChat::editableChannel(YouTubeChatManager::getInstance().getChannel()),
                YouTubeChat::MAX_CHANNEL_LEN - 1, TextKeys::HANDLE);
        }
    }
    setDataDirty();
    return true;
}

namespace {
// "Live now": the streams the YouTube channel has live, every one's chat shown
// by default. With two or more, the dropdown can show just one (with one, it
// only names it); that choice is
// never saved and clears when the stream ends, so a new broadcast always shows
// every chat without the streamer doing anything.
void addLiveStreamsRow(SettingsLayoutContext& ctx, const std::vector<YouTubeChatManager::LiveStream>& live,
                       const std::string& only) {
    const size_t room = static_cast<size_t>(std::max(4, ctx.valueChars()));
    std::vector<std::string> ids;
    std::vector<std::string> names;
    const bool several = live.size() > 1;
    if (several) {
        ids.emplace_back();
        names.emplace_back(TR("All streams"));
    }
    for (const auto& s : live) {
        ids.push_back(s.videoId);
        std::string label = YouTubeChat::streamLabel(s.title, room);
        names.push_back(label.empty() ? std::string(TR("Untitled")) : std::move(label));
    }
    int current = 0;
    for (size_t i = 0; i < ids.size(); ++i) {
        if (!ids[i].empty() && ids[i] == only) current = static_cast<int>(i);
    }
    SettingsHud::CycleControl control;
    control.count = static_cast<int>(ids.size());
    control.get = [current]() { return current; };
    control.set = [ids](int i) {
        if (i >= 0 && static_cast<size_t>(i) < ids.size()) YouTubeChatManager::getInstance().setOnlyStream(ids[static_cast<size_t>(i)]);
    };
    control.nameOf = [names](int i) {
        return (i >= 0 && static_cast<size_t>(i) < names.size()) ? names[static_cast<size_t>(i)] : std::string();
    };
    // One stream is still a live row, not a greyed one: it names what is being read.
    ctx.addCycleControl(TR("Live now"), names[static_cast<size_t>(current)].c_str(), control, nullptr, true,
        false, "youtube.live_now");
}
}  // namespace

// NOLINTNEXTLINE(readability-function-size): predates the 250-line cap; split it, never grow it
BaseHud* SettingsHud::renderTabStreamChat(SettingsLayoutContext& ctx) {
    StreamChatHud* hud = &HudManager::getInstance().getStreamChatHud();
    TwitchChatManager& twitch = TwitchChatManager::getInstance();
    YouTubeChatManager& youtube = YouTubeChatManager::getInstance();
    ColorConfig& colors = ColorConfig::getInstance();
    const HotkeyManager& hk = HotkeyManager::getInstance();
    const bool textCapture = hk.isCapturing() && hk.getCaptureType() == CaptureType::TEXT;

    ctx.addTabTooltip("stream_chat");

    // A platform's on/off, its Enabled box (with the connection status beside it).
    SettingsHud* settings = ctx.parent;
    const auto chatSwitch = [settings, hud](bool isTwitch) {
        return SettingsHud::CycleControl::onOff([isTwitch]() {
            return isTwitch ? TwitchChatManager::getInstance().isEnabled()
                            : YouTubeChatManager::getInstance().isEnabled();
        }, [settings, hud, isTwitch](bool on) {
            TwitchChatManager& tw = TwitchChatManager::getInstance();
            YouTubeChatManager& yt = YouTubeChatManager::getInstance();
            if (isTwitch) tw.setEnabled(on);
            else yt.setEnabled(on);
            if (!on) return;
            // Switching a chat on is asking to SEE it: show the HUD on the
            // surface the menu is on, if it is not already. (Switching off does
            // not hide it -- the panel then says so -- and hiding never
            // disconnects: the switches are independent after this.)
            if (!hud->isVisibleOnActiveSurface()) settings->toggleHudOnActiveSurface(hud);
            // On with no channel cannot connect: open the field so the next
            // thing typed is the name (the row reads "No channel" in warning).
            const bool noChannel = isTwitch ? tw.getChannel().empty() : yt.getChannel().empty();
            if (!noChannel) return;
            HotkeyManager& keys = HotkeyManager::getInstance();
            keys.cancelCapture();
            if (isTwitch) {
                settings->m_textField = TextField::TWITCH_CHANNEL;
                keys.startTextCapture("", TwitchIrc::MAX_CHANNEL_LEN, TextKeys::NAME);
            } else {
                settings->m_textField = TextField::YOUTUBE_CHANNEL;
                keys.startTextCapture("", YouTubeChat::MAX_CHANNEL_LEN - 1, TextKeys::HANDLE);
            }
        });
    };

    // Both chats come off the internet: with nothing to connect with (no
    // WinHTTP; the browser build) the channel rows grey and read N/A, like Steam
    // without Steam (core/platform_caps.h). The chat panel's look stays editable.
    const bool online = PlatformCaps::has(PlatformCaps::Cap::Internet);

    // One "<Platform> [name]" row. `editing` = the running text capture is this
    // field's; `handlePrefix` = YouTube's fixed '@' in front of a typed handle.
    auto addChannelField = [&](const char* label, bool editing, const std::string& channel,
                               SettingsHud::ClickRegion::Type regionType, const char* tooltipId,
                               bool handlePrefix) {
        // The field's region is the next one pushed (SettingsLayoutContext::addTextField).
        const size_t fieldRegion = ctx.parent->m_clickRegions.size();
        const bool hovered = ctx.parent->m_hoveredRegionIndex == static_cast<int>(fieldRegion);

        // Visible characters: the value and the dropdown caret's cell, so the box
        // starts and ends where a dropdown box does and the text sits on the value
        // column. The longest Twitch name (25) fits; a longer handle or pasted URL
        // shows its tail while editing.
        const int fieldChars = ctx.textFieldChars();
        char inner[64];
        unsigned long color;
        int cursorColumn = -1;  // editing: the caret's column in the field
        if (editing) {
            // The text scrolls to keep the cursor in view (TextEdit::viewStart);
            // the caret is drawn before its column, past the end when appending.
            const std::string& text = hk.getCaptureText();
            const bool prefix = handlePrefix && YouTubeChat::showsHandlePrefix(text);
            const size_t cols = static_cast<size_t>(fieldChars - (prefix ? 1 : 0));
            const size_t cursor = hk.getCaptureCursor();
            const size_t from = TextEdit::viewStart(text.size(), cursor, cols);
            snprintf(inner, sizeof(inner), "%s%.*s", prefix ? "@" : "",
                static_cast<int>(std::min(text.size() - from, cols)), text.c_str() + from);
            cursorColumn = static_cast<int>(cursor - from) + (prefix ? 1 : 0);
            color = colors.getAccent();
        } else if (channel.empty()) {
            snprintf(inner, sizeof(inner), "%s", TR("Click to set"));
            color = hovered ? colors.getAccent() : colors.getMuted();
        } else {
            // A stored handle can be longer than the field (YouTube's run to 31):
            // cut it at the field.
            snprintf(inner, sizeof(inner), "%.*s", fieldChars, channel.c_str());
            color = hovered ? colors.getAccent() : colors.getPrimary();
        }
        if (!online) color = colors.getMuted();
        ctx.addTextField(label, inner, color, editing, cursorColumn, regionType, tooltipId, online);
        // An outside page's field (settings_outline.h): what it sends is taken as a
        // paste is (printable ASCII, a URL's length), and set as a commit sets it.
        const bool isTwitch = regionType == SettingsHud::ClickRegion::TWITCH_CHANNEL_EDIT;
        const int outlined = ctx.parent->m_outline.custom(SettingsOutline::Kind::Text, label, channel.c_str(),
            tooltipId, online, [isTwitch](const nlohmann::json& ev) {
                const auto value = ev.find("value");
                if (value == ev.end() || !value->is_string()) return;
                const std::string text = HotkeyManager::pastedText(value->get_ref<const std::string&>().c_str());
                if (isTwitch) TwitchChatManager::getInstance().setChannel(text);
                else YouTubeChatManager::getInstance().setChannel(text);
            });
        if (outlined >= 0) ctx.parent->m_outline.items[static_cast<size_t>(outlined)].maxLen = 256;
    };

    // === APPEARANCE ===
    ctx.addSectionHeading(TR("Appearance"));
    ctx.addStandardHudControls(hud);

    // === CHANNELS === Both platforms in one section, each a channel field and
    // its Status toggle, under ONE note: the tab is among the tallest on the menu,
    // and a second heading and note pushed the themed panel past the bottom of
    // the screen (settings_render_test / theme_geometry_test).
    ctx.addSectionHeading(TR("Channels"));
    const bool editingTwitch = textCapture && ctx.parent->m_textField == TextField::TWITCH_CHANNEL;
    const bool editingYouTube = textCapture && ctx.parent->m_textField == TextField::YOUTUBE_CHANNEL;
    const std::string& twitchChannel = twitch.getChannel();
    const std::string& youtubeChannel = youtube.getChannel();
    const TwitchChatManager::Status twitchStatus = twitch.getStatus();
    const YouTubeChatManager::Status youtubeStatus = youtube.getStatus();
    {
        addChannelField(TR("Twitch"), editingTwitch, twitchChannel, SettingsHud::ClickRegion::TWITCH_CHANNEL_EDIT,
            "twitch.channel", /*handlePrefix=*/false);

        // Status: the Discord row's shape and colour language -- a tick box
        // with a status whose text is the live state (muted off, primary while working
        // on it, green connected, warning when something is wrong). Clicking it
        // switches the CONNECTION, which is independent of the HUD's visibility:
        // a hidden chat keeps its conversation, and Show mode only hides.
        const char* statusText = TR("Off");
        unsigned long statusColor = colors.getMuted();
        if (!twitch.isEnabled()) {
            statusText = TR("Off");
        } else if (twitchChannel.empty()) {
            statusText = TR("No channel");           // on, but nothing to connect to
            statusColor = colors.getWarning();
        } else {
            switch (twitchStatus) {
            case TwitchChatManager::Status::OFF:        statusText = TR("Off"); break;
            case TwitchChatManager::Status::CONNECTING: statusText = TR("Connecting"); statusColor = colors.getPrimary(); break;
            case TwitchChatManager::Status::JOINING:    statusText = TR("Joining"); statusColor = colors.getPrimary(); break;
            case TwitchChatManager::Status::CONNECTED:  statusText = TR("Connected"); statusColor = colors.getPositive(); break;
            case TwitchChatManager::Status::NOT_FOUND:  statusText = TR("Not found?"); statusColor = colors.getWarning(); break;
            case TwitchChatManager::Status::RETRYING:   statusText = TR("Retrying"); statusColor = colors.getWarning(); break;
            }
        }
        if (!online) { statusText = PluginConstants::Placeholders::NOT_AVAILABLE; statusColor = colors.getMuted(); }
        ctx.addToggleControl(TR("Enabled"), chatSwitch(true), online,
            "twitch.status", statusText, statusColor);
    }
    {
        // The Twitch rows' shape; the states YouTube adds are "not live", which
        // is normal between streams, and "Can't read" -- the chat panel's
        // "YouTube Chat Unavailable" -- a format this build cannot read.
        addChannelField(TR("YouTube"), editingYouTube, youtubeChannel, SettingsHud::ClickRegion::YOUTUBE_CHANNEL_EDIT,
            "youtube.channel", /*handlePrefix=*/true);

        const char* statusText = TR("Off");
        unsigned long statusColor = colors.getMuted();
        if (!youtube.isEnabled()) {
            statusText = TR("Off");
        } else if (youtubeChannel.empty()) {
            statusText = TR("No channel");
            statusColor = colors.getWarning();
        } else {
            switch (youtubeStatus) {
            case YouTubeChatManager::Status::OFF:         statusText = TR("Off"); break;
            case YouTubeChatManager::Status::CONNECTING:  statusText = TR("Connecting"); statusColor = colors.getPrimary(); break;
            case YouTubeChatManager::Status::CONNECTED:   statusText = TR("Connected"); statusColor = colors.getPositive(); break;
            case YouTubeChatManager::Status::NOT_LIVE:    statusText = TR("Not live"); statusColor = colors.getPrimary(); break;
            case YouTubeChatManager::Status::NOT_FOUND:   statusText = TR("Not found?"); statusColor = colors.getWarning(); break;
            case YouTubeChatManager::Status::RETRYING:    statusText = TR("Retrying"); statusColor = colors.getWarning(); break;
            case YouTubeChatManager::Status::UNAVAILABLE: statusText = TR("Can't read"); statusColor = colors.getWarning(); break;
            }
        }
        if (!online) { statusText = PluginConstants::Placeholders::NOT_AVAILABLE; statusColor = colors.getMuted(); }
        ctx.addToggleControl(TR("Enabled"), chatSwitch(false), online,
            "youtube.status", statusText, statusColor);
    }
    {
        // The one note: the field being edited, else what to do about the first
        // problem a Status row names (the states the chat panel reports), else
        // the unofficial-support note.
        const bool twitchOn = twitch.isEnabled();
        const bool youtubeOn = youtube.isEnabled();
        const char* const unofficial = TR("Note: YouTube chat is unofficial.");
        const char* note = unofficial;
        if (editingTwitch) {
            note = TR("Type or Ctrl+V a name or URL. Enter saves, ESC cancels.");
        } else if (editingYouTube) {
            note = TR("Type or Ctrl+V a @handle or URL. Enter saves, ESC cancels.");
        } else if (twitchOn && twitchChannel.empty()) {
            note = TR("Enter your Twitch channel name above to connect.");
        } else if (twitchOn && twitchStatus == TwitchChatManager::Status::NOT_FOUND) {
            note = TR("Twitch didn't confirm this channel - check the spelling.");
        } else if (twitchOn && twitchStatus == TwitchChatManager::Status::RETRYING) {
            note = TR("Twitch connection lost - retrying automatically.");
        } else if (youtubeOn && youtubeChannel.empty()) {
            note = TR("Enter your YouTube @handle above to connect.");
        } else if (youtubeOn && youtubeStatus == YouTubeChatManager::Status::UNAVAILABLE) {
            note = TR("YouTube chat can't be read. Support is unofficial.");
        } else if (youtubeOn && youtubeStatus == YouTubeChatManager::Status::NOT_FOUND) {
            note = TR("YouTube has no such channel - check the spelling.");
        } else if (youtubeOn && youtubeStatus == YouTubeChatManager::Status::RETRYING) {
            note = TR("YouTube connection lost - retrying automatically.");
        } else if (youtubeOn && youtubeStatus == YouTubeChatManager::Status::NOT_LIVE) {
            note = TR("YouTube: not live right now - checking every minute.");
        }
        // Connected with nothing to fix: the streams being read take the note's
        // place (the tab is at its height limit, see CHANNELS above).
        const auto& live = youtube.getLiveStreams();
        if (note == unofficial && youtubeOn && online && !live.empty() &&
            youtubeStatus == YouTubeChatManager::Status::CONNECTED) {
            addLiveStreamsRow(ctx, live, youtube.getOnlyStream());
        } else {
            ctx.addNote(note);
        }
    }

    // === LAYOUT === (the Event Log's controls, same wording)
    ctx.addSectionHeading(TR("Layout"));
    ctx.beginColumns(2, 6);   // side by side (beginColumns)
    static const char* const kModes[] = { N_("Off"), N_("Always"), N_("Auto-hide") };
    const bool modeOff = (hud->m_displayMode == StreamChatHud::DisplayMode::OFF);
    ctx.addCycleControl(TR("Show mode"), cycleName(kModes, static_cast<int>(hud->m_displayMode)),
        SettingsHud::CycleControl::enumMember(hud, &StreamChatHud::m_displayMode, 3, hud, kModes),
        hud, true, modeOff, "stream_chat.display_mode");

    char buf[16];
    snprintf(buf, sizeof(buf), "%ds", hud->m_autoHideDurationMs / 1000);
    ctx.addSteppedControl(TR("Duration"), buf,
        SettingsHud::SteppedControl::intRange(&hud->m_autoHideDurationMs,
            StreamChatHud::AUTO_HIDE_STEP_MS, StreamChatHud::MIN_AUTO_HIDE_MS,
            StreamChatHud::MAX_AUTO_HIDE_MS, hud),
        hud, hud->m_displayMode == StreamChatHud::DisplayMode::AUTO_HIDE, false,
        "stream_chat.duration");

    // Display order: Newest / Oldest, the Event Log's row
    const char* orderStr = (hud->m_displayOrder == StreamChatHud::DisplayOrder::NEWEST_FIRST)
        ? TR("Newest") : TR("Oldest");
    static const char* const kOrderNames[] = { N_("Oldest"), N_("Newest") };   // OLDEST_FIRST, NEWEST_FIRST
    ctx.addCycleControl(TR("Display order"), orderStr,
        SettingsHud::CycleControl::enumMember(hud, &StreamChatHud::m_displayOrder, 2, hud, kOrderNames),
        hud, true, false, "stream_chat.order");

    snprintf(buf, sizeof(buf), "%d", hud->m_maxRows);
    ctx.addSteppedControl(TR("Lines to show"), buf,
        SettingsHud::SteppedControl::intRange(&hud->m_maxRows, 1,
            StreamChatHud::MIN_ROWS, StreamChatHud::MAX_ROWS, hud),
        hud, true, false, "stream_chat.max_lines");

    // Characters, not Gap Bar's percent: the wrap counts characters, so the
    // number shown is exactly how long a line of chat can be.
    snprintf(buf, sizeof(buf), "%d", hud->m_widthChars);
    ctx.addSteppedControl(TR("Width"), buf,
        SettingsHud::SteppedControl::intRange(&hud->m_widthChars, 1,
            StreamChatHud::MIN_WIDTH_CHARS, StreamChatHud::MAX_WIDTH_CHARS, hud),
        hud, true, false, "stream_chat.width");

    SettingsHud::CycleControl timestamps = SettingsHud::CycleControl::boolMember(&hud->m_showTimestamps, hud);
    timestamps.nameOf = [](int i) { return std::string(i == 1 ? TR("Clock") : TR("Off")); };
    ctx.addCycleControl(TR("Timestamp"), hud->m_showTimestamps ? TR("Clock") : TR("Off"), timestamps,
        hud, true, !hud->m_showTimestamps, "stream_chat.timestamp");

    ctx.endColumns();

    // === MESSAGES ===
    ctx.addSectionHeading(TR("Messages"));
    ctx.beginToggles(7);
    auto addBool = [&](const char* label, bool* value, const char* tooltipId) {
        ctx.addToggleControl(label, SettingsHud::CycleControl::boolMember(value, hud), true, tooltipId);
    };
    addBool(TR("Name colors"), &hud->m_nameColors, "stream_chat.name_colors");
    addBool(TR("Message colors"), &hud->m_textColors, "stream_chat.text_colors");
    // One switch for every role icon; the INI keeps the per-role bits.
    ctx.addToggleControl(TR("Role icons"), SettingsHud::CycleControl::onOff([hud]() { return hud->m_roleMask != 0; },
        [hud](bool on) { hud->m_roleMask = on ? StreamChatHud::ROLES_ALL : 0; }, hud), true, "stream_chat.roles");
    addBool(TR("Emote names"), &hud->m_showEmotes, "stream_chat.emotes");
    addBool(TR("Hide commands"), &hud->m_hideCommands, "stream_chat.hide_commands");
    addBool(TR("Hide bots"), &hud->m_hideBots, "stream_chat.hide_bots");
    addBool(TR("Hide links"), &hud->m_hideLinks, "stream_chat.hide_links");
    ctx.endColumns();
    ctx.beginColumns(2, 1);
    {
        static const char* const kIcons[] = { N_("Off"), N_("On"), N_("Auto") };
        ctx.addCycleControl(TR("Platform icons"), cycleName(kIcons, static_cast<int>(hud->m_platformIcons)),
            SettingsHud::CycleControl::enumMember(hud, &StreamChatHud::m_platformIcons, 3, hud, kIcons),
            hud, true, hud->m_platformIcons == StreamChatHud::PlatformIcons::OFF,
            "stream_chat.platform_icons");
    }
    ctx.endColumns();

    return hud;
}
