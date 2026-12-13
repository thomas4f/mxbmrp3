#!/usr/bin/env bash
# ============================================================================
# tests/integration/run_game_smoke.sh
# GP Bikes + Kart Racing Pro smoke run. Builds each game's test DLL
# (mxbmrp3_test_gpb / mxbmrp3_test_krp, CMake targets kept out of `all`) and
# game_smoke.cpp against that game's own API header, then runs one short
# practice session per game under Wine. game_smoke.cpp's header says what it
# asserts and why the MX Bikes suite can't stand in for it.
#
# Requires: mingw-w64 (posix), wine64.
#   ./tests/integration/run_game_smoke.sh          # both games
#   ./tests/integration/run_game_smoke.sh krp      # one
# ============================================================================
set -uo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "${HERE}/../.." && pwd)"
BUILD="${HERE}/build"
CROSS="${ROOT}/build/cross"

. "${HERE}/wine_env.sh"
mxb_wine_env
mxb_wine_no_crash_debugger   # a crash exits instead of hanging winedbg
SAVE=/tmp/mxbsmoke           # game_smoke.cpp's hardcoded Z:\tmp\mxbsmoke\
# Wall-clock cap per game. Override: MXBMRP3_SMOKE_TIMEOUT=300 ./run_game_smoke.sh
SMOKE_TIMEOUT="${MXBMRP3_SMOKE_TIMEOUT:-120}"

command -v wine >/dev/null || { echo "ERROR: wine not found"; exit 1; }

GAMES=("${@:-gpb krp}")
# shellcheck disable=SC2206  # split the default "gpb krp" on purpose
GAMES=(${GAMES[*]})

# The game twins live in build.sh's tree (build/cross), configured the same way
# on first use; only their own targets are built, so the MX Bikes DLL the other
# gates load is never relinked here.
if [ ! -f "${CROSS}/CMakeCache.txt" ]; then
    ( cd "${ROOT}" && cmake --preset cross >/dev/null ) \
        || { echo "ERROR: cross-build configure failed"; exit 1; }
fi
[ -d "${WINEPREFIX}" ] || wineboot -i >/dev/null 2>&1

rc=0
for g in "${GAMES[@]}"; do
    case "$g" in
        gpb) def=SMOKE_GPB ;;
        krp) def=SMOKE_KRP ;;
        *) echo "ERROR: unknown game '$g' (gpb|krp)"; exit 1 ;;
    esac
    echo "== ${g}: building mxbmrp3_test_${g}.dlo + game_smoke_${g}.exe =="
    cmake --build "${CROSS}" --target "mxbmrp3_test_${g}" -j"$(nproc)" >/dev/null \
        || { echo "FAIL: ${g} plugin build failed"; rc=1; continue; }
    x86_64-w64-mingw32-g++ -std=c++17 -O1 -Wall -Wextra -Werror -D"${def}" \
        "${HERE}/game_smoke.cpp" -o "${BUILD}/game_smoke_${g}.exe" -static \
        || { echo "FAIL: ${g} smoke host build failed"; rc=1; continue; }

    echo "== ${g}: one practice session under Wine =="
    rm -rf "${SAVE}"; mkdir -p "${SAVE}"
    ( cd "${BUILD}" && timeout "${SMOKE_TIMEOUT}" wine "game_smoke_${g}.exe" "mxbmrp3_test_${g}.dlo" 2>/dev/null )
    r=$?
    wineserver -w
    if [ $r -eq 124 ]; then echo "FAIL: ${g} timed out after ${SMOKE_TIMEOUT}s"; rc=1
    elif [ $r -ne 0 ]; then echo "FAIL: ${g} exited ${r}"; rc=1
    fi
done
[ $rc -eq 0 ] && echo "PASS: game smoke (${GAMES[*]})"
exit $rc
