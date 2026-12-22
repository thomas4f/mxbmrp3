# ============================================================================
# wasm/sizes.cmake - writes site/sizes.json for the loading cover (index.html):
#   - each file the cover fetches, by its size in bytes, so its bar fills even
#     when the server compresses the file and sends no length to count against;
#   - "version": the plugin's version, composed as resource.h's VER_STRING is
#     (MAJOR.MINOR.PATCH from resource.h, BUILD from version_build.g.h), so the
#     cover's title reads as the Settings title does before the plugin loads.
#
#   cmake -DSITE=<site dir> -DMXB_SRC=<mxbmrp3 dir> -P wasm/sizes.cmake
#   (wasm/CMakeLists.txt runs it, after mxbmrp3_stamp_version)
# ============================================================================
set(json "{")
set(sep "")
foreach(name mxbmrp3-data.js mxbmrp3-tapes.js tapegen.js mxbmrp3.wasm mxbmrp3.js)
    if(EXISTS "${SITE}/${name}")
        file(SIZE "${SITE}/${name}" bytes)
        string(APPEND json "${sep}\"${name}\":${bytes}")
        set(sep ",")
    endif()
endforeach()
file(READ "${MXB_SRC}/resource.h" resource)
set(version "")
foreach(part MAJOR MINOR PATCH)
    string(REGEX MATCH "#define VER_${part} ([0-9]+)" _ "${resource}")
    string(APPEND version "${CMAKE_MATCH_1}.")
endforeach()
set(build 0)
if(EXISTS "${MXB_SRC}/version_build.g.h")
    file(READ "${MXB_SRC}/version_build.g.h" stamped)
    if(stamped MATCHES "#define VER_BUILD_AUTO ([0-9]+)")
        set(build "${CMAKE_MATCH_1}")
    endif()
endif()
string(APPEND json "${sep}\"version\":\"${version}${build}\"}\n")
file(WRITE "${SITE}/sizes.json" "${json}")
