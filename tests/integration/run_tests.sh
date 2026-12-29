#!/usr/bin/env bash
# ============================================================================
# tests/integration/run_tests.sh
# One runner for every headless integration test. Cross-compiles the plugin to a
# Windows DLL (mingw-w64), then builds and runs each self-contained doctest in
# tests/integration/tests/ under Wine — the test loads the DLL, drives the real PiBoSo
# callbacks via PluginHost, and asserts the plugin's own /api/state JSON with
# nlohmann::json. No game, no Windows, no per-test asserter or runner script.
#
# Each tests/*.cpp is its own doctest binary (its own plugin lifecycle + HTTP
# port), so they run in isolated processes with a clean save dir each. Pass a
# filter to run a subset:
#
#   ./tests/integration/run_tests.sh                 # build + run all
#   ./tests/integration/run_tests.sh race sessions   # only those (basename match)
#
# Requires: mingw-w64 (posix threads), wine64. See TESTING.md.
# Exit non-zero if the build fails or any test binary exits non-zero.
# ============================================================================
set -uo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "${HERE}/../.." && pwd)"
BUILD="${HERE}/build"
TESTS_DIR="${HERE}/tests"

. "${HERE}/wine_env.sh"
mxb_wine_env
mxb_wine_no_crash_debugger   # a crash exits instead of hanging winedbg
# Save/settings tree; Z:\tmp\mxbmrp3-tests\ (in the tests) maps here. Wiped per
# run so no test inherits another's (or a prior run's) settings.ini.
SAVE_ROOT=/tmp/mxbmrp3-tests

# Per-test wall-clock cap. A healthy doctest here runs in ~1-10s; this bound exists
# only to abort a HUNG test (a deadlock, an infinite loop) instead of letting it burn
# CI minutes until the job-level timeout. 120s leaves generous headroom over the
# slowest legitimate test on a cold Wine prefix. Override for a genuinely slower run
# (or to tighten the bound locally): MXBMRP3_TEST_TIMEOUT=60 ./run_tests.sh
PER_TEST_TIMEOUT="${MXBMRP3_TEST_TIMEOUT:-120}"

command -v x86_64-w64-mingw32-g++ >/dev/null || { echo "ERROR: mingw-w64 not found"; exit 1; }
command -v wine >/dev/null || { echo "ERROR: wine not found"; exit 1; }

CXX=x86_64-w64-mingw32-g++
# ccache-wrap the compile (matching the cross-build) so the heavy doctest.h +
# nlohmann/json.hpp parse is cached by content — an unchanged test recompiles in
# milliseconds instead of ~6s, and the CI cache persists it across runs. ccache
# only caches the compile-to-object step, so we split compile (-c) from link.
CCACHE="$(command -v ccache || true)"
# doctest.h + harness headers; nlohmann/json.hpp lives under mxbmrp3/vendor.
INCS=(-I"${HERE}/harness" -I"${ROOT}/mxbmrp3/vendor")
CXXFLAGS=(-std=c++17 -O1)
# The SHIPPED spotter pack, so a test can load the real wording instead of a
# stand-in. The plugin has no built-in phrases any more — that file is where
# the spotter's words live — so a test asserting what it says has to read it.
# Z: is Wine's mapping of /, and forward slashes are fine for the CRT.
CXXFLAGS+=(-DMXB_SHIPPED_PACK_INI="\"Z:${ROOT}/mxbmrp3_data/spotters/default/spotter.ini\"")
# The repo's shipped data tree. A test that needs discovery to actually FIND
# something must stage it through the plugin's own user-override sync (copy into
# savePath\mxbmrp3\<type>\ before Startup, which syncUserAssets then mirrors
# into the discovery tree) rather than by copying files into plugins/ by hand -
# a hand-rolled copy skips the sync and produces discovery-without-registration,
# which looks exactly like a renderer bug.
CXXFLAGS+=(-DMXB_REPO_DATA_DIR="\"Z:${ROOT}/mxbmrp3_data\"")
# Static link: the tests use std::string/std::thread, whose mingw runtime DLLs
# aren't on Wine's search path. -lws2_32 for the HTTP GET.
LDFLAGS=(-static -static-libgcc -static-libstdc++)
LIBS=(-lws2_32)

echo "== Building plugin DLL (per-file 'CXX ...' progress below) =="
# Stream the build instead of swallowing it (>/dev/null): the ~118-TU mingw
# compile is the slow part of a run, and its per-file "CXX ..." lines are the main
# sign of life. Run it directly (no pipe) so nothing block-buffers the output.
"${HERE}/build.sh" || { echo "ERROR: plugin build failed"; exit 1; }

# Which tests to run (basename filter; default all).
mapfile -t ALL < <(cd "${TESTS_DIR}" && ls *.cpp 2>/dev/null | sort)
SELECTED=()
if [ "$#" -eq 0 ]; then
    SELECTED=("${ALL[@]}")
else
    for want in "$@"; do
        for t in "${ALL[@]}"; do
            [[ "${t}" == "${want}" || "${t}" == "${want}.cpp" || "${t%_test.cpp}" == "${want}" ]] && SELECTED+=("${t}")
        done
    done
fi
[ "${#SELECTED[@]}" -eq 0 ] && { echo "ERROR: no tests matched"; exit 1; }

# Initialize the Wine prefix and wait for it to settle before the first test, so
# a fresh CI prefix isn't still booting when the first `wine test.exe` runs.
wineboot -i >/dev/null 2>&1 || true
wineserver -w 2>/dev/null || true
echo "wine: $(wine --version 2>/dev/null)  prefix: ${WINEPREFIX}"
rm -rf "${SAVE_ROOT}"
# The shared discovery tree (CWD-relative plugins\mxbmrp3_data) gets the same
# per-run wipe, and for the same reason: leftovers from a prior run masked a
# sync bug for every local run while each fresh CI tree hit it (the 1.29.3
# release gate, via gauges_migration_test - see syncUserAssets).
rm -rf "${BUILD}/plugins"

# Decompress committed callback-tape fixtures so replay tests can read them at
# Z:\tmp\mxbmrp3-tests\fixtures\<name> (they're stored gzipped to keep the repo small).
if compgen -G "${TESTS_DIR}/fixtures/"'*.gz' >/dev/null 2>&1; then
    mkdir -p "${SAVE_ROOT}/fixtures"
    for gz in "${TESTS_DIR}/fixtures/"*.gz; do
        gunzip -c "${gz}" > "${SAVE_ROOT}/fixtures/$(basename "${gz%.gz}")"
    done
fi

# The cross-boundary fixtures in tests/fixtures/ are shared with the web suite
# (Playwright reads them straight from the repo), so they are plain files rather
# than gzipped tapes — copy them where the Wine-side tests can read them.
if compgen -G "${ROOT}/tests/fixtures/"'*.json' >/dev/null 2>&1; then
    mkdir -p "${SAVE_ROOT}/fixtures"
    cp "${ROOT}/tests/fixtures/"*.json "${SAVE_ROOT}/fixtures/"
fi
# The translation template and the shipped packs, for i18n_limits_test.
mkdir -p "${SAVE_ROOT}/fixtures"
cp "${ROOT}/mxbmrp3_data/languages/template.pot" "${SAVE_ROOT}/fixtures/"
for pack in de es fr it nb nl pt sv tr; do
    mkdir -p "${SAVE_ROOT}/fixtures/${pack}"
    cp "${ROOT}/mxbmrp3_data/languages/${pack}/"* "${SAVE_ROOT}/fixtures/${pack}/"
done

# Build every selected test binary BEFORE running any, JOBS at a time.
#
# Compiling was over half this gate's wall clock and ran one file at a time,
# interleaved with the runs. Only the BUILD is parallel: every test still RUNS
# alone, in the serial loop below, in the one shared Wine prefix - which is where
# this suite's flake history lives (shared prefix, :8080, the CPU-timed tests),
# so nothing about the run phase changes. Override: MXBMRP3_TEST_JOBS=1.
#
# The doctest implementation + main() are compiled ONCE (integration_main.cpp)
# and linked into each exe; integration_main.h says why.
JOBS="${MXBMRP3_TEST_JOBS:-$(nproc)}"
MAIN_OBJ="${BUILD}/integration_main.o"
echo "== Building ${#SELECTED[@]} test binaries (${JOBS} at a time) =="
mkdir -p "${BUILD}"
${CCACHE} "${CXX}" "${CXXFLAGS[@]}" "${INCS[@]}" -c "${HERE}/harness/integration_main.cpp" -o "${MAIN_OBJ}" \
    || { echo "ERROR: harness main (integration_main.cpp) failed to compile"; exit 1; }

# The SDK's sample writer (sdk/example/), a plugin of its own that
# outside_example_test loads beside the test DLL. Built as plugin authors
# would build it: one file, PiBoSo's header and ours.
"${CXX}" -std=c++17 -O1 -Wall -Wextra -Werror -shared "${LDFLAGS[@]}" \
    -I"${ROOT}/mxbmrp3/vendor/piboso" -I"${ROOT}/sdk" \
    "${ROOT}/sdk/example/outside_riders_example.cpp" -o "${BUILD}/mxbmrp3_outside_example.dlo" \
    || { echo "ERROR: the SDK sample writer (sdk/example/) failed to build"; exit 1; }

# Compile (ccache-cached) then link, so an unchanged test is a cache hit. The
# exe is deleted first, so a failed build cannot leave last run's binary behind
# for the run loop to execute; the compiler output goes to <name>.build.log,
# which the run loop prints for a failure.
build_test() {
    local name="${1%.cpp}"
    local exe="${BUILD}/${name}.exe" obj="${BUILD}/${name}.o" log="${BUILD}/${name}.build.log"
    rm -f "${exe}"
    { ${CCACHE} "${CXX}" "${CXXFLAGS[@]}" "${INCS[@]}" -c "${TESTS_DIR}/$1" -o "${obj}" \
        && "${CXX}" "${LDFLAGS[@]}" "${obj}" "${MAIN_OBJ}" -o "${exe}" "${LIBS[@]}"; } >"${log}" 2>&1 \
        || rm -f "${exe}"
}
for src in "${SELECTED[@]}"; do
    while [ "$(jobs -rp | wc -l)" -ge "${JOBS}" ]; do wait -n; done
    build_test "${src}" &
done
wait

rc=0
total=${#SELECTED[@]}
i=0
for src in "${SELECTED[@]}"; do
    i=$((i + 1))
    name="${src%.cpp}"
    exe="${BUILD}/${name}.exe"
    echo
    echo "== [${i}/${total}] ${name} (cap ${PER_TEST_TIMEOUT}s) =="
    if [ ! -f "${exe}" ]; then
        cat "${BUILD}/${name}.build.log"
        echo "FAIL: ${name} failed to compile"; rc=1; continue
    fi
    # Clean, pre-created save dir for this test (Z:\tmp\mxbmrp3-tests\<short>\).
    mkdir -p "${SAVE_ROOT}/${name%_test}"
    # Free :8080 from any lingering process (the server disables SO_REUSEADDR).
    wineserver -k 2>/dev/null || true
    started=${SECONDS}
    # Cross-check the exit code against a SENTINEL FILE the harness writes
    # (integration_main.h, after ctx.run()): Wine has been observed to lose the
    # child's exit code (a doctest FAILURE run returned ec=0), and stdout capture
    # has been observed to MISS output a passing run printed (fresh-prefix console
    # redirection race — the first shape of this check grepped the tee'd stdout
    # for the SUCCESS banner and false-failed on exactly that). Ordinary file I/O
    # suffers neither failure mode. Delete the sentinel first so a crashed/killed
    # run can't inherit a stale PASS.
    rm -f "${BUILD}/wine_test_status.txt"
    ( cd "${BUILD}" && timeout "${PER_TEST_TIMEOUT}" wine "${name}.exe" mxbmrp3_test.dlo 2>"/tmp/${name}.trace.txt" | tee "/tmp/${name}.out.txt" )
    ec=$?
    elapsed=$((SECONDS - started))
    # Kill, not wait (-w): the test exe has exited, so all that is left is
    # Wine's own services, which idle ~2s before the server exits on its own.
    # Waiting for that was ~2s per test (~4 min of the full suite) and bought
    # nothing - the next test starts with the same `wineserver -k` regardless.
    wineserver -k 2>/dev/null || true
    if [ ${ec} -eq 124 ]; then
        # `timeout` kills with 124 — a hang, not a normal assertion failure. Call it out
        # explicitly (and how to lift the cap) so it reads as "aborted", not "slow test".
        echo "FAIL: ${name} TIMED OUT after ${PER_TEST_TIMEOUT}s (aborted; raise MXBMRP3_TEST_TIMEOUT to allow longer)"
        echo "--- ${name} stderr (tail) ---"; tail -30 "/tmp/${name}.trace.txt" 2>/dev/null; echo "---"
        rc=1
    elif [ ${ec} -ne 0 ]; then
        echo "FAIL: ${name} exited ${ec} (after ${elapsed}s)"
        # Always surface the driver/wine stderr on failure so CI shows *why*
        # (a missing doctest banner above means wine never started the exe).
        echo "--- ${name} stderr (tail) ---"; tail -30 "/tmp/${name}.trace.txt" 2>/dev/null; echo "---"
        rc=1
    elif ! grep -q "^PASS" "${BUILD}/wine_test_status.txt" 2>/dev/null; then
        # Exit code 0 but the sentinel says otherwise: either Wine dropped the
        # exit code on a failing run (sentinel says FAIL — observed in practice)
        # or the binary died before writing it (no file). Never count as a pass.
        echo "FAIL: ${name} exited 0 but the harness sentinel is $(cat "${BUILD}/wine_test_status.txt" 2>/dev/null || echo missing) (exit code lost under Wine?)"
        echo "--- ${name} stderr (tail) ---"; tail -30 "/tmp/${name}.trace.txt" 2>/dev/null; echo "---"
        rc=1
    else
        echo "-- ${name} passed (${elapsed}s)"
    fi
done

echo
[ ${rc} -eq 0 ] && echo "== ALL INTEGRATION TESTS PASS ==" || echo "== INTEGRATION TESTS FAILED =="
exit ${rc}
