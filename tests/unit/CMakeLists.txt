# ============================================================================
# tests/unit/CMakeLists.txt
# The pure-logic unit suite (doctest), in three flavours: plain, ASan/UBSan and
# gcov coverage.
#
# WHY CMAKE AND NOT THE SHELL SCRIPT THIS REPLACED. run_tests.sh hand-rolled the
# compile and link: a SOURCES array, a manual C compile of miniz, per-flavour
# flag juggling and output paths, and a full rebuild of every TU on every run.
# CMake was already in the tree for CTest, so all of that is now declarative —
# and incremental, which the script never was.
#
# The three flavours are separate TARGETS rather than separate build trees
# because they differ only in compile flags; one configure builds whichever you
# ask for:
#
#   cmake --build build/tests --target unit_tests        # ~1s to run
#   cmake --build build/tests --target unit_tests_asan   # ASan + UBSan
#   cmake --build build/tests --target unit_tests_cov    # gcov instrumented
#
# The root CMakeLists.txt registers all three as gates (`unit`, `unit-asan`,
# `unit-coverage`), so `ctest -L fast` runs them without anyone naming a target.
# ============================================================================

set(MXB_ROOT ${CMAKE_SOURCE_DIR})

option(MXB_UNIT_WERROR "Treat warnings as errors in the unit-test targets" ON)

# Every unit TU, plus the production sources linked into them. Exactly one TU
# (test_plugin_utils.cpp) defines the doctest impl + main; the rest just
# `#include "doctest.h"`. Adding a test = one line here.
set(MXB_UNIT_SOURCES
    test_plugin_utils.cpp
    test_notice_priority.cpp
    test_twitch_irc.cpp
    test_youtube_chat.cpp
    test_hold_repeat.cpp
    test_flat_int_map.cpp
    test_ride_trace.cpp
    test_engine_cull.cpp
    test_chart_run.cpp
    test_gap_chart_picks.cpp
    test_cursor_idle.cpp
    test_hotkey_names.cpp
    test_slider_control.cpp
    test_text_edit.cpp
    test_settings_find.cpp
    test_settings_outline.cpp
    test_i18n.cpp
    test_brapped.cpp
    test_ride_calendar.cpp
    test_achievements.cpp
    test_system_messages.cpp
    test_analytics_remote_config.cpp
    test_analytics_endpoint.cpp
    test_analytics_redact.cpp
    test_log_scrub.cpp
    test_memory_watch.cpp
    test_tga_frame.cpp
    test_module_census.cpp
    test_os_label.cpp
    test_window_watch.cpp
    test_analytics_identity.cpp
    test_render_asset_decode_mips.cpp
    test_analytics_theme.cpp
    test_analytics_spotter.cpp
    test_analytics_language.cpp
    test_director_airtime.cpp
    test_session_charts_math.cpp
    test_segment_cumulative.cpp
    test_fmx_scoring.cpp
    test_fmx_levels.cpp
    test_font_metrics.cpp
    test_font_codepage.cpp
    test_tooltip_length.cpp
    test_media_app_filter.cpp
    test_update_asset_select.cpp
    test_update_version_match.cpp
    test_update_link.cpp
    test_ui_config.cpp
    test_unit_region.cpp
    test_render_frame_buffer.cpp
    test_crash_stack_format.cpp
    test_crash_context.cpp
    test_blue_flag_detect.cpp
    test_wrong_way_detect.cpp
    test_warp_detect.cpp
    test_battle_groups.cpp
    test_lap_timer.cpp
    test_delta_color.cpp
    test_setup_name.cpp
    test_split_crossing.cpp
    test_pb_gap_tracker.cpp
    test_field_lap_traces.cpp
    test_hud_defaults.cpp
    test_trace_colour.cpp
    test_pb_trace_store.cpp
    test_live_gap_engine.cpp
    test_marker_label.cpp
    test_track_marker_layout.cpp
    test_track_way_hint.cpp
    test_crash_marks.cpp
    test_track_height.cpp
    test_settings_serde.cpp
    test_director_scoring.cpp
    test_director_detect.cpp
    test_cpp_js_parity.cpp
    test_camera_resolve.cpp
    test_standings_context_window.cpp
    test_outside_riders.cpp
    test_lap_log_plan.cpp
    test_plate_geometry.cpp
    test_gamepad_geometry.cpp
    test_pack_paint.cpp
    test_asset_packs.cpp
    palette_test.cpp
    pack_by_name_test.cpp
    test_pack_types.cpp
    test_pack_ini_path.cpp
    test_data_pack.cpp
    test_web_path.cpp
    test_install_prefs.cpp
    test_share_text.cpp
    test_records_window.cpp
    test_radar_fade.cpp
    test_motion.cpp
    test_impact_vignette.cpp
    test_ghost_ride.cpp
    test_achievement_feeds.cpp
    test_digit_roll.cpp
    test_scroll_view.cpp
    test_hud_scroll.cpp
    test_severity_ramp.cpp
    test_icon_resolve.cpp
    test_peak_marker.cpp
    test_slip_angle.cpp
    test_travel_heading.cpp
    test_deck_meter.cpp
    test_deck_coach.cpp
    test_deck_score.cpp
    test_wheelie_arc.cpp
    test_standings_gap_plan.cpp
    test_standings_live_order.cpp
    test_text_wrap.cpp
    test_hud_sw_renderer.cpp
    test_hud_sw_assets.cpp
    test_spotter_queue.cpp
    test_spotter_phrase.cpp
    test_spotter_cue_pack.cpp
    test_spotter_hazard.cpp
    test_spotter_milestones.cpp
    test_spotter_pace.cpp
    test_spotter_stretch.cpp
    test_spotter_tts_voice.cpp
    test_spotter_vars.cpp
    test_spotter_pack_census.cpp
    test_spotter_tricks.cpp
    test_spotter_language.cpp
    test_fuel_estimate.cpp
    test_completion_floor.cpp
    test_finish_margin.cpp
    test_roost_detect.cpp
    test_spotter_mix.cpp
    test_rider_stance.cpp
    grid_snap_test.cpp
    layout_metrics_test.cpp
    panel_box_test.cpp
    nine_slice_test.cpp
    gauge_square_test.cpp
    gear_geometry_test.cpp
    layout_ini_test.cpp
    center_stack_test.cpp
    asset_path_test.cpp
    small_vec_test.cpp
    history_ring_test.cpp
    test_frame_time_stats.cpp
    viewport_test.cpp
    test_thread_detach_grace.cpp
    test_first_send_gate.cpp
    test_gl_state_fingerprint.cpp
    test_render_batch.cpp
    test_render_layers.cpp
    test_render_clip.cpp
    test_clip_marks.cpp
    pixel_text_test.cpp
    shim/logger_stub.cpp
    shim/unit_region_stub.cpp
    ${MXB_ROOT}/mxbmrp3/core/hud_sw_renderer.cpp
    ${MXB_ROOT}/mxbmrp3/core/render_asset_decode.cpp
    ${MXB_ROOT}/mxbmrp3/diagnostics/video_memory.cpp
    ${MXB_ROOT}/mxbmrp3/core/gl_state_fingerprint.cpp
    ${MXB_ROOT}/mxbmrp3/core/render_batch.cpp
    ${MXB_ROOT}/mxbmrp3/core/travel_heading.cpp
    # test_asset_packs.cpp reads the shipped pack inis through the REAL walk rather
    # than a second parser of its own; it is <fstream> only, so it links here fine.
    ${MXB_ROOT}/mxbmrp3/core/layout_config.cpp
    # Every asset read above goes through the pack reader (loose first, else
    # mxbmrp3_data.pkz); test_data_pack.cpp pins it.
    ${MXB_ROOT}/mxbmrp3/core/data_pack.cpp
    ${MXB_ROOT}/mxbmrp3/core/ui_config.cpp
    # test_pb_trace_store.cpp round-trips the real file reader/writer (JSON + <fstream>).
    ${MXB_ROOT}/mxbmrp3/core/pb_trace_store.cpp
    # test_system_messages.cpp: the toast queue + startup-popup bookkeeping (no I/O).
    ${MXB_ROOT}/mxbmrp3/core/system_messages.cpp
    # test_brapped.cpp: the yearly copy, the summary and the page (pure, JSON only).
    ${MXB_ROOT}/mxbmrp3/core/brapped.cpp)

# Its testReset() is compiled only into test builds; the unit TU asks for it.
set_source_files_properties(${MXB_ROOT}/mxbmrp3/core/system_messages.cpp
    PROPERTIES COMPILE_DEFINITIONS MXBMRP3_TEST_BUILD)

# data_pack.cpp reads the zip directory (miniz_zip) and inflates .fnt atlases
# (miniz_tinfl), and those pull in the other two TUs, so every flavour links all
# four.
set(MXB_MINIZ
    ${MXB_ROOT}/mxbmrp3/vendor/miniz/miniz_tinfl.c
    ${MXB_ROOT}/mxbmrp3/vendor/miniz/miniz.c
    ${MXB_ROOT}/mxbmrp3/vendor/miniz/miniz_tdef.c
    ${MXB_ROOT}/mxbmrp3/vendor/miniz/miniz_zip.c)

# Shared configuration. Each flag is load-bearing; see the comments.
function(mxb_configure_unit_target TGT)
    target_include_directories(${TGT} PRIVATE
        ${MXB_ROOT}/tests/integration/harness   # doctest.h
        ${MXB_ROOT}/mxbmrp3                     # the real production headers
        ${CMAKE_CURRENT_SOURCE_DIR}/shim)       # Win32 typedef stand-ins; LAST so
                                                # a real header always wins
    target_compile_definitions(${TGT} PRIVATE
        GAME_MXBIKES                            # pick a game explicitly, as the cross-build does
        # plugin_constants.h #errors on an NDEBUG build with no analytics keys, to
        # stop a keyless DLL reaching users. A unit binary is never shipped, and
        # -DCMAKE_BUILD_TYPE=Release adds NDEBUG, so without this the suite fails
        # to compile with a message about shipping secrets. The deleted
        # run_tests.sh set its own flags and could never hit this.
        MXBMRP3_ALLOW_NO_ANALYTICS
        # Shared C++/JS golden vectors (test_cpp_js_parity.cpp reads this;
        # tests/web/tests/parity.spec.js asserts the JS side of the same file).
        PARITY_FIXTURE="${MXB_ROOT}/tests/fixtures/cpp_js_parity.json"
        # Racing-style number wording, shared with the spotter pack generator
        # (test_spotter_phrase.cpp asserts the C++ side; `generate.py
        # --selftest` — the spottergen-selftest gate — asserts the Python side).
        SPOTTER_NUMBERS_FIXTURE="${MXB_ROOT}/tests/fixtures/spotter_number_words.txt"
        # Box-model golden vectors, generated by tools/gen_panel_box_fixture.js
        # and read by panel_box_test.cpp — see core/panel_box.h's header.
        # Saved YouTube chat responses (test_youtube_chat.cpp); the folder's
        # README says where their shape comes from.
        YOUTUBE_FIXTURE_DIR="${MXB_ROOT}/tests/fixtures/youtube"
        BOXMODEL_FIXTURE="${MXB_ROOT}/tests/fixtures/panel_box_parity.json"
        # The SHIPPED gamepad packs, read by test_asset_packs.cpp: it asserts
        # their inis still describe the pads whose geometry used to be hardcoded.
        GAMEPADS_DIR="${MXB_ROOT}/mxbmrp3_data/gamepads"
        PITBOARDS_DIR="${MXB_ROOT}/mxbmrp3_data/pitboards"
        GAUGES_DIR="${MXB_ROOT}/mxbmrp3_data/gauges"
        # The SHIPPED themes, walked by test_analytics_theme.cpp: the analytics
        # label reports our own themes by name, so the list it checks against has
        # to track this directory.
        THEMES_DIR="${MXB_ROOT}/mxbmrp3_data/themes"
        # The SHIPPED spotter voice packs, walked by
        # test_analytics_spotter.cpp: the analytics label reports our own
        # packs by name, so its list has to track this directory.
        SPOTTERS_DIR="${MXB_ROOT}/mxbmrp3_data/spotters"
        # The SHIPPED language packs and template.pot, read by test_i18n.cpp.
        LANGUAGES_DIR="${MXB_ROOT}/mxbmrp3_data/languages"
        # test_spotter_pack_census.cpp scans the spotter_manager*.cpp TUs' TEXT
        # for the cue keys they emit: those TUs are Windows-only and cannot be
        # linked here,
        # but its string literals are half the pack vocabulary and a typo in
        # one is invisible (the built-in phrase still speaks, the pack's
        # override just never matches).
        MXB_CORE_DIR="${MXB_ROOT}/mxbmrp3/core"
        # The whole shipped data directory, censused by test_pack_types.cpp: it
        # recognises a pack root by the FORMAT (a folder of <name>/<name>.ini),
        # so a pack type added here without a row in AssetManager::PACK_TYPES —
        # the list both user-asset copies walk — fails there.
        MXB_DATA_DIR="${MXB_ROOT}/mxbmrp3_data"
        # docs/spotter-reference.md is GENERATED from the cue registry and the
        # variable table by test_spotter_pack_census.cpp, which then diffs it
        # against the committed copy. That is what makes the reference
        # impossible to forget: adding a cue or a variable changes the
        # generated text, the diff fails, and the fix is to commit it.
        MXB_DOCS_DIR="${MXB_ROOT}/docs")
    target_compile_options(${TGT} PRIVATE
        # -Werror on the TEST targets only — nothing shipped is built here, so the
        # cost of a future compiler adding a warning is a red unit build, not a
        # blocked release. It is the enforcement for the initializer-list ordering
        # in base_hud.h / input_manager.h / plugin_data.h, which had drifted into
        # 18 -Wreorder warnings that -Wall printed and nobody acted on. Turn off
        # with -DMXB_UNIT_WERROR=OFF if a bleeding-edge compiler blocks you.
        $<$<BOOL:${MXB_UNIT_WERROR}>:-Werror>
        # Stubs the Windows-only attribute so vendor/piboso/mxb_api.h parses under
        # native g++ (its structs are plain C — only the unexported function decls
        # carry __declspec). A FUNCTION-LIKE macro, so it cannot go in
        # target_compile_definitions: CMake silently drops those.
        -D__declspec\(x\)=
        $<$<COMPILE_LANGUAGE:CXX>:-Wall -Wextra
            # Annex-K strncpy_s/_TRUNCATE, which glibc lacks and the plugin's POD
            # structs use. REUSED from the ASan harness rather than duplicated.
            -include${MXB_ROOT}/tests/asan/msvc_compat.h
            # miniz.h defines dozens of static shims nothing here calls; the
            # MSVC/mingw builds compile it with -w, so don't drown the run.
            -Wno-unused-function>)
    set_target_properties(${TGT} PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
    target_link_libraries(${TGT} PRIVATE Threads::Threads)
endfunction()

find_package(Threads REQUIRED)

# --- plain -----------------------------------------------------------------
add_executable(unit_tests ${MXB_UNIT_SOURCES} ${MXB_MINIZ})
mxb_configure_unit_target(unit_tests)
target_compile_options(unit_tests PRIVATE -O1 -g)

# --- ASan + UBSan ----------------------------------------------------------
# -fno-sanitize-recover makes any finding a hard, CI-failing abort.
# -fno-sanitize=float-cast-overflow: same rationale as tests/asan/run.sh — this
# is a memory-safety gate (OOB / use-after-free), not a policer of the
# intentional float->int cast idiom that clang's -fsanitize=undefined bundles.
add_executable(unit_tests_asan EXCLUDE_FROM_ALL ${MXB_UNIT_SOURCES} ${MXB_MINIZ})
mxb_configure_unit_target(unit_tests_asan)
target_compile_options(unit_tests_asan PRIVATE
    -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
    -fno-sanitize=float-cast-overflow -fno-omit-frame-pointer)
target_link_options(unit_tests_asan PRIVATE -fsanitize=address,undefined)

# --- gcov coverage ---------------------------------------------------------
# -O0 keeps the line mapping honest; at -O1 gcc folds lines together and the
# report reads as noise.
add_executable(unit_tests_cov EXCLUDE_FROM_ALL ${MXB_UNIT_SOURCES} ${MXB_MINIZ})
mxb_configure_unit_target(unit_tests_cov)
target_compile_options(unit_tests_cov PRIVATE -O0 -g --coverage)
target_link_options(unit_tests_cov PRIVATE --coverage)
