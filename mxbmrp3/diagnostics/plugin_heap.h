// ============================================================================
// diagnostics/plugin_heap.h
// How much memory THE PLUGIN holds: every block this DLL has allocated with
// operator new and not yet freed, counted as it happens.
//
// WHY IT EXISTS. When a player's game eats all their RAM, the process figure
// (SystemInfo::processMemoryMB) says only that mxbikes.exe grew. The plugin's
// heap IS the game's heap - the static CRT allocates from the one process heap -
// so no Windows call can tell our blocks from the game's. Counting our own
// allocations is the only way to put a number on "how much of it is ours".
//
// HOW. plugin_heap.cpp replaces the global operator new / operator delete for
// this DLL (and only this DLL: replacement is per module, the game's own
// allocations never pass through it). Each call adds or subtracts the block's
// USABLE size (_msize), so the two sides always agree whichever delete form the
// compiler picked, and the blocks themselves stay plain malloc blocks.
//
// COUNTED: everything the plugin's C++ allocates - containers, strings, JSON,
// std::function, the standard library's own allocations inside this DLL.
// NOT COUNTED: plain malloc in vendored C (miniz, during an update's unzip),
// over-aligned operator new (none on a hot path), thread stacks, the DLL image,
// and anything the GAME or the GPU driver allocates on our behalf (the textures
// and fonts it loads from our files). A leak in plugin code shows up here.
//
// SO THIS IS NOT THE PLUGIN'S WHOLE FOOTPRINT. Measured 6 Dec 2026 (Task
// Manager, same spot with and without the plugin): the game's private working
// set is about 344 MB larger with the plugin while this figure reads 4 MB. The
// rest is the game and the graphics driver keeping the plugin's pictures and
// fonts - steady, sized by the art shipped, and not something that can leak
// from here.
//
// COST. Two relaxed atomic adds and one _msize per allocation or free. The
// draw path allocates nothing (the perf ledger gates that), so a frame pays
// nothing.
//
// Compiled out under AddressSanitizer, which brings its own operator new;
// counted() is false there and every figure reads 0.
// ============================================================================
#pragma once

namespace PluginHeap {

// Whether the counting operators are compiled in (not in sanitizer builds).
bool counted();

// Bytes the plugin holds right now, by usable block size. Any thread.
long long liveBytes();

// Blocks the plugin holds right now. Any thread.
long long liveBlocks();

}  // namespace PluginHeap
