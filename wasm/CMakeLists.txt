# ============================================================================
# wasm/CMakeLists.txt - the browser build's page (wasm/README.md).
#
#   cmake --preset wasm && cmake --build --preset wasm
#   -> build/wasm/site/: index.html, mxbmrp3.js + .wasm, tapegen.js + .wasm,
#      mxbmrp3-data.js, fonts/ and sizes.json (the loading cover's), count.js
#      (the public site's visit count, assets/count.js)
#
# Three steps around the plugin library mxbmrp3/CMakeLists.txt builds:
#   1. the export table PluginHost looks the plugin's exports up in
#      (gen_exports.py, re-run every build; it rewrites only on change);
#   2. the demo race: the demo reel's own tape generator
#      (tools/demo_reel/tapegen.cpp) as a small module the page runs first;
#   3. the data bundle: the shipping data pack (tools/datapack/pack.py) in one
#      script the page loads first (bundle.py).
# Then the module: the harness host (host.cpp) + the table + the plugin.
# ============================================================================
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(MXB_WASM_SITE ${CMAKE_BINARY_DIR}/site)
set(MXB_WASM_FLAGS -fwasm-exceptions -include ${CMAKE_CURRENT_SOURCE_DIR}/prelude.h)
set(MXB_HARNESS_INCLUDES
    ${CMAKE_CURRENT_SOURCE_DIR}/shim
    ${CMAKE_SOURCE_DIR}/tests/integration/harness
    ${CMAKE_SOURCE_DIR}/mxbmrp3/vendor)

# --- 1. the export table -----------------------------------------------------
set(MXB_EXPORTS_CPP ${CMAKE_CURRENT_BINARY_DIR}/exports_table.cpp)
add_custom_target(mxbmrp3_wasm_exports
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/gen_exports.py
            ${CMAKE_SOURCE_DIR}/mxbmrp3 ${MXB_EXPORTS_CPP}
    BYPRODUCTS ${MXB_EXPORTS_CPP}
    COMMENT "Generating the browser build's export table"
    VERBATIM)

# --- 2. the demo race ---------------------------------------------------------
# The demo reel's own tape generator (tools/demo_reel/tapegen.cpp), compiled as
# a small module of its own that the page runs before the plugin starts: the
# tape it writes is ~17 MB (5 MB zipped), the generator a fraction of that and
# done in a tenth of a second. Not linked into the plugin's module: its
# PluginHost would shut the plugin down when it goes out of scope.
add_executable(mxbmrp3_tapegen ${CMAKE_SOURCE_DIR}/tools/demo_reel/tapegen.cpp)
set_target_properties(mxbmrp3_tapegen PROPERTIES
    CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON
    OUTPUT_NAME tapegen
    RUNTIME_OUTPUT_DIRECTORY ${MXB_WASM_SITE})
target_include_directories(mxbmrp3_tapegen PRIVATE ${MXB_HARNESS_INCLUDES})
target_compile_definitions(mxbmrp3_tapegen PRIVATE GAME_MXBIKES NOMINMAX)
target_compile_options(mxbmrp3_tapegen PRIVATE -O2 -w ${MXB_WASM_FLAGS})
target_link_options(mxbmrp3_tapegen PRIVATE
    -O2 -fwasm-exceptions -sMODULARIZE=1 -sEXPORT_NAME=createTapegen -sINVOKE_RUN=0
    -sENVIRONMENT=web,node -sALLOW_MEMORY_GROWTH=1 -sFORCE_FILESYSTEM=1
    -sEXPORTED_RUNTIME_METHODS=FS,callMain)

# --- 3. the data bundle ---------------------------------------------------------
# The pack is re-made every build, as the MSVC build does (it is ~2 s and
# never lags the data folder); bundle.py then wraps it for the page.
set(MXB_WASM_PACK ${CMAKE_CURRENT_BINARY_DIR}/mxbmrp3_data.pkz)
set(MXB_WASM_COVER_FONTS
    ${CMAKE_SOURCE_DIR}/mxbmrp3_data/web/fonts/EnterSansman-Italic.ttf
    ${CMAKE_SOURCE_DIR}/mxbmrp3_data/web/fonts/RobotoMono-Regular.ttf
    ${CMAKE_SOURCE_DIR}/mxbmrp3_data/web/fonts/RobotoMono-Bold.ttf)
add_custom_target(mxbmrp3_wasm_data ALL
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/datapack/pack.py
            --repo ${CMAKE_SOURCE_DIR} --out ${MXB_WASM_PACK}
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/bundle.py
            ${MXB_WASM_SITE}/mxbmrp3-data.js
            /plugins/mxbmrp3_data.pkz=${MXB_WASM_PACK}
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${CMAKE_CURRENT_SOURCE_DIR}/index.html ${MXB_WASM_SITE}/index.html
    # The loading cover's fonts (index.html), the plugin's own, from the data
    # folder: the cover shows before the data pack has arrived.
    COMMAND ${CMAKE_COMMAND} -E make_directory ${MXB_WASM_SITE}/fonts
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${MXB_WASM_COVER_FONTS} ${MXB_WASM_SITE}/fonts
    # The site's visit count, the docs pages' own file: counts only on the public site.
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/assets/count.js ${MXB_WASM_SITE}/count.js
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/index.html ${MXB_WASM_COVER_FONTS} ${CMAKE_SOURCE_DIR}/assets/count.js
    COMMENT "Bundling the data pack for the page"
    VERBATIM)

# --- 4. extra races (optional) -----------------------------------------------------
# Real races for the page's Race list: tapes recorded in game, slimmed by
# tape_slim.py. Never committed and never on a public page (they carry other
# riders' online names); a private copy is built with
#   cmake --preset wasm -DMXBMRP3_WASM_TAPES="Name=/path/a.tape;Other=/path/b.tape"
# Without any, the script is still written (empty), so the page always loads it.
set(MXBMRP3_WASM_TAPES "" CACHE STRING "Name=path.tape pairs for the page's Race list (private builds only)")
set(MXB_WASM_TAPE_ARGS "")
set(MXB_WASM_TAPE_FILES "")
foreach(pair IN LISTS MXBMRP3_WASM_TAPES)
    string(FIND "${pair}" "=" eq)
    string(SUBSTRING "${pair}" 0 ${eq} name)
    math(EXPR eq "${eq} + 1")
    string(SUBSTRING "${pair}" ${eq} -1 file)
    list(APPEND MXB_WASM_TAPE_ARGS "/tape/${name}.tape=${file}")
    list(APPEND MXB_WASM_TAPE_FILES "${file}")
endforeach()
# Rewritten only when the list changes, so a changed list re-bundles.
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/tapes.list CONTENT "${MXBMRP3_WASM_TAPES}")
add_custom_command(OUTPUT ${MXB_WASM_SITE}/mxbmrp3-tapes.js
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/bundle.py --var MXB_TAPES_B64
            ${MXB_WASM_SITE}/mxbmrp3-tapes.js ${MXB_WASM_TAPE_ARGS}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/bundle.py ${CMAKE_CURRENT_BINARY_DIR}/tapes.list ${MXB_WASM_TAPE_FILES}
    COMMENT "Bundling the extra races for the page"
    VERBATIM)
add_custom_target(mxbmrp3_wasm_tapes ALL DEPENDS ${MXB_WASM_SITE}/mxbmrp3-tapes.js)

# --- the module ------------------------------------------------------------------
add_executable(mxbmrp3_web host.cpp ${MXB_EXPORTS_CPP})
add_dependencies(mxbmrp3_web mxbmrp3_wasm_exports)
set_target_properties(mxbmrp3_web PROPERTIES
    CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON
    OUTPUT_NAME mxbmrp3
    RUNTIME_OUTPUT_DIRECTORY ${MXB_WASM_SITE})
target_include_directories(mxbmrp3_web PRIVATE ${MXB_HARNESS_INCLUDES})
target_compile_definitions(mxbmrp3_web PRIVATE GAME_MXBIKES NOMINMAX)
target_compile_options(mxbmrp3_web PRIVATE -O2 -w ${MXB_WASM_FLAGS})
target_link_libraries(mxbmrp3_web PRIVATE mxbmrp3_wasm)
# 8 MB stack: the settings menu's rebuild runs deep. EXIT_RUNTIME=0 keeps the
# module alive after main() returns into the frame loop. -lidbfs.js: the save
# folder's browser storage (pre.js).
target_link_options(mxbmrp3_web PRIVATE
    -O2 -fwasm-exceptions -lidbfs.js
    --pre-js ${CMAKE_CURRENT_SOURCE_DIR}/pre.js
    -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=128MB -sSTACK_SIZE=8MB
    -sEXIT_RUNTIME=0 -sENVIRONMENT=web,node -sFORCE_FILESYSTEM=1
    -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
    -sEXPORTED_RUNTIME_METHODS=FS,ccall,UTF8ToString,HEAPU8,addRunDependency,removeRunDependency)
set_property(TARGET mxbmrp3_web APPEND PROPERTY LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/pre.js)

# --- 5. the loading cover's sizes ---------------------------------------------
# Every build, after every file it lists: a size the page can fill its bars
# against when the server compresses a download, and the plugin's version for
# its title (wasm/sizes.cmake).
add_custom_target(mxbmrp3_wasm_sizes ALL
    COMMAND ${CMAKE_COMMAND} -DSITE=${MXB_WASM_SITE} -DMXB_SRC=${CMAKE_SOURCE_DIR}/mxbmrp3 -P ${CMAKE_CURRENT_SOURCE_DIR}/sizes.cmake
    COMMENT "Listing the page's file sizes for its loading cover"
    VERBATIM)
add_dependencies(mxbmrp3_wasm_sizes mxbmrp3_stamp_version mxbmrp3_web mxbmrp3_tapegen mxbmrp3_wasm_data mxbmrp3_wasm_tapes)
