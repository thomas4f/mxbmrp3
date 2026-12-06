// ============================================================================
// diagnostics/video_memory.cpp
// See video_memory.h.
// ============================================================================
#include "video_memory.h"

#include <atomic>

namespace VideoMemory {

namespace {
std::atomic<long long> s_bytes[static_cast<int>(Owner::Count)]{};
}  // namespace

void setBytes(Owner owner, long long bytes) {
    s_bytes[static_cast<int>(owner)].store(bytes < 0 ? 0 : bytes, std::memory_order_relaxed);
}
void addBytes(Owner owner, long long delta) {
    s_bytes[static_cast<int>(owner)].fetch_add(delta, std::memory_order_relaxed);
}
long long bytes(Owner owner) {
    return s_bytes[static_cast<int>(owner)].load(std::memory_order_relaxed);
}
long long pluginBytes() {
    long long total = 0;
    for (const std::atomic<long long>& b : s_bytes) total += b.load(std::memory_order_relaxed);
    return total;
}

}  // namespace VideoMemory

#if defined(_WIN32)

#include <windows.h>
#include <dxgi1_4.h>

namespace VideoMemory {

namespace {

// Sampling-thread state: the DXGI module and every adapter that speaks 1.4.
constexpr int kMaxAdapters = 8;
struct Dxgi {
    bool tried = false;
    HMODULE module = nullptr;
    IDXGIAdapter3* adapters[kMaxAdapters] = {};
    double cardMB[kMaxAdapters] = {};
    int count = 0;
};
Dxgi s_dxgi;

void load(Dxgi& d) {
    d.tried = true;
    // System directory only: a dxgi.dll beside the game (ReShade and friends
    // ship one) is someone else's wrapper, and this must not be what loads it.
    d.module = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!d.module) return;
    using CreateFactory = HRESULT (WINAPI*)(REFIID, void**);
    const auto create = reinterpret_cast<CreateFactory>(
        reinterpret_cast<void*>(GetProcAddress(d.module, "CreateDXGIFactory1")));
    if (!create) return;
    IDXGIFactory1* factory = nullptr;
    if (FAILED(create(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))) || !factory) return;
    for (UINT i = 0; d.count < kMaxAdapters; ++i) {
        IDXGIAdapter1* adapter = nullptr;
        if (factory->EnumAdapters1(i, &adapter) != S_OK || !adapter) break;
        DXGI_ADAPTER_DESC1 desc{};
        IDXGIAdapter3* adapter3 = nullptr;
        // Software adapters (the Basic Render Driver) hold no card memory.
        if (SUCCEEDED(adapter->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
            SUCCEEDED(adapter->QueryInterface(__uuidof(IDXGIAdapter3), reinterpret_cast<void**>(&adapter3))) &&
            adapter3) {
            d.adapters[d.count] = adapter3;
            d.cardMB[d.count] = static_cast<double>(desc.DedicatedVideoMemory) / (1024.0 * 1024.0);
            ++d.count;
        }
        adapter->Release();
    }
    factory->Release();
}

}  // namespace

Game queryGame() {
    Game g;
    Dxgi& d = s_dxgi;
    if (!d.tried) load(d);
    // The card the game draws on is the one it holds the most on; a second
    // card (a laptop's other GPU) holds next to nothing for this process.
    for (int i = 0; i < d.count; ++i) {
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if (FAILED(d.adapters[i]->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info))) continue;
        const double usedMB = static_cast<double>(info.CurrentUsage) / (1024.0 * 1024.0);
        if (!g.ok || usedMB > g.usedMB) {
            g.usedMB = usedMB;
            g.cardMB = d.cardMB[i];
        }
        g.ok = true;
    }
    // A process that draws holds something. Zero from every card is "this
    // system does not really keep the figure" (Wine answers the call that way).
    if (g.ok && !(g.usedMB > 0.0)) g = Game{};
    return g;
}

void releaseGame() {
    Dxgi& d = s_dxgi;
    for (int i = 0; i < d.count; ++i) {
        if (d.adapters[i]) d.adapters[i]->Release();
        d.adapters[i] = nullptr;
    }
    d.count = 0;
    // The module stays loaded: unloading a system DLL the game or its driver
    // may share buys nothing. A later call (the worker restarted) loads afresh.
    d.tried = false;
}

}  // namespace VideoMemory

#else

namespace VideoMemory {
Game queryGame() { return Game{}; }
void releaseGame() {}
}  // namespace VideoMemory

#endif
