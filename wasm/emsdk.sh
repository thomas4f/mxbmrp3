# ============================================================================
# wasm/emsdk.sh - sourced by the browser build's scripts (smoke.sh, preview.sh):
# activates Emscripten from EMSDK, /opt/emsdk or ~/emsdk, or exits 3 (SKIPPED)
# without it. tools/install_deps.sh emsdk installs the pinned one.
# ============================================================================
if [ -z "${EMSDK:-}" ]; then
    for d in /opt/emsdk "${HOME}/emsdk"; do
        [ -f "${d}/emsdk_env.sh" ] && { source "${d}/emsdk_env.sh" >/dev/null 2>&1; break; }
    done
fi
if ! command -v emcc >/dev/null 2>&1 || [ -z "${EMSDK:-}" ]; then
    echo "SKIP: Emscripten not found (tools/install_deps.sh emsdk, or source \$EMSDK/emsdk_env.sh)"
    exit 3
fi
