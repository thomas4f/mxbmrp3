// ============================================================================
// core/spotter_manager_voice.cpp
// SpotterManager's TTS voice SETTING, the game-thread half: which Windows voice
// the player chose, the list of installed ones the settings row offers, and the
// resolved name handed to the worker. The SAPI calls themselves -- enumeration,
// SetVoice, speech -- are the worker's, in spotter_manager_audio.cpp.
//
// The game thread never touches Windows speech. The installed voices are read
// by the worker (requestTtsVoices) and adopted here when they land
// (adoptTtsVoices); until then the list is empty and the chosen voice is not
// resolved. spotter_manager.h, at getTtsVoices, says why and what pins it.
// ============================================================================
#include "spotter_manager.h"

#include "i18n.h"
#include "spotter_tts_voice.h"
#include "../diagnostics/logger.h"

#include <algorithm>
#include <utility>

void SpotterManager::setTtsVoice(const std::string& name) {
    m_ttsVoice = name;
    publishTtsVoice();
}

void SpotterManager::publishTtsVoice() {
    // Not before the installed voices are in. They are not asked for until
    // the player turns the spotter on (setEnabled), and then they are read on
    // the worker; adoptTtsVoices() comes back here when they land. Until then
    // the worker keeps the name it has -- the system default at first -- and a
    // name is never handed over unchecked, because the worker's retry is
    // bounded only by this check (see the SetVoice note in the audio file).
    if (m_voiceList != VoiceList::Ready) return;

    // Resolved HERE, not in publishAudioSettings() and not at the utterance.
    // Not at the utterance because the worker must not touch a game-thread
    // member (the setting, the session's voice list); not in
    // publishAudioSettings() because that is the volume/speed stepper's
    // per-tick callback, fired ten times a second while somebody holds the
    // volume arrow. The voice changes only
    // with the setting or the spotter's language (reloadCuePack), and both
    // land here, so this is the only place the lookup belongs.
    //
    // What crosses to the worker is the DISPLAY NAME, which the worker matches
    // against a live SAPI enumeration. Not `<voice required="Name=...">`
    // markup, which matches the token's Attributes\Name rather than its
    // display name and fails silently (spotter_tts_voice.h), and not a
    // resolved registry path: matching the display string ourselves has
    // neither problem, and it reaches the voices a path cannot — an engine
    // that produces its tokens through an enumerator has no registry path at
    // all.
    //
    // Checked here anyway, so an uninstalled voice says so ONCE at the click
    // rather than at every utterance. The setting is kept either way, so
    // reinstalling the voice restores the choice.
    std::string voiceName = m_ttsVoice;
    if (!m_ttsVoice.empty()) {
        const std::vector<std::string>& voices = *m_ttsVoices;
        const bool installed =
            std::find(voices.begin(), voices.end(), m_ttsVoice) != voices.end();
        if (!installed) {
            DEBUG_WARN_F("Spotter: TTS voice '%s' is not installed - using the "
                         "system default (the setting is kept)",
                         m_ttsVoice.c_str());
            voiceName.clear();
        }
    }
    // The system default, with the spotter speaking a language Windows'
    // default voice likely does not: that language's voice when one is
    // installed, so Swedish lines are not read in an English accent, nor
    // English lines in a Swedish one (SpotterTtsVoice::defaultLanguage). Only
    // the DEFAULT is replaced -- a voice the player picked is theirs. Without
    // one the default voice reads the lines anyway: the words are right even
    // when the accent is not.
    if (m_ttsVoice.empty()) {
        const std::string language = SpotterTtsVoice::defaultLanguage(
            m_spokenLanguage, m_speakEnglish, I18n::activeFolder());
        if (!language.empty()) {
            voiceName = SpotterTtsVoice::forLanguage(*m_ttsVoices, m_ttsVoiceLocales, language);
            if (voiceName.empty()) {
                DEBUG_INFO_F("Spotter: no '%s' voice installed - the default voice "
                             "reads the lines", language.c_str());
            }
        }
    }
    DEBUG_INFO_F("Spotter: TTS voice set to '%s'",
                 voiceName.empty() ? "system default" : voiceName.c_str());
    MutexLock lock(m_mutex);
    m_ttsVoicePublished = voiceName;
}

const std::shared_ptr<const std::vector<std::string>>& SpotterManager::getTtsVoices() {
    adoptTtsVoices();
    // Not asked for (spoken audio never on) or not back from the worker yet:
    // an empty list, NOT cached, so the real one replaces it when it lands.
    if (!m_ttsVoices) {
        static const std::shared_ptr<const std::vector<std::string>> s_none =
            std::make_shared<const std::vector<std::string>>();
        return s_none;
    }
    return m_ttsVoices;
}

void SpotterManager::requestTtsVoices() {
    if (m_voiceList != VoiceList::NotAsked) return;
    if (requestTtsVoicesFromWorker()) m_voiceList = VoiceList::Reading;
}

bool SpotterManager::adoptTtsVoices() {
    if (m_voiceList != VoiceList::Reading ||
        !m_voiceListArrived.load(std::memory_order_acquire)) {
        return false;
    }
    std::vector<std::pair<std::string, std::string>> fromWorker;
    {
        MutexLock lock(m_mutex);
        fromWorker = std::move(m_voiceListFromWorker);
    }
    std::vector<std::string> voices;
    voices.reserve(fromWorker.size());
    m_ttsVoiceLocales.clear();
    m_ttsVoiceLocales.reserve(fromWorker.size());
    for (auto& v : fromWorker) {
        voices.push_back(std::move(v.first));
        m_ttsVoiceLocales.push_back(std::move(v.second));
    }
    m_ttsVoices = std::make_shared<const std::vector<std::string>>(std::move(voices));
    m_voiceList = VoiceList::Ready;
    // The chosen voice waited for this list (publishTtsVoice).
    publishTtsVoice();
    return true;
}
