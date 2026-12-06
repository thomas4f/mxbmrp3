// ============================================================================
// diagnostics/video_memory.h
// Graphics memory (VRAM), as two figures that are kept apart on purpose because
// they are NOT the same kind of number:
//
//   GAME    what Windows says the whole game process holds on the graphics
//           card (dedicated memory): the game, its tracks and bikes, the
//           driver, and everything of ours. A measurement. It is the figure
//           Task Manager's "Dedicated GPU memory" column shows for the game.
//   PLUGIN  what the plugin is responsible for, COUNTED by us: the pictures
//           and fonts the game loads from our folder on our behalf, plus what
//           our own renderers (Direct GL, the companion window) upload. An
//           account, not a measurement: Windows keeps no per-DLL figure, and a
//           driver may pad, compress or page what it was handed. Its costing
//           was calibrated against the game's figure with and without the
//           plugin (core/hud_manager_video.cpp has the reading and its caveat).
//
// THE GAME FIGURE NEEDS WINDOWS 10. It comes from DXGI 1.4
// (IDXGIAdapter3::QueryVideoMemoryInfo), which Windows 7 and 8 do not have, and
// which Wine answers without real numbers. dxgi.dll is therefore loaded at RUN
// time, never imported: on a system without it - or in a compatibility mode
// that hides it - queryGame() returns ok=false, the plugin starts as it always
// has, and every reader shows no figure. Nothing else in the plugin depends on
// it.
//
// THE PLUGIN COUNT has one owner per source so each can restate its own total
// (a renderer that drops its texture cache sets its figure back to zero)
// without knowing about the others.
// ============================================================================
#pragma once

namespace VideoMemory {

struct Game {
    bool ok = false;         // false: no figure on this system
    double usedMB = 0.0;     // dedicated memory the process holds, on the card it uses most
    double cardMB = 0.0;     // that card's dedicated memory in all (0 if unknown)
};

// The game process's figure, asked of Windows now. First call loads DXGI and
// keeps the adapters; a few microseconds after that. Sampling thread only
// (MemoryWatch::tick), which also calls releaseGame() before it exits.
Game queryGame();
void releaseGame();

// Who put the bytes there.
enum class Owner {
    GameLoaded,   // sprites + fonts the game loads from our folder (HudManager, at DrawInit)
    DirectGL,     // textures our GL renderer uploads into the game's context
    Companion,    // textures + render targets of the companion window's own D3D11 device
    Count
};

// One owner's total, restated or moved. Any thread.
void setBytes(Owner owner, long long bytes);
void addBytes(Owner owner, long long delta);
long long bytes(Owner owner);
// All owners together.
long long pluginBytes();

// One instance's share of an owner's total (a renderer instance's textures, its
// fonts, its render targets). set() restates it and the owner's total follows;
// the share is withdrawn when the instance is destroyed, so a renderer that is
// torn down takes its bytes with it without a line of bookkeeping at the site.
class Share {
public:
    explicit Share(Owner owner) : m_owner(owner) {}
    ~Share() { set(0); }
    Share(const Share&) = delete;
    Share& operator=(const Share&) = delete;
    void set(long long bytes) {
        addBytes(m_owner, bytes - m_held);
        m_held = bytes;
    }
    void add(long long delta) { set(m_held + delta); }
    long long held() const { return m_held; }
private:
    Owner m_owner;
    long long m_held = 0;
};

// Bytes of one texture as it sits on the card, uncompressed: w*h*bytesPerPixel,
// times 4/3 for a full mip chain. The one formula every owner uses.
constexpr long long textureBytes(long long w, long long h, int bytesPerPixel, bool mipped) {
    return (w <= 0 || h <= 0) ? 0 : (mipped ? (w * h * bytesPerPixel * 4) / 3 : w * h * bytesPerPixel);
}

}  // namespace VideoMemory
