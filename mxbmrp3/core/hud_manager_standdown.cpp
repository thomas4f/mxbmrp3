// ============================================================================
// core/hud_manager_standdown.cpp
// WHICH HUD STANDS DOWN for another one showing the same thing: the settings
// menu behind the Direct GL prompt. Nothing stands down for a deck: a panel
// switched on shows what a deck carries as well (his call, 2 Dec). What each
// means is at its declaration in hud_manager.h; the frame and the input pass
// both ask here.
//
// And the startup messages' one shown clock, off whichever of the two shows
// one (the Dash's card, the deck that carries the toasts).
//
// Pinned by tests/integration/tests/deck_hud_test.cpp (the Notice deck
// cases), messages_test.cpp (the clock) and gl_render_test.cpp (the prompt
// holding the menu back).
// ============================================================================
#include "hud_manager.h"

#include "settings_manager.h"
#include "system_messages.h"
#include "../hud/dash_hud.h"
#include "../hud/deck_hud.h"
#include "../hud/gl_confirm_hud.h"
#include "../hud/settings_hud.h"

bool HudManager::standsDown(const BaseHud* hud) const {
    if (!hud) return false;
    return m_pGlConfirm && m_pGlConfirm->isActive() && hud == m_pSettingsHud;
}

const DeckHud* HudManager::toastDeck() const {
    if (!isGroupEnabled(MasterGroup::Decks)) return nullptr;
    const DeckHud* notice = m_pDecks[static_cast<int>(DeckHud::Kind::Notice)];
    if (notice && notice->isVisibleAnySurface()) return notice;
    // The starter set's Carousel, as it takes the race notices (Notice focus)
    const DeckHud* carousel = m_pDecks[DeckHud::CAROUSEL_SLOT];
    return carousel && carousel->watchesNotices() ? carousel : nullptr;
}

void HudManager::tickStartupShown() {
    // The Dash's card first, else the deck's; stopped, not restarted, while
    // that panel is held back (the HUDs hidden)
    SystemMessages::Startup up = SystemMessages::Startup::None;
    bool counting = false;
    if (m_pDash && (m_pDash->isVisibleAnySurface() || m_pDash->isBorrowed())) {
        up = m_pDash->shownStartup();
        counting = !isHeldBack(m_pDash);
    }
    const DeckHud* deck = up == SystemMessages::Startup::None ? toastDeck() : nullptr;
    if (deck) {
        up = deck->shownStartup();
        counting = !isHeldBack(deck);
    }
    if (SystemMessages::getInstance().tickStartupShown(up, counting)) SettingsManager::getInstance().markDirty();
}
