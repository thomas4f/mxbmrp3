// ============================================================================
// diagnostics/system_info.h
// The machine the plugin runs on: Windows (or Wine/Proton) version, CPU model
// and cores, physical memory. One home for what the usage survey, the
// Benchmark report and the log's environment block each need, so the three
// never disagree about the same PC.
//
// Every call reads Windows (registry, kernel32) and allocates at most one
// string: call it from one-time code, never per frame (processMemoryMB() is the
// exception: no allocation, polled every few seconds by MemoryWatch).
// ============================================================================
#pragma once

#include <cstddef>
#include <string>

namespace SystemInfo {

// Real OS version, robust against compatibility mode, with Wine/Proton/Steam
// Deck told apart: "Windows 11 (22631)", "Proton [Wine 8.0] (Linux)".
// "" when nothing could be determined.
std::string osVersion();

// The compatibility layers Windows applied to the game ("WIN7RTM
// DISABLEDXMAXIMIZEDWINDOWEDMODE" for Windows 7 mode plus "Disable fullscreen
// optimizations"); "" when none. Log only, never sent with the usage survey.
std::string compatibilityLayers();

// CPU model as Windows names it ("AMD Ryzen 9 5950X 16-Core Processor"),
// trimmed, written into `buf`; "unknown" when the registry has none. Returns
// a pointer into `buf`.
const char* cpuName(char* buf, size_t size);

// The Windows regional format as a locale name ("en-US", "de-DE"): the region
// the usage survey reports and display units follow (core/unit_region.h).
// "" when Windows has none.
std::string userLocale();

// Whether Windows shows the time of day in 24-hour form: for `locale`
// ("en-US"), or, when it is null, for the player's own regional format with
// any time format they set there by hand. What the Clock widget's System
// choice follows (core/unit_region.h). True when Windows cannot say.
bool clock24h(const char* locale);

// Logical processors across every processor group.
unsigned logicalCores();

struct Memory {
    bool ok = false;
    double totalGB = 0.0;
    double freeGB = 0.0;
};
Memory physicalMemory();

// The game process's commit charge in MB (PagefileUsage, which Windows documents
// as the same figure as PROCESS_MEMORY_COUNTERS_EX::PrivateUsage and which,
// unlike that one, Wine fills in). The plugin's own heap is the game's process
// heap, so this is the game and the plugin together. 0 when unknown. One
// kernel32 call, no allocation: cheap enough for MemoryWatch's few-second poll.
double processMemoryMB();

}  // namespace SystemInfo
