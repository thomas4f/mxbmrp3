#!/usr/bin/env bash
# ============================================================================
# tests/asan/run.sh
# Build and run the native AddressSanitizer + UBSan memory-safety harness for the
# plugin's portable buffer/index surface. Needs only a native C++17 compiler with
# libasan (default g++/clang on Linux) — no game, no Windows, no Wine. Runs fast,
# so the CI job is cheap enough to gate every run.
#
#   ./tests/asan/run.sh
#   CXX=clang++ ./tests/asan/run.sh        # clang's ASan works too
#   ./tests/asan/run.sh --libfuzzer [SEC]  # coverage-guided: the same cases plus the
#                                          # INI parsers under clang's libFuzzer, SEC s
#                                          # per target (default 60)
#
# --libfuzzer builds two LLVMFuzzerTestOneInput targets: this harness (instead
# of its main(), see the file's header) and settings_ini_fuzz.cpp. It needs
# clang++ with libFuzzer's runtime (./tools/install_deps.sh fuzz). A finding
# stops the run, prints the input (also saved under tests/asan/build/ as
# <target>-crash-...), and fails; rerun that file with
#   tests/asan/build/<target>_libfuzzer <file>
#
# Coverage boundary: this exercises the code that compiles natively (RaceEntryData
# fixed buffers, the leader-timing index clamp, the crash-site container types).
# The full live-callback path under ASan is the MSVC build — see README.md.
# ============================================================================
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "${HERE}/../.." && pwd)"
OUT="${HERE}/build"
mkdir -p "${OUT}"

MODE=deterministic
FUZZ_SECONDS=60
if [ "${1:-}" = "--libfuzzer" ]; then
    MODE=libfuzzer
    FUZZ_SECONDS="${2:-60}"
    CXX=clang++
fi
CXX="${CXX:-g++}"

# -include msvc_compat.h : strncpy_s/_TRUNCATE the portable headers need.
# -D'__declspec(x)='     : neutralize the game API header's dllexport annotation.
# -fno-sanitize-recover  : turn any finding into a hard, CI-failing abort.
# No -Wall/-Wextra: this is a sanitizer runtime gate, not a warning gate (the
# cross-build/cppcheck jobs own that), and the production headers carry a few
# pre-existing -Wreorder/-Wclass-memaccess notes that would only add noise here.
#
# -fno-sanitize=float-cast-overflow: the harness DELIBERATELY feeds NaN/Inf/FLT_MAX
# into the production formula `(int)(trackPos * 100.0f)` to prove the CLAMP bounds
# the array write. That float->int cast is itself UB, and clang's -fsanitize=undefined
# bundles float-cast-overflow (gcc's does not), so without this the documented
# CXX=clang++ path would abort on the intentional cast before the clamp is even
# tested — a false alarm on the exact behavior we're verifying is safe. ASan's
# out-of-bounds detection (the real check) is unaffected.
FLAGS=(-std=c++17 -O1 -g
       -fsanitize=address,undefined -fno-sanitize-recover=all
       -fno-sanitize=float-cast-overflow
       -fno-omit-frame-pointer
       -include "${HERE}/msvc_compat.h"
       "-D__declspec(x)="
       "-I${ROOT}/mxbmrp3"
       "-I${ROOT}/tests/integration/harness")

if [ "${MODE}" = libfuzzer ]; then
    command -v clang++ >/dev/null || { echo "SKIP: clang++ not installed (./tools/install_deps.sh fuzz)"; exit 3; }
    # clang ships without libFuzzer's runtime (libclang-rt-dev), and a link
    # error would turn a missing tool into a red gate: probe with an empty
    # target and SKIP like any other missing tool.
    if ! printf 'extern "C" int LLVMFuzzerTestOneInput(const unsigned char*, unsigned long) { return 0; }\n' \
            | clang++ -x c++ - -fsanitize=fuzzer -o "${OUT}/libfuzzer_probe" >/dev/null 2>&1; then
        echo "SKIP: libFuzzer runtime missing (./tools/install_deps.sh fuzz)"
        exit 3
    fi
    # Two targets, SEC seconds EACH:
    #   memory_safety  - the harness above, its LLVMFuzzerTestOneInput.
    #   settings_ini   - the INI parsers (settings_ini_fuzz.cpp's header). It
    #                    includes settings_serde.h, so it builds the way the unit
    #                    suite does: the Win32 type shims, a game picked, the
    #                    Logger stub linked.
    UNIT_FLAGS=(-DGAME_MXBIKES -DMXBMRP3_ALLOW_NO_ANALYTICS "-I${ROOT}/tests/unit/shim")
    build_target() {  # <name> <extra args...>
        local name="$1"; shift
        echo "Compiling the ${name} libFuzzer target (clang++) ..."
        if ! clang++ "${FLAGS[@]}" -fsanitize=fuzzer -DMXB_LIBFUZZER "$@" \
                -o "${OUT}/${name}_libfuzzer"; then
            echo "ERROR: build failed - if the linker can't find libclang_rt.fuzzer," >&2
            echo "       install libFuzzer's runtime: ./tools/install_deps.sh fuzz" >&2
            exit 1
        fi
    }
    build_target memory_safety "${HERE}/memory_safety_fuzz.cpp"
    build_target settings_ini "${UNIT_FLAGS[@]}" "${HERE}/settings_ini_fuzz.cpp" \
        "${ROOT}/tests/unit/shim/logger_stub.cpp"

    CORPUS="$(mktemp -d)"
    trap 'rm -rf "${CORPUS}"' EXIT
    for name in memory_safety settings_ini; do
        echo "Fuzzing ${name} for ${FUZZ_SECONDS}s under ASan+UBSan ..."
        # The corpus is scratch: every run starts from nothing and has the whole
        # budget to grow its own, so no committed seed files go stale. -timeout:
        # one input taking 10 s is a hang worth failing on. -dict: the values
        # that sit on each target's edges (<name>.dict says why), which random
        # bytes almost never hit inside a minute.
        mkdir -p "${CORPUS}/${name}"
        ASAN_OPTIONS="halt_on_error=1:abort_on_error=1:detect_leaks=1" \
        UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1" \
            "${OUT}/${name}_libfuzzer" "${CORPUS}/${name}" \
                -max_total_time="${FUZZ_SECONDS}" -timeout=10 -rss_limit_mb=2048 \
                -dict="${HERE}/${name}.dict" \
                -artifact_prefix="${OUT}/${name}-" -print_final_stats=1
    done
    echo "LIBFUZZER RUN PASSED (2 targets, ${FUZZ_SECONDS}s each, no finding)"
    exit 0
fi

echo "Compiling ASan memory-safety harness (${CXX}) ..."
"${CXX}" "${FLAGS[@]}" "${HERE}/memory_safety_fuzz.cpp" -o "${OUT}/memory_safety_fuzz"

echo "Running under ASan+UBSan ..."
# halt_on_error=1: stop at the first violation. abort_on_error=1: non-zero exit
# so CI fails. detect_leaks stays on (default) — the harness frees what it news.
ASAN_OPTIONS="halt_on_error=1:abort_on_error=1:detect_leaks=1" \
UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1" \
    "${OUT}/memory_safety_fuzz"
