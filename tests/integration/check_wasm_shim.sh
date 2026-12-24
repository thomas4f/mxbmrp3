#!/usr/bin/env bash
# ============================================================================
# tests/integration/check_wasm_shim.sh
# The browser build's Windows stand-ins (wasm/shim) cover every Windows call
# the plugin makes. Each plugin source that includes a Windows header is parsed
# by the host clang++ against wasm/shim, with the wasm build's defines and its
# forced wasm/prelude.h, so a call the shim lacks fails here in seconds.
#
# WHY A SECOND CHECK: the `wasm` gate builds the real page, but it needs
# Emscripten (~1 GB) and is slow, so it SKIPS wherever that is not installed:
# in a session and per private PR. #1097 broke the browser build that way
# (GlobalSize, GetDriveTypeA) and nothing failed until a preview was built.
# Evaluated: a full Emscripten compile (minutes, needs the SDK) and a grep for
# Win32 names (no list of them stays right); a parse with the compiler already
# on every machine that runs the fast gates is the standard tool for "does this
# compile against these headers".
#
# Not covered: the rest of the wasm build's link, and code only Emscripten's own
# headers accept. discord_manager.cpp is skipped: it casts std::thread's native
# handle, a pointer under Emscripten and an integer under the host's glibc.
#
# Exit 3 (SKIPPED) without clang++ or python3.
# ============================================================================
set -uo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../.."

command -v clang++ >/dev/null 2>&1 || { echo "SKIP: clang++ not installed"; exit 3; }
command -v python3 >/dev/null 2>&1 || { echo "SKIP: python3 not installed"; exit 3; }

FLAGS=(-std=c++17 -fsyntax-only -w
       -DGAME_MXBIKES -DNOMINMAX -DWIN32_LEAN_AND_MEAN -DNDEBUG
       -DMXBMRP3_TEST_BUILD -DMXBMRP3_ALLOW_NO_ANALYTICS "-DMXB_REPO_DATA_DIR=\"/plugins/mxbmrp3_data\""
       -Imxbmrp3 -Iwasm/shim -include wasm/prelude.h)

# Every .cpp that reaches a Windows header, directly or through plugin headers:
# the headers that include one, closed over each other, then every source that
# includes any of them. Matched by file name, so a header's spelling in an
# #include ("../core/x.h", "x.h") does not matter.
mapfile -t FILES < <(python3 - <<'PY'
import os, re
WIN = re.compile(r'#\s*include\s*<(windows|winhttp|shlobj|shellapi|mmsystem|xinput|commdlg|sapi|wincrypt|psapi|dbghelp|winsock2|ws2tcpip|shlwapi|objbase|commctrl|dwmapi|d3d11|dxgi)[^>]*>')
INC = re.compile(r'#\s*include\s*"([^"]+)"')
SKIP = ('crash_handler.cpp', 'discord_manager.cpp')
text = {}
for root, dirs, files in os.walk('mxbmrp3'):
    if '/vendor' in root or root.endswith('vendor'):
        continue
    for f in files:
        if f.endswith(('.h', '.hpp', '.inc', '.cpp')):
            path = os.path.join(root, f)
            with open(path, encoding='utf-8', errors='replace') as fh:
                text[path] = fh.read()
def includes(src):
    return {os.path.basename(m) for m in INC.findall(src)}
reach = {os.path.basename(p) for p, t in text.items() if not p.endswith('.cpp') and WIN.search(t)}
grew = True
while grew:
    grew = False
    for p, t in text.items():
        b = os.path.basename(p)
        if not p.endswith('.cpp') and b not in reach and includes(t) & reach:
            reach.add(b)
            grew = True
for p in sorted(text):
    if p.endswith('.cpp') and not p.endswith(SKIP) and (WIN.search(text[p]) or includes(text[p]) & reach):
        print(p)
PY
)
[ "${#FILES[@]}" -gt 0 ] || { echo "check_wasm_shim: FAIL: found no sources to parse"; exit 1; }

LOG="$(mktemp)"
trap 'rm -f "${LOG}"' EXIT
printf '%s\n' "${FILES[@]}" | xargs -P "$(nproc)" -I{} sh -c 'clang++ "$@" {} 2>&1 || echo "FAILED {}"' _ "${FLAGS[@]}" > "${LOG}"

if grep -q '^FAILED ' "${LOG}"; then
    grep -E 'error:|^FAILED ' "${LOG}" | head -40
    echo "check_wasm_shim: FAIL: a Windows call above has no stand-in in wasm/shim (add an inert one there)"
    exit 1
fi
echo "check_wasm_shim: OK (${#FILES[@]} sources parse against wasm/shim)"
