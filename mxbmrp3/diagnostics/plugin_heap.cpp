// ============================================================================
// diagnostics/plugin_heap.cpp
// See plugin_heap.h. The replaced global operator new / operator delete of
// this DLL, and the two counters they keep.
//
// WHICH FORMS. The scalar operator new, the scalar operator delete and the
// sized scalar delete. Every other unaligned form - new[], delete[], the
// nothrow pair, sized delete[] - is the library's default, and the standard
// requires each default to forward to one of these three, so they are counted
// without being repeated here. The over-aligned forms are left alone: they keep
// the library's own allocator on both sides and are simply not counted.
//
// SAME BEHAVIOUR AS THE LIBRARY'S. A block is malloc'd and free'd exactly as
// the default operators do it, so a pointer that crosses to plain free() (or
// back) behaves as it always has - though it would leave the COUNT one block
// out, so plugin code pairs new with delete (nothing in the tree mixes them;
// the soak gate would show such a path as steady growth). On exhaustion the new-handler is given its
// chance and then std::bad_alloc is thrown, as the default does: the callers
// that survive it today (the export guards, the thread bodies) still do.
//
// THE COUNTERS are constant-initialised atomics, so they are valid before any
// static constructor of this DLL runs and after the last destructor: operator
// new is called from both.
//
// ONE DEFINITION FOR EVERY BUILD. The test build's perf ledger used to carry
// its own replacement (core/test_hooks_perf.cpp); a second one cannot link, and
// two would drift. It now receives each allocation through PluginHeapTest
// below, compiled in under MXBMRP3_TEST_BUILD only.
// ============================================================================
#include "plugin_heap.h"

#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <new>

// AddressSanitizer replaces operator new itself and must keep doing so.
#if defined(__SANITIZE_ADDRESS__)
#define MXB_PLUGIN_HEAP_COUNTED 0
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define MXB_PLUGIN_HEAP_COUNTED 0
#endif
#endif
#if !defined(MXB_PLUGIN_HEAP_COUNTED)
#if defined(_WIN32)
#define MXB_PLUGIN_HEAP_COUNTED 1
#else
#define MXB_PLUGIN_HEAP_COUNTED 0   // _msize is the Windows CRT's
#endif
#endif

#if MXB_PLUGIN_HEAP_COUNTED

#include <malloc.h>   // _msize

#if defined(MXBMRP3_TEST_BUILD)
// core/test_hooks_perf.cpp: the ledger's game-thread counter and its
// allocation-site table.
namespace PluginHeapTest {
void onAlloc(std::size_t requested, std::size_t usable);
void onFree(std::size_t usable);
}
#endif

namespace {
std::atomic<long long> s_liveBytes{0};
std::atomic<long long> s_liveBlocks{0};
}  // namespace

void* operator new(std::size_t size) {
    const std::size_t want = size ? size : 1;   // a distinct non-null pointer for new T[0]
    void* p = std::malloc(want);
    while (p == nullptr) {
        const std::new_handler handler = std::get_new_handler();
        if (!handler) throw std::bad_alloc();   // banned-ok: operator new's own contract; the library's default throws the same
        handler();
        p = std::malloc(want);
    }
    const std::size_t usable = _msize(p);
    s_liveBytes.fetch_add(static_cast<long long>(usable), std::memory_order_relaxed);
    s_liveBlocks.fetch_add(1, std::memory_order_relaxed);
#if defined(MXBMRP3_TEST_BUILD)
    PluginHeapTest::onAlloc(size, usable);
#endif
    return p;
}

void operator delete(void* p) noexcept {
    if (!p) return;
    const std::size_t usable = _msize(p);
    s_liveBytes.fetch_sub(static_cast<long long>(usable), std::memory_order_relaxed);
    s_liveBlocks.fetch_sub(1, std::memory_order_relaxed);
#if defined(MXBMRP3_TEST_BUILD)
    PluginHeapTest::onFree(usable);
#endif
    std::free(p);
}

void operator delete(void* p, std::size_t) noexcept {
    ::operator delete(p);
}

namespace PluginHeap {
bool counted() { return true; }
long long liveBytes() { return s_liveBytes.load(std::memory_order_relaxed); }
long long liveBlocks() { return s_liveBlocks.load(std::memory_order_relaxed); }
}  // namespace PluginHeap

#else   // !MXB_PLUGIN_HEAP_COUNTED

namespace PluginHeap {
bool counted() { return false; }
long long liveBytes() { return 0; }
long long liveBlocks() { return 0; }
}  // namespace PluginHeap

#endif
