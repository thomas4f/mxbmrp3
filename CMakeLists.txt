# ============================================================================
# CMakeLists.txt — test registration ONLY. This builds nothing.
#
# WHAT THIS IS FOR. Two jobs, added in that order:
#   1. Register the gate scripts with CTest, so the project has a STANDARD test
#      runner instead of a hand-written one (the post-mortem below).
#   2. Pull in mxbmrp3/CMakeLists.txt — THE definition of the plugin, shared by
#      the MSVC shipping build and the mingw cross-build. It replaced
#      mxbmrp3.vcxproj's explicit list and tests/integration/Makefile's glob,
#      which described the same sources and could not be compared.
# A native Linux configure only does (1): the plugin is Windows-only and gated
# behind if(WIN32), so this file still builds nothing here.
#
# WHY IT REPLACED A BESPOKE RUNNER. tests/run_all.sh grew its own stage table,
# tool-presence checks, skip semantics, summary and exit-code policy — and then
# needed its own lint to verify that the skip semantics worked, which in turn
# needed a self-test. Five commits of machinery to reimplement, imperfectly,
# what CTest already does:
#
#   hand-rolled                       CTest equivalent
#   ----------------------------------------------------------------------
#   SKIP_RC=3 + a `SKIP:` line        SKIP_RETURN_CODE (same convention)
#   `tools` column + command -v       SKIP_RETURN_CODE + mxb_gate's TOOLS arg
#   `--fast` flag                     ctest -L fast   (labels)
#   `--keep-going`                    ctest's default; --stop-on-failure opts out
#   per-stage PASS/FAIL/SKIP lines    ctest's own progress + summary
#   inline log tail on failure        ctest --output-on-failure
#   (nothing — it ran serially)       ctest -j N
#
# The exit-3 convention SURVIVED the migration because it was never the bespoke
# part: SKIP_RETURN_CODE is exactly this idea, standardised. Only the runner
# around it was homemade.
#
# Two more hand-written pieces went the same way afterwards, and for the same
# reason — a maintained implementation already existed:
#
#   tests/unit/run_tests.sh       -> tests/unit/CMakeLists.txt (three targets,
#                                    one source list, and INCREMENTAL)
#   tools/coverage_report.py      -> gcovr, via tests/unit/coverage.sh
#                                    (--filter/--exclude/--fail-under-line)
#
# USAGE
#   cmake -S . -B build/tests            # configure once (fast, builds nothing)
#   ctest --test-dir build/tests --output-on-failure
#   ctest --test-dir build/tests -L fast          # no mingw/wine needed
#   ctest --test-dir build/tests -j 4             # parallel
#   ctest --test-dir build/tests -R settings      # by name
#
# VERIFYING THE SKIP PROPERTY (do this after touching mxb_gate or a TOOLS list):
# run ctest with the toolchains hidden from PATH — build a directory of symlinks
# to the real binaries minus mingw/wine/clang/cppcheck/makensis/node/gcovr, point
# PATH at it, and run the suite. Every gate must report Passed or Skipped; a
# Failed there is this bug again.
#
# ADDING A GATE: one mxb_gate() call. Labels are `fast` (runs anywhere with a
# C++17 compiler) or `slow` (needs mingw/wine/nsis); `quick` marks the one gate
# a `fast` gate fully subsumes (see `unit` below).
# ============================================================================
# 3.21 for CMakePresets.json support (see that file); nothing else here needs it.
cmake_minimum_required(VERSION 3.21)
# C and CXX are enabled because tests/unit builds the doctest suite here (it used
# to be a hand-rolled compile in a shell script), and mxbmrp3/ builds the plugin
# when configured for Windows (MSVC or the mingw toolchain).
# Names the generated Visual Studio solution (build/msvc/mxbmrp3.sln).
project(mxbmrp3 C CXX)

enable_testing()

# ccache when present, matching what tests/integration/Makefile did: it caches
# objects across even a clean rebuild, which is what keeps the whole-plugin
# cross-build cheap in CI (the workflow caches ~/.ccache between runs). The TU
# count used to be quoted here and had drifted by a third — same reason
# AGENTS.md refuses to quote counts: they move every time a file lands.
find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM)
    set(CMAKE_C_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
    set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
endif()

# The doctest unit suite compiles the production headers against a Win32 SHIM
# with GCC flags; it is a Linux-side target and was never meant for MSVC, where
# `-O1` becomes `/O1` and collides with the Debug config's `/RTC1`. Configure it
# only where it can actually build.
if(NOT MSVC AND NOT EMSCRIPTEN)
    add_subdirectory(tests/unit)
endif()

# The plugin itself (mxbmrp3/CMakeLists.txt) — the single definition shared by
# the MSVC shipping build and the mingw cross-build. It is Windows-only, so a
# native Linux configure (this file's usual job: registering gates, building
# nothing) skips it entirely and behaves exactly as before.
if(WIN32)
    add_subdirectory(mxbmrp3)
    add_subdirectory(tools)   # the dev tools that shared the old solution
elseif(EMSCRIPTEN)
    # The browser build (wasm/README.md): the plugin as a static library, then
    # the page around it. Configured only through the `wasm` preset.
    add_subdirectory(mxbmrp3)
    add_subdirectory(wasm)
endif()

# Register one gate script as a CTest test.
#   NAME    — ctest -R matches on this
#   LABEL   — fast | slow
#   TIMEOUT — seconds; the integration suite is the long pole
#   TOOLS   — space-separated executables the gate needs, or "-" for none
# Every gate runs from the repo root, and exit 3 means "prerequisite missing on
# this machine" — CTest reports that as SKIPPED, not failed.
#
# TOOLS IS MANDATORY AND POSITIONAL, on purpose. The gate scripts do NOT exit 3
# themselves — they print a clear "ERROR: wine not found" and exit 1, which is
# right when a human runs one directly and asks for it by name. Detecting the
# prerequisite was run_all.sh's `tools` column, and the first cut of this file
# migrated SKIP_RETURN_CODE without it: on a box with no mingw/wine/clang/
# cppcheck/nsis/node, 11 of the then-24 gates reported FAILED not SKIPPED. CI
# never saw it because each CI job installs its own toolchain.
#
# Making it a required positional argument is the fix that outlasts the bug: a
# gate cannot be registered without answering "what does this need?", because
# CMake errors on the missing argument. (A wrong or short list is still
# possible — that one shows up the first time someone runs on a bare box.)
# Re-verify the whole property by running ctest with a PATH that has the
# toolchains removed; nothing may report FAILED.
function(mxb_gate NAME LABEL TIMEOUT TOOLS)
    set(guard "")
    if(NOT TOOLS STREQUAL "-")
        string(REPLACE " " ";" _tools "${TOOLS}")
        foreach(t IN LISTS _tools)
            string(APPEND guard
                   "command -v ${t} >/dev/null 2>&1 || "
                   "{ echo 'SKIP: ${t} not installed'; exit 3; }; ")
        endforeach()
    endif()
    add_test(NAME ${NAME}
             COMMAND ${CMAKE_COMMAND} -E env bash -c "${guard}${ARGN}"
             WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    set_tests_properties(${NAME} PROPERTIES
        LABELS "${LABEL}"
        TIMEOUT ${TIMEOUT}
        SKIP_RETURN_CODE 3)
endfunction()

# --- fast: no mingw, no wine. Ordered cheapest first for readability; CTest
#     runs them in registration order serially, or in any order under -j.
mxb_gate(style fast 120 "-" "./tests/integration/check_style.sh")
mxb_gate(api-guards fast 120 "-" "./tests/integration/check_api_guards.sh")
mxb_gate(visibility-gates fast 120 "-" "./tests/integration/check_visibility_gates.sh")
mxb_gate(mt-flags fast 120 "-" "./tests/integration/check_mt_flags.sh")
mxb_gate(banned-constructs fast 120 "-" "./tests/integration/check_banned_constructs.sh")
mxb_gate(thread-safety fast 120 "-" "./tests/integration/check_thread_safety.sh")
mxb_gate(hud-raw-cache fast 120 "-" "./tests/integration/check_hud_raw_cache.sh")
mxb_gate(name-literals fast 120 "-" "./tests/integration/check_name_literals.sh")
mxb_gate(change-consumers fast 120 "-" "./tests/integration/check_change_consumers.sh")
mxb_gate(test-hook-placement fast 120 "-" "./tests/integration/check_test_hook_placement.sh")
mxb_gate(thread-join fast 120 "-" "./tests/integration/check_thread_join.sh")
mxb_gate(title-tier fast 120 "-" "./tests/integration/check_title_tier.sh")
mxb_gate(hud-helpers fast 120 "-" "./tests/integration/check_hud_helpers.sh")
mxb_gate(card-anchor-coverage fast 120 "-" "./tests/integration/check_card_anchor_coverage.sh")
mxb_gate(whats-new       fast 120 "-" "./tests/integration/check_whats_new.sh")
mxb_gate(section-spacing fast 120 "-" "./tests/integration/check_section_spacing.sh")
mxb_gate(file-budgets    fast 120 "-" "./tests/integration/check_file_budgets.sh")
# The other half of TESTING.md's catalogue being a census: if the doc only NAMES
# a test, the test's own header is the only place it explains itself, so that
# header has to exist. Floor, not a style rule - see the script's own header.
mxb_gate(test-headers    fast 120 "-" "./tests/integration/check_test_headers.sh")
# The browser build's Windows stand-ins cover every Windows call (the `wasm`
# gate needs Emscripten and skips without it).
mxb_gate(wasm-shim       fast 300 "clang++ python3" "./tests/integration/check_wasm_shim.sh")
# The lint's own must-catch/must-exempt cases. Separate gate so a matcher
# regression names the broken case instead of just going quiet on the tree.
mxb_gate(hud-raw-cache-selftest fast 120 "-" "./tests/integration/check_hud_raw_cache.sh --self-test")
mxb_gate(name-literals-selftest fast 120 "-" "./tests/integration/check_name_literals.sh --self-test")
mxb_gate(change-consumers-selftest fast 120 "-" "./tests/integration/check_change_consumers.sh --self-test")
mxb_gate(test-hook-placement-selftest fast 120 "-" "./tests/integration/check_test_hook_placement.sh --self-test")
mxb_gate(thread-join-selftest fast 120 "-" "./tests/integration/check_thread_join.sh --self-test")
mxb_gate(mt-flags-selftest fast 120 "-" "./tests/integration/check_mt_flags.sh --self-test")
mxb_gate(banned-constructs-selftest fast 120 "-" "./tests/integration/check_banned_constructs.sh --self-test")
# The provisioning hook, which is what makes an unprovisioned box distinguishable
# from a healthy one — so it is the last file that should be uncovered. TOOLS is
# "-" deliberately and the fixture stubs the whole toolchain to keep it that way:
# a gate that can SKIP cannot be the thing that protects the skip detector.
mxb_gate(session-hook fast 120 "-" "./tests/integration/check_session_hook.sh")
mxb_gate(docs fast 120 "python3" "python3 tools/check_docs.py")
# The docs as the PAGES SITE renders them (kramdown, not GitHub's cmark-gfm):
# the two disagree, and the disagreement is silent. See the script's header.
mxb_gate(pages-render fast 120 "ruby" "./tests/integration/check_pages_render.sh")
mxb_gate(python-lint fast 120 "ruff" "ruff check .")
mxb_gate(vendored-manifest fast 120 "python3" "python3 tools/check_vendored_manifest.py")
mxb_gate(sbom fast 120 "python3" "python3 tools/gen_sbom.py --check")
# OpenSSF Scorecard's offline checks (token permissions, hash pins, dangerous
# workflow patterns, committed binaries) must each score 10. See the script.
mxb_gate(scorecard fast 180 "scorecard python3" "./tests/integration/check_scorecard.sh")
# The translation template is current with every TR() in the source, and every
# shipped language pack passes msgfmt --check (core/i18n.h, tools/i18n/pot.sh).
mxb_gate(i18n-template fast 120 "xgettext msgfmt" "./tools/i18n/pot.sh")
# Guarded with the subdirectory that defines them, so an MSVC configure skips
# these rather than registering gates for targets it never defines.
#
# The binary is named by PATH, not $<TARGET_FILE:...>. On the GitHub runner's
# newer CTest (4.5 brought test-preparation targets) a command naming a target
# made the test Not Run ("Unable to find build dependency") on a fresh tree,
# before the gate's own `cmake --build` could build it: the bare-box job runs
# ctest straight after configure. A path names no target. It is the target's
# default output dir, which tests/unit/CMakeLists.txt leaves unset.
#
# -j$(nproc), never a bare -j: with Makefiles a bare -j starts EVERY compile at
# once - 6.7 GB peak for the unit suite alone (1.7 GB at -j4) and no faster -
# and two of these side by side under `ctest -j` is enough to OOM-kill cc1plus.
#
# `unit` is labelled `quick`, not `fast`: unit-asan builds the same 750 cases at
# the same -O1 and adds ASan/UBSan, so in a `-L fast` run plain `unit` was a
# third compile of the suite (~50s cold) that could catch nothing the sanitized
# one misses. It stays the quickest single check: `ctest -R '^unit$'`.
if(TARGET unit_tests)
    mxb_gate(unit quick 600 "g++" "cmake --build '${CMAKE_BINARY_DIR}' --target unit_tests -j$(nproc) && '${CMAKE_BINARY_DIR}/tests/unit/unit_tests'")
    mxb_gate(unit-coverage fast 900 "g++ python3 gcovr" "./tests/unit/coverage.sh 95 '${CMAKE_BINARY_DIR}'")
    mxb_gate(unit-asan fast 900 "g++" "cmake --build '${CMAKE_BINARY_DIR}' --target unit_tests_asan -j$(nproc) && '${CMAKE_BINARY_DIR}/tests/unit/unit_tests_asan'")
endif()
mxb_gate(asan-harness fast 600 "g++" "./tests/asan/run.sh")
# The harness + the INI parsers as coverage-guided libFuzzer targets, 60 s each.
mxb_gate(libfuzzer fast 300 "clang++" "./tests/asan/run.sh --libfuzzer 60")

# The .fnt generator's regression test: builds fontgen and asserts the font it
# regenerates is structurally identical to the shipped one. It ran in CI for a
# long time WITHOUT being a gate, so `ctest` was green while CI ran something
# else — and 19 -Wunused-function warnings per build sat unread in its log
# because no local runner ever printed it. That asymmetry is now itself checked
# (check_docs.py's CI->gate direction).
mxb_gate(fontgen fast 300 "g++ python3" "./tools/fontgen/test.sh")
# The outline-sheet importer (artwork -> .ttf -> .fnt): draws a synthetic sheet,
# converts it, rasterises it with fontgen and asserts the atlas (hollow counters,
# undrawn characters keep an advance, --base fills). SKIPs without pymupdf +
# fonttools (`./tools/install_deps.sh analytics` installs tools/requirements.txt).
mxb_gate(outlines2ttf fast 300 "g++ python3" "./tools/fontgen/test_outlines2ttf.sh")


# The theme slicer's round trip: cut a synthetic ASYMMETRIC master into 27 slices
# and require each one to equal its region of the source. Symmetric input cannot
# detect a transposed cell, which is the failure that ships two corners wrong.
# Also asserts the bootstrap never clobbers an existing ini, and that the seam
# check fires. Stdlib python, no build, ~0.2s.
mxb_gate(themeslice fast 120 "python3" "python3 ./tools/themeslice/themeslice.py --selftest")
# The data pack builder: stored, sorted, byte-identical on rebuild, every git
# version of a shipped file in its history list (a throwaway repo). Stdlib + git.
mxb_gate(datapack-selftest fast 120 "python3" "python3 ./tools/datapack/pack.py --selftest")
mxb_gate(spottergen-selftest fast 120 "python3"
         "python3 ./tools/spottergen/generate.py --selftest")
# The ElevenLabs baker's offline half: every row of the shipped pack becomes a
# recipe whose clips exist and whose placeholders the mixer accepts, and every
# variable's example value plays from baked word clips. No key, no network.
mxb_gate(spottergen-elevenlabs-selftest fast 120 "python3"
         "python3 ./tools/spottergen/elevenlabs.py --selftest")

# The analytics report generator's self-test — the other orphan CI step. Its
# prerequisite is a pip module, not a binary, so the TOOLS column cannot express
# it; the probe below is the same shape mxb_gate generates for a binary, and
# keeps a box without pandas (or markdown-it-py, for the Pages copy) at SKIPPED
# rather than FAILED.
mxb_gate(analytics-selftest fast 300 "python3"
         "python3 -c 'import pandas, markdown_it' >/dev/null 2>&1 || { echo 'SKIP: pandas/markdown-it-py not installed (./tools/install_deps.sh analytics)'; exit 3; }; python3 tools/analytics_report.py --selftest")

# The Aptabase fetcher's self-test. Deliberately stdlib-only (no pandas probe):
# every case it pins is a response the export endpoint serves with HTTP 200 — an
# error body, a login page, a truncated stream — so a regression here would feed a
# short export into the rollup, which REPLACES the days it covers. Silent,
# committed data loss, so it must run everywhere rather than skip on a bare box.
mxb_gate(analytics-fetch-selftest fast 120 "python3"
         "python3 tools/analytics_fetch.py --selftest")
# The release's VirusTotal scan spaces its requests to the free key's 4/minute,
# against a fake curl (its header has the 1.36.0 quota story). bash + jq, ~4s.
mxb_gate(virustotal-scan fast 120 "jq" "./tools/virustotal_scan_test.sh")

# The shipped icons are generated build output that is ALSO committed, so they
# can drift from their SVG sources. Regenerates all 208 and requires a byte
# match. Same pip-module probe shape as analytics-selftest above: the renderer
# is a python package, which the TOOLS column cannot express. ~25s (the render
# fans out across cores); it is the check that replaces "do not bump cairosvg
# without regenerating the whole set" as prose in tools/requirements.in.
# numpy too: the glow, lens and vignette generators it also replays import it.
mxb_gate(icon-repro fast 600 "python3"
         "python3 -c 'import cairosvg, PIL, numpy' >/dev/null 2>&1 || { echo 'SKIP: cairosvg/Pillow/numpy not installed (./tools/install_deps.sh analytics)'; exit 3; }; ./tests/integration/check_icon_reproducibility.sh")
# ci-covers-differently: the CI job runs `npm ci` + `npx playwright test` with
# setup-node's npm cache and a keyed Playwright browser cache; run.sh exists to
# find-or-fetch Chromium on a dev box.
#
# NOT the same browser, though — and that has bitten once. run.sh uses whatever
# Chromium is preinstalled (rev 1194 in the CI sandbox) because it cannot
# download; the CI job installs the revision @playwright/test actually pins
# (1228). A mobile-layout assertion passed locally and failed in CI on the same
# commit. So: local green is NOT proof of CI green for this gate, and a web test
# must assert a PROPERTY (does not overflow, fills the width) rather than an
# exact pixel, because pixels are a property of the browser build.
mxb_gate(web-overlay fast 900 "node" "./tests/web/run.sh")

# ESLint over every .js in the tree. Seconds, no browser. It exists because the
# JS side had no lint at all: two dead-code nits reached the 1.28 release prep
# and were caught only by hand-running CodeQL's code-quality suite, which CI does
# not run (`codeql` is opt-in, and runs the SECURITY suite). Three recommended
# rules are off for the shipped overlay — eslint.config.mjs says which and why.
mxb_gate(eslint fast 600 "node" "./tests/web/lint.sh")
# The browser build (wasm/README.md): builds the plugin with Emscripten and runs
# its smoke test under node. Slow (a full plugin compile, ~5 min on 4 cores).
# Emscripten is not a PATH binary (emsdk activates per shell), so smoke.sh
# itself exits 3 when it finds no emsdk; tools/install_deps.sh emsdk provides it.
mxb_gate(wasm slow 1800 "node python3" "./wasm/smoke.sh")

# --- slow: needs mingw-w64, wine, clang, cppcheck or nsis. The TOOLS column is
#     what turns "not installed" into SKIPPED here; the scripts themselves exit 1
#     with a readable error when run directly.
mxb_gate(cross-build slow 1800 "x86_64-w64-mingw32-g++" "./tests/integration/build.sh")
mxb_gate(lazy-imports slow 900 "x86_64-w64-mingw32-objdump x86_64-w64-mingw32-g++" "./tests/integration/check_lazy_module_imports.sh")
mxb_gate(integration slow 2400 "x86_64-w64-mingw32-g++ wine" "./tests/integration/run_tests.sh")
mxb_gate(persistence slow 900 "x86_64-w64-mingw32-g++ wine" "./tests/integration/run_persist_test.sh")
mxb_gate(fuzz-config slow 900 "x86_64-w64-mingw32-g++ wine" "./tests/integration/run_fuzz.sh")
mxb_gate(fuzz-callbacks slow 900 "x86_64-w64-mingw32-g++ wine" "./tests/integration/run_fuzz_callbacks.sh")
mxb_gate(game-smoke slow 1800 "x86_64-w64-mingw32-g++ wine" "./tests/integration/run_game_smoke.sh")
mxb_gate(perf slow 900 "x86_64-w64-mingw32-g++ wine" "./tests/integration/run_perf.sh")
mxb_gate(soak slow 900 "x86_64-w64-mingw32-g++ wine" "./tests/integration/run_soak.sh")
mxb_gate(shim-constants slow 300 "x86_64-w64-mingw32-g++" "./tests/unit/shim/regen_constants.sh --check")
# clang-tidy with only the checks in mxbmrp3/.clang-tidy (today: bugprone-use-after-move,
# the MSVC argument-order bug), plus clang's -Wthread-safety on the same parse
# (it was the separate `thread-safety` gate's second clang pass over the same
# TUs; that gate keeps only its grep and moved to the fast label). ~10
# CPU-minutes over the tree (~2.5 min on 4 idle cores), hence slow; the timeout
# allows for a loaded box.
mxb_gate(clang-tidy slow 3600 "clang-tidy clang++ x86_64-w64-mingw32-g++" "./tests/integration/check_clang_tidy.sh")
mxb_gate(game-configs slow 1800 "x86_64-w64-mingw32-g++" "./tests/integration/check_game_configs.sh")
mxb_gate(cppcheck slow 900 "cppcheck" "./tests/run_cppcheck.sh")
mxb_gate(installer slow 900 "makensis wine python3" "./tests/integration/run_installer_test.sh")
# GitHub's CodeQL, run locally. codeql.yml can only scan the PUBLIC mirror, which
# only sees code at release time — so without this the first scan of a change is
# also its release (how v1.28.0's three alerts arrived). Longest gate here by a
# distance: a clean cross-build under the extractor plus query evaluation, hence
# the 3600s timeout. SKIPs unless `./tools/install_deps.sh codeql` was run.
# ci-covers-differently: CI runs CodeQL through the dedicated codeql.yml (the
# official action, on the public mirror, uploading to code scanning) rather than
# this gate. Duplicating it in tests.yml would add ~15 min to every run for the
# same queries. This gate is the LOCAL/private-repo path, where codeql.yml cannot
# run at all — that's the window it exists to close.
#
# OPT-IN, like dll-coverage below: it skips unless MXBMRP3_CODEQL=1 is set,
# even on a box that HAS the bundle installed. `slow` alone doesn't achieve that
# — CTest labels select (-L), they don't exclude, so a bare `ctest` runs
# everything — and the tool-missing SKIP stops protecting you the moment you
# install CodeQL once. Without this, editing a string costs 15 minutes on any
# developer's machine that ran install_deps.sh, and a gate people route around
# is a gate that stops being run at all. The opt-in lives HERE rather than in
# run_codeql.sh so invoking that script directly still just works.
#
#   MXBMRP3_CODEQL=1 ctest --test-dir build/tests -R codeql
mxb_gate(codeql slow 3600 "codeql x86_64-w64-mingw32-g++ python3"
         "test \"\${MXBMRP3_CODEQL}\" = 1 || { echo 'SKIP: opt-in gate — set MXBMRP3_CODEQL=1 (~15 min scan)'; exit 3; }; ./tests/integration/run_codeql.sh")

# Report-only line coverage of the DLL under the integration suite (gcov via the
# mingw toolchain, gcovr). Opt-in for the same reason as codeql: it is a full
# instrumented rebuild plus the whole slow suite, and a percentage with no floor
# is a measurement to take on purpose, not a gate to pay for on every run. Fails
# only if the suite or gcovr does — never on the number.
# ci-covers-differently: deliberately not in CI; the `integration` job already
# runs the same suite, and a report nobody reads there costs ~an hour per run.
#
#   MXBMRP3_DLL_COVERAGE=1 ctest --test-dir build/tests -R dll-coverage
mxb_gate(dll-coverage slow 7200 "x86_64-w64-mingw32-g++ x86_64-w64-mingw32-gcov wine gcovr"
         "test \"\${MXBMRP3_DLL_COVERAGE}\" = 1 || { echo 'SKIP: opt-in gate — set MXBMRP3_DLL_COVERAGE=1 (instrumented build + full suite)'; exit 3; }; ./tests/integration/run_dll_coverage.sh")

# The plugin inside the REAL game: the free MX Bikes demo under Wine, driven by
# clicks onto a track, then the plugin log and crash folder are checked and a
# screenshot of the game's own renderer is kept. Opt-in like the two above, and
# for a harder reason: it needs a copy of the game, which the repo and CI must
# not carry, so it skips unless MXBMRP3_GAME_DEMO points at one (see the
# script's header). ~3 min, most of it the game loading.
# ci-covers-differently: CI has no copy of the game and must not be given one
# (the demo's licence allows no redistribution); every other Wine gate drives
# the same DLL through our own harness instead.
#
#   MXBMRP3_GAME_DEMO=<game folder> ctest --test-dir build/tests -R game-demo
mxb_gate(game-demo slow 900 "x86_64-w64-mingw32-g++ wine Xvfb xdotool import"
         "test -n \"\${MXBMRP3_GAME_DEMO}\" || { echo 'SKIP: opt-in gate — set MXBMRP3_GAME_DEMO to an installed MX Bikes demo folder'; exit 3; }; ./tests/integration/run_game_demo.sh")

# CTest runs these in order within a label; the integration suite dominates, so
# `-j` is worth using locally. CI runs them per-job instead (see tests.yml).

# Every gate that runs the cross-built plugin shares ONE artifact:
# tests/integration/build/mxbmrp3_test.dlo. They each call build.sh (which
# relinks it in place) and then load it under Wine from that same directory —
# so under `ctest -j` one gate can be relinking the DLL while another is loading
# it. That is not a plugin bug and it does not look like one either: the runner
# reports `exit=1 dumps=0 reached_init=0 faults=0`, i.e. it never reached init
# and recorded no fault, which reads exactly like a fuzz finding. Observed as
# fuzz-config + fuzz-callbacks failing under -j 4 and both passing serially.
#
# RESOURCE_LOCK is CTest's own answer (tests naming the same lock never run
# concurrently), so this stays a property rather than another hand-rolled
# mechanism. The suite's wall clock is dominated by `integration` either way,
# and the gates that DON'T touch the artifact — game-configs (-fsyntax-only),
# thread-safety, installer, web-overlay, the unit trio and every fast lint —
# are deliberately left out of the lock and still run in parallel.
#
# A new gate that runs the cross-built DLL belongs in this list. `codeql` was
# added after this comment was written and was NOT added here, which is the
# failure the comment predicts: its extractor drives build.sh, so under -j it
# both relinked the DLL under a running `integration` (85 tests failing on
# host.loaded(), the exit=1/reached_init=0 shape described above) and had its
# own database clobbered in return -- 224 of ~307 files, caught only because
# run_codeql.sh checks its own file count before believing "no findings".
set_tests_properties(cross-build integration persistence fuzz-config
                     fuzz-callbacks perf soak codeql lazy-imports game-demo
                     game-smoke
                     PROPERTIES RESOURCE_LOCK mxbmrp3_test_dll)

# The two WEB gates share a different resource, and it bit the same way: both
# lazy-install into one tests/web/node_modules with `[ -d node_modules ] ||
# npm install`, so under -j one catches npm mid-rewrite of .bin and eslint dies
# with "eslint: No such file or directory". That is a FAILURE, correctly -- node
# is installed, the TOOLS guard passed, and a SKIP would hide an unverified
# check behind a status that reads like "not applicable". The lock is the fix,
# not the exit code.
set_tests_properties(web-overlay eslint
                     PROPERTIES RESOURCE_LOCK mxbmrp3_web_node_modules)

# `perf` additionally runs ALONE. The lock above shares an artifact; perf shares
# something the lock cannot express — the CPU itself. It asserts the average and
# both p99s against the 2.08ms (480fps) frame budget, so any concurrent gate is
# not noise around the measurement, it IS the measurement: a `game-configs`
# compile or the Playwright browser next to it inflates the very numbers the gate
# exists to police. Observed failing under `ctest -j 3` on a 4-core box and
# passing serially at 39s, which is a false alarm about the frame budget, not a
# regression — and a perf gate that cries wolf gets ignored, which is worse than
# not having one.
#
# RUN_SERIAL is CTest's own answer (the test runs with no other test
# concurrent), so this stays a property rather than a rule about how to invoke
# ctest. Cost is bounded: perf is ~2 min (the timing drivers, then the ledger)
# of a suite whose wall clock is dominated by `integration`.
#
# SCOPE: local `ctest -j` only. CI does NOT run perf through CTest —
# .github/workflows/tests.yml invokes ./tests/integration/run_perf.sh directly as
# a job step, where this property has no effect. That is fine today (steps within
# a job are sequential and other jobs are on their own runners, so CI's perf run
# is already alone), but it is not protected BY this line: adding a parallel step
# to that job would starve perf again with nothing here to stop it. Routing CI
# through CTest would NOT close that gap — RUN_SERIAL only excludes other TESTS,
# so it is a no-op when perf is the only one selected. The rule is instead stated
# at the step itself in tests.yml, where someone editing that job will read it.
set_tests_properties(perf PROPERTIES RUN_SERIAL TRUE)
