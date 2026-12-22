#!/usr/bin/env bash
# ============================================================================
# wasm/smoke.sh - build the browser build and run its smoke test (the `wasm`
# CTest gate). What it checks is in wasm/smoke.mjs's header.
#
#   ./wasm/smoke.sh       # activates emsdk from EMSDK, /opt/emsdk or ~/emsdk
#
# The point of the gate is the one thing the browser build costs: a plugin
# change can break it (a new Win32 call the shim lacks) without touching any
# file here. Run it before pushing a change that adds Windows API use.
# Exits 3 (SKIPPED) without Emscripten (wasm/emsdk.sh).
# Output: build/wasm/site/, the page (open index.html over http, not file://).
# MXBMRP3_WASM_TAPES is always passed, empty when unset, so a cached value from
# an earlier private configure never puts real tapes on this page.
# ============================================================================
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${ROOT}"
source wasm/emsdk.sh
cmake --preset wasm "-DMXBMRP3_WASM_TAPES=${MXBMRP3_WASM_TAPES:-}" >/dev/null
cmake --build --preset wasm -j"$(nproc)"
node wasm/smoke.mjs build/wasm/site
# The screenshot tool (shoot.mjs) on the same build: it writes a picture.
rm -f build/wasm/shoot-check.png
node wasm/shoot.mjs --site build/wasm/site --out build/wasm/shoot-check.png --open-settings General --at 5 2>/dev/null
[ -s build/wasm/shoot-check.png ] || { echo "FAIL: shoot.mjs wrote no picture"; exit 1; }
# The page itself in a real browser (wasm/page.mjs). Without Playwright it
# says so and the gate stands on the checks above.
rc=0; node wasm/page.mjs build/wasm/site || rc=$?
[ "${rc}" -eq 0 ] || [ "${rc}" -eq 3 ] || exit "${rc}"
