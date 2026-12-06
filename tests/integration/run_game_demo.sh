#!/usr/bin/env bash
# ============================================================================
# tests/integration/run_game_demo.sh — load the cross-built plugin into the REAL
# game (the free MX Bikes demo) under Wine, ride onto a track, and check that the
# plugin went through a whole session start without an error or a crash.
#
# WHY THIS EXISTS. Every other Wine gate loads the DLL into our own harness
# (PluginHost, the fuzzers, the perf drivers), which calls the exports the way
# mxb_api.h says the game does. That proves the plugin against our READING of
# the API. This gate proves it against the game itself: the real callback order
# and timing, the real Draw loop, the game's own renderer drawing our quads, and
# the real Startup/EventInit/RunInit/RunStart sequence on a real track. It is
# also the only gate that sees the game's renderer at all, so its screenshot is
# the one headless look at what players get with Direct GL off.
#
# OPT-IN, and never in CI. It needs a copy of the game, which the repo must not
# carry (the demo's licence allows a personal copy and a backup, not
# redistribution), so you point it at one you installed yourself:
#
#   MXBMRP3_GAME_DEMO=<dir> ctest --test-dir build/tests -R game-demo
#   MXBMRP3_GAME_DEMO=<dir> ./tests/integration/run_game_demo.sh
#
# <dir> is either an installed game folder (the one holding mxbikes.exe) or a
# folder of `*.tar.part*` pieces of one (`cat part* | tar -xf -` restores it;
# split because some file stores refuse single files over ~500 MB). Pieces are
# unpacked once into MXBMRP3_GAME_DEMO_CACHE and reused.
#
# THE GAME FILES ARE NEVER CHANGED. Each run stages a fresh copy (the .pkz
# archives symlinked, the rest copied), drops the plugin into its plugins\, and
# runs it in its own fresh Wine prefix, so every run starts from a first-launch
# profile. Two things learned the hard way, so nobody retries them:
#   - The game cannot be TRIMMED to save space. It checks tracks.pkz and
#     bikes.pkz byte for byte: removing one bike makes it exit at launch, and
#     removing tracks - or merely changing tracks.pkz's zip comment - crashes it
#     when the Testing screen opens. Loose folders in place of the archives
#     crash the same way. Keep the install whole (~2.3 GB for beta21g).
#   - The installer is 32-bit and needs wine32:i386, which breaks the shared
#     integration prefix while installed. Install once, elsewhere, and keep the
#     folder; the game itself is 64-bit and needs only this gate's 64-bit Wine.
#
# HOW IT DRIVES THE GAME. Mouse clicks through xdotool on a private Xvfb at
# 1280x1024 (the coordinates below are for that size; the game runs fullscreen
# at the desktop resolution). Keyboard input does not reach the game this way,
# so the route is clicks only: Login (nickname + Demo) > Testing > Start > To
# Track. A fresh profile defaults to MXB Club and the 350, both free in the demo.
# Every step is retried until its RESULT shows, never timed blind: a screen is
# recognised by a few probe pixels, and the session steps by the plugin's own
# log banners (=== Event Init ===, === Run Start ===). If a game update moves a
# button, the failure names the step and leaves fail.png showing the screen.
#
# Output (build/game-demo/): ontrack.png, the plugin log, and fail.png on failure.
#
# Considered and not used: AutoHotkey/pywinauto inside Wine (another runtime to
# install for four clicks), and image templates of the menus (game art in the
# repo). xdotool + probe pixels is the smallest thing that does the job.
# ============================================================================
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "${HERE}/../.." && pwd)"
OUT="${ROOT}/build/game-demo"
WORK="${MXBMRP3_GAME_DEMO_WORK:-/tmp/mxbmrp3-game-demo}"
CACHE="${MXBMRP3_GAME_DEMO_CACHE:-${WORK}/source}"
DISP=":${MXBMRP3_GAME_DEMO_DISPLAY:-97}"

SRC="${MXBMRP3_GAME_DEMO:-}"
if [ -z "${SRC}" ]; then
    echo "ERROR: set MXBMRP3_GAME_DEMO to an installed MX Bikes demo folder (or a folder of its .tar.part* pieces)" >&2
    exit 1
fi
for tool in wine xdotool Xvfb import x86_64-w64-mingw32-g++; do
    command -v "${tool}" >/dev/null 2>&1 || { echo "ERROR: ${tool} not found (./tools/install_deps.sh build mingw wine screenshot gamedemo)" >&2; exit 1; }
done

# --- find the game ----------------------------------------------------------
find_game() { find "$1" -maxdepth 3 -iname mxbikes.exe -printf '%h\n' 2>/dev/null | head -n 1; }
GAME_SRC=""
if [ -f "${SRC}/mxbikes.exe" ]; then
    GAME_SRC="${SRC}"
elif compgen -G "${SRC}/*.tar.part*" >/dev/null; then
    if [ ! -f "${CACHE}/.complete" ]; then
        echo "==> unpacking the game pieces into ${CACHE} (once)"
        rm -rf "${CACHE}"
        mkdir -p "${CACHE}"
        cat "${SRC}"/*.tar.part* | tar -xf - -C "${CACHE}"
        touch "${CACHE}/.complete"
    fi
    GAME_SRC="$(find_game "${CACHE}")"
fi
if [ -z "${GAME_SRC}" ] || [ ! -f "${GAME_SRC}/mxbikes.exe" ]; then
    echo "ERROR: no mxbikes.exe under ${SRC}" >&2
    exit 1
fi

# --- build the plugin, stage a throwaway copy of the game -------------------
"${HERE}/build.sh" >/dev/null
DLO="${HERE}/build/mxbmrp3_test.dlo"

GAME="${WORK}/run/MX Bikes"
rm -rf "${WORK}/run"
mkdir -p "${GAME}" "${OUT}"
rm -f "${OUT}"/*.png "${OUT}"/*.txt
for entry in "${GAME_SRC}"/*; do
    case "${entry}" in
        *.pkz) ln -s "${entry}" "${GAME}/" ;;   # 2+ GB, only ever read
        *)     cp -a "${entry}" "${GAME}/" ;;
    esac
done
mkdir -p "${GAME}/plugins"
rm -rf "${GAME}/plugins/mxbmrp3"*
cp "${DLO}" "${GAME}/plugins/mxbmrp3.dlo"
cp -r "${ROOT}/mxbmrp3_data" "${GAME}/plugins/"

# --- display + prefix -------------------------------------------------------
# A private Xvfb, not a shared :99: the click coordinates are only right at
# 1280x1024, and another gate's display may be another size or already busy.
XVFB_PID=""
cleanup() {
    wineserver -k >/dev/null 2>&1 || true
    [ -n "${XVFB_PID}" ] && kill "${XVFB_PID}" >/dev/null 2>&1 || true
}
trap cleanup EXIT
# Clear a STALE lock only: if the display's owner is still alive it belongs to
# someone else, and deleting its socket would break that server.
LOCK="/tmp/.X${DISP#:}-lock"
if [ -f "${LOCK}" ]; then
    if kill -0 "$(tr -dc '0-9' <"${LOCK}")" 2>/dev/null; then
        echo "ERROR: display ${DISP} is in use; pick another with MXBMRP3_GAME_DEMO_DISPLAY" >&2
        exit 1
    fi
    rm -f "/tmp/.X11-unix/X${DISP#:}" "${LOCK}"
fi
Xvfb "${DISP}" -screen 0 1280x1024x24 >/dev/null 2>&1 &
XVFB_PID=$!
export DISPLAY="${DISP}"
sleep 2

. "${HERE}/wine_env.sh"
mxb_wine_env game-demo
# wineserver aborts at start without it in a fresh container (exit 134).
mkdir -p "/run/user/$(id -u)" 2>/dev/null && chmod 700 "/run/user/$(id -u)" 2>/dev/null || true
wineserver -k >/dev/null 2>&1 || true
rm -rf "${WINEPREFIX}"
wineboot -i >/dev/null 2>&1
mxb_wine_no_crash_debugger   # a game crash then EXITS, which the checks below see

# --- helpers ----------------------------------------------------------------
LOG=""
log_path() { compgen -G "${WINEPREFIX}/drive_c/users/*/Documents/PiBoSo/MX Bikes/mxbmrp3/mxbmrp3_log.txt" | head -n 1 || true; }
log_has() { LOG="$(log_path)"; [ -n "${LOG}" ] && grep -qF -- "$1" "${LOG}"; }
alive() { pgrep -f 'mxbikes\.exe' >/dev/null; }
click() {
    xdotool mousemove "$1" "$2"; sleep 0.3
    # down/up apart: the game misses xdotool's instant `click`.
    xdotool mousedown 1; sleep 0.2; xdotool mouseup 1
}
# "r g b" of one screen pixel. Parsed from the "(r,g,b)" column: the last
# column is a colour NAME when one fits ("black"), not always srgb(...).
pix() { import -window root -crop "1x1+$1+$2" -depth 8 txt:- 2>/dev/null | sed -n 's/^0,0: *(\([0-9]*\),\([0-9]*\),\([0-9]*\).*/\1 \2 \3/p'; }
# near R G B at X Y, within 20 per channel
near() {
    local r g b
    read -r r g b <<<"$(pix "$1" "$2")"
    [ -n "${r}" ] && [ $(( (r-$3)*(r-$3) < 400 && (g-$4)*(g-$4) < 400 && (b-$5)*(b-$5) < 400 )) -eq 1 ]
}
# Probe pixels, sampled on beta21g at 1280x1024:
on_login()   { near 640 436 230 230 230 && near 30 860 0 0 0; }       # empty nickname box, black margin
on_testing() { near 1000 600 184 173 164 && near 100 300 186 176 168; } # Testing Setup's two beige panels
fail() {
    echo "FAIL: $*" >&2
    import -window root "${OUT}/fail.png" 2>/dev/null || true
    LOG="$(log_path)"
    if [ -n "${LOG}" ]; then
        cp "${LOG}" "${OUT}/mxbmrp3_log.txt"
        echo "--- last plugin log lines:" >&2
        tail -n 15 "${LOG}" >&2
    fi
    alive || echo "(the game is no longer running)" >&2
    echo "screen at failure: ${OUT}/fail.png" >&2
    exit 1
}
# wait_for SECONDS DESCRIPTION CONDITION... [-- ACTION... to repeat every 8 s]
wait_for() {
    local secs="$1" what="$2"; shift 2
    local cond=() act=()
    while [ $# -gt 0 ] && [ "$1" != "--" ]; do cond+=("$1"); shift; done
    [ $# -gt 0 ] && { shift; act=("$@"); }
    local t=0
    until "${cond[@]}"; do
        alive || fail "the game exited while waiting for: ${what}"
        [ "${t}" -ge "${secs}" ] && fail "timed out after ${secs}s waiting for: ${what}"
        if [ "${#act[@]}" -gt 0 ] && [ $((t % 8)) -eq 0 ]; then "${act[@]}"; fi
        sleep 2; t=$((t + 2))
    done
    echo "    ok: ${what} (${t}s)"
}
login() { click 640 436; sleep 0.5; xdotool type --delay 60 Tester; sleep 0.5; click 639 611; sleep 4; }
not_on_login() { ! on_login; }

# --- ride -------------------------------------------------------------------
echo "==> starting the game (${GAME_SRC})"
( cd "${GAME}" && exec wine mxbikes.exe >"${WORK}/wine.log" 2>&1 ) &
sleep 5
alive || fail "the game did not start (see ${WORK}/wine.log)"

wait_for 120 "plugin loaded (=== Draw Init ===)" log_has "=== Draw Init ==="
wait_for 90  "login screen" on_login
wait_for 40  "logged in as Demo" not_on_login -- login
wait_for 60  "Testing Setup screen" on_testing -- click 205 367
wait_for 180 "event started (=== Event Init ===)" log_has "=== Event Init ===" -- click 1250 859
wait_for 180 "on track (=== Run Start ===)" log_has "=== Run Start ===" -- click 1235 859
wait_for 60  "first frame drawn on track" log_has "Environment at the first frame"
sleep 8   # let the HUD settle before the picture
alive || fail "the game exited after reaching the track"
import -window root "${OUT}/ontrack.png"

# --- verdict ----------------------------------------------------------------
LOG="$(log_path)"
cp "${LOG}" "${OUT}/mxbmrp3_log.txt"
DATA_DIR="$(dirname "${LOG}")"
errors="$(grep -c '\[ERROR' "${LOG}" || true)"
warnings="$(grep -c '\[WARN' "${LOG}" || true)"
if [ "${warnings}" -gt 0 ]; then
    echo "--- ${warnings} warning(s) in the plugin log (reported, not failed):"
    grep '\[WARN' "${LOG}" | head -n 20
fi
if [ "${errors}" -gt 0 ]; then
    grep '\[ERROR' "${LOG}" | head -n 20 >&2
    fail "${errors} error line(s) in the plugin log"
fi
if [ -e "${DATA_DIR}/pending_crash.json" ] || compgen -G "${DATA_DIR}/crashes/*" >/dev/null; then
    fail "the plugin recorded a crash in ${DATA_DIR}"
fi
echo "PASS: real game reached the track with the plugin loaded; picture: ${OUT}/ontrack.png"
