#!/usr/bin/env bash
# ============================================================================
# wasm/preview.sh - the browser build's page for any branch, PR or commit, so a
# change can be tried from a phone before it merges.
#
#   ./wasm/preview.sh <git ref> [out dir]   # e.g. origin/claude/foo, FETCH_HEAD
#
# Builds the ref in one kept worktree (build/wasm-preview/src, detached), so
# the next preview rebuilds only what differs: the first is a full build
# (~6 min on 4 cores), later ones about a minute. The page is copied to the
# out dir (default build/wasm-preview/site): static files, served over http.
# Fetch the ref first; the worktree is reset to it, so never edit inside it.
# Real tapes for the page's Race list: MXBMRP3_WASM_TAPES (wasm/CMakeLists.txt),
# for private pages only. Always passed, empty when unset, because the build
# dir is shared: a cached value would put the last private build's tapes on a
# page meant to show the demo race alone.
# ============================================================================
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${ROOT}"
REF="${1:?usage: wasm/preview.sh <git ref> [out dir]}"
OUT="$(realpath -m "${2:-build/wasm-preview/site}")"
source wasm/emsdk.sh
WT="${ROOT}/build/wasm-preview/src"
SHA="$(git rev-parse --verify "${REF}^{commit}")"
if [ -d "${WT}" ]; then
    git -C "${WT}" checkout --quiet --detach --force "${SHA}"
else
    git worktree add --quiet --detach "${WT}" "${SHA}"
fi
cmake -S "${WT}" --preset wasm "-DMXBMRP3_WASM_TAPES=${MXBMRP3_WASM_TAPES:-}" >/dev/null
cmake --build "${WT}/build/wasm" -j"$(nproc)"
rm -rf "${OUT}"
mkdir -p "${OUT}"
cp -r "${WT}/build/wasm/site/." "${OUT}/"
echo "preview of ${REF} ($(git rev-parse --short "${SHA}")): ${OUT}"
