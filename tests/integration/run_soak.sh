#!/usr/bin/env bash
# ============================================================================
# tests/integration/run_soak.sh
# Memory soak: does the plugin keep memory it should let go of? Replays a real
# recorded 24-rider race (the Farm14 fixture) through the plugin PASSES times,
# every HUD on with every column and row, Draw pumped at ~60 fps between events,
# and compares two figures after the last pass with after pass 2:
#   plugin   what the plugin itself holds, by its own counter
#            (diagnostics/plugin_heap.h; plugin_heap_test.cpp proves it exact)
#   commit   the whole process's commit charge, as Windows reports it
# A per-event, per-lap or per-frame leak grows with every pass; the first two
# passes are warm-up (caches, fonts, reserve()s), after which a healthy plugin
# is flat. The plugin figure is exact, so its limit is tight; the process figure
# moves in heap-segment steps, so its limit is looser and it is there to catch
# what the counter cannot see (plain malloc in vendored C).
#
# Before the real run it proves it can fail: the plugin leaks LEAK_KB per pass
# on purpose (MXBMRP3_Test_HeapLeak) and BOTH checks must go red, so a broken
# measurement (a counter compiled out, Wine reporting 0, a replay that does
# nothing) cannot pass as "flat".
#
# Why: 6 Dec 2026 a player saw mxbikes.exe at 21 GB after updating; nothing
# tested the whole plugin over a long session. In-game the log carries the
# same two figures (diagnostics/memory_watch.h).
#
# Not covered: the Direct GL and companion renderers (no GL context here), web
# overlay clients, and plain malloc outside the replayed paths.
#
# Requires: mingw-w64 (posix), wine64, gzip.
# ============================================================================
set -uo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD="${HERE}/build"
FIXTURE="${HERE}/tests/fixtures/race_farm14_24riders.tape.gz"
TAPE=/tmp/mxbsoak_input.tape
PASSES=6
MAX_GROWTH_KB=1024          # process commit, after warm-up
MAX_PLUGIN_GROWTH_KB=256    # the plugin's own bytes, after warm-up
LEAK_KB=1024         # the self-test's own leak per pass

. "${HERE}/wine_env.sh"
mxb_wine_env
mxb_wine_no_crash_debugger

echo "== Building plugin DLL + soak_driver =="
"${HERE}/build.sh" || { echo "ERROR: plugin build failed"; exit 1; }
x86_64-w64-mingw32-g++ -std=c++17 -O2 -w -static -static-libgcc -static-libstdc++ \
    -I "${HERE}/harness" -I "${HERE}/../../mxbmrp3" -I "${HERE}/../../mxbmrp3/vendor" \
    "${HERE}/soak_driver.cpp" -o "${BUILD}/soak_driver.exe" -lws2_32 -lpsapi \
    || { echo "ERROR: soak_driver build failed"; exit 1; }
gunzip -c "${FIXTURE}" > "${TAPE}" || { echo "ERROR: gunzip failed"; exit 1; }
rm -rf /tmp/mxbsoak && mkdir -p /tmp/mxbsoak

# figure OUT PASS KEY -> that pass's value of KEY from the driver's lines.
figure() { echo "$1" | sed -n "s/^SOAK pass=$2 .*\b$3=\([0-9]*\).*/\1/p"; }

# run PASSES LEAK -> prints the driver's lines, then "plugin_growth_kb=N" and
# "growth_kb=N" (pass 2 to the last pass).
run() {
    local out
    out="$(cd "${BUILD}" && timeout 900 wine ./soak_driver.exe mxbmrp3_test.dlo \
        'Z:\tmp\mxbsoak_input.tape' "$1" "$2" 2>/dev/null)" || { echo "ERROR: driver failed"; return 1; }
    echo "${out}"
    local base last pbase plast
    base="$(figure "${out}" 2 commit_kb)";  last="$(figure "${out}" "$1" commit_kb)"
    pbase="$(figure "${out}" 2 plugin_kb)"; plast="$(figure "${out}" "$1" plugin_kb)"
    if [ -z "${base}" ] || [ -z "${last}" ] || [ "${base}" -eq 0 ]; then
        echo "ERROR: no commit figure from the driver"; return 1
    fi
    if [ -z "${pbase}" ] || [ -z "${plast}" ] || [ "${pbase}" -eq 0 ]; then
        echo "ERROR: no plugin figure from the driver (is the counter compiled in?)"; return 1
    fi
    echo "plugin_growth_kb=$(( plast - pbase ))"
    echo "growth_kb=$(( last - base ))"
}
growth() { echo "$1" | sed -n "s/^$2=//p"; }

echo "== Self-test: a ${LEAK_KB} KB/pass leak in the plugin must fail both checks =="
self="$(run 4 "${LEAK_KB}")" || { echo "${self}"; echo "FAIL: self-test run"; exit 1; }
echo "${self}"
g="$(growth "${self}" growth_kb)"; pg="$(growth "${self}" plugin_growth_kb)"
if [ "${pg}" -le "${MAX_PLUGIN_GROWTH_KB}" ]; then
    echo "FAIL: the plugin's counter did not see a deliberate leak (growth ${pg} KB) - the measurement is broken"
    exit 1
fi
if [ "${g}" -le "${MAX_GROWTH_KB}" ]; then
    echo "FAIL: the process figure did not see a deliberate leak (growth ${g} KB) - the measurement is broken"
    exit 1
fi

echo "== Soak: ${PASSES} passes =="
real="$(run "${PASSES}" 0)" || { echo "${real}"; echo "FAIL: soak run"; exit 1; }
echo "${real}"
g="$(growth "${real}" growth_kb)"; pg="$(growth "${real}" plugin_growth_kb)"
fail=0
if [ "${pg}" -gt "${MAX_PLUGIN_GROWTH_KB}" ]; then
    echo "FAIL: the plugin's own memory grew ${pg} KB between pass 2 and pass ${PASSES} (limit ${MAX_PLUGIN_GROWTH_KB} KB)"
    fail=1
fi
if [ "${g}" -gt "${MAX_GROWTH_KB}" ]; then
    echo "FAIL: process memory grew ${g} KB between pass 2 and pass ${PASSES} (limit ${MAX_GROWTH_KB} KB)"
    fail=1
fi
[ "${fail}" -eq 0 ] || exit 1
echo "PASS: memory flat after warm-up (plugin ${pg} KB, limit ${MAX_PLUGIN_GROWTH_KB} KB; process ${g} KB, limit ${MAX_GROWTH_KB} KB)"
