# ============================================================================
# cmake/copy_to_plugin_path.cmake — the vcxproj's PostBuildEvent:
#   if defined MXB_PLUGIN_PATH copy "$(TargetPath)" "%MXB_PLUGIN_PATH%\..."
#
#   cmake -DDLL=<path to the built .dlo> -DVAR=MXB_PLUGIN_PATH \
#         -P cmake/copy_to_plugin_path.cmake
#   cmake -DPACK=<mxbmrp3_data.pkz> -DVAR=MXB_PLUGIN_PATH,GPB_PLUGIN_PATH,KRP_PLUGIN_PATH \
#         -P cmake/copy_to_plugin_path.cmake
#
# DLL is a game target's POST_BUILD; PACK is the mxbmrp3_data_pack target's own
# last step. Not the pack from the DLL's POST_BUILD: that runs only when the DLL
# relinks, so a build that changed only mxbmrp3_data\ rebuilt the pack and left
# the game reading the old one. The plugin's data lives in the pack
# (core/data_pack.h), so a stale one tests old data.
#
# VAR names the environment variable(s) to read — MXB_PLUGIN_PATH,
# GPB_PLUGIN_PATH or KRP_PLUGIN_PATH; comma-separated for the pack, which every
# game shares (a ';' list would be split into separate arguments on the way). Per-game because a single build now produces all three
# plugins: with one shared variable, building everything dropped the GP Bikes and
# KRP plugins into the MX Bikes plugins folder, where PiBoSo loads every .dlo it
# finds and would try to run two plugins built for other games.
#
# WHY A SCRIPT AND NOT THE ONE-LINER. Expressing that batch line directly in
# add_custom_command does not survive the trip: VERBATIM escapes `%` for MSBuild,
# so %MXB_PLUGIN_PATH% reached cmd.exe as %%MXB_PLUGIN_PATH%% ("The syntax of the
# command is incorrect"), and `if` is shell syntax rather than a program for
# CMake to run. Going through cmake -P sidesteps cmd.exe quoting entirely.
#
# It also restores a behaviour the direct port had lost: this reads the
# environment at BUILD time, exactly as MSBuild did, so setting MXB_PLUGIN_PATH
# does not require re-configuring the tree.
# ============================================================================
if(NOT DEFINED VAR OR (NOT DEFINED DLL AND NOT DEFINED PACK))
    message(FATAL_ERROR "copy_to_plugin_path: -DVAR=<env var[,...]> and -DDLL=<file> or -DPACK=<file> required")
endif()

function(deploy FILE DEST)
    get_filename_component(NAME "${FILE}" NAME)
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${FILE}" "${DEST}/${NAME}"
        RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
        message(FATAL_ERROR "Failed to copy ${NAME} to ${DEST} (is the game running?)")
    endif()
    message(STATUS "Deployed ${NAME} -> ${DEST}")
endfunction()

string(REPLACE "," ";" VARS "${VAR}")
foreach(V IN LISTS VARS)
    if("$ENV{${V}}" STREQUAL "")
        continue()   # not set: nothing to do, same as the batch `if defined` guard
    endif()
    file(TO_CMAKE_PATH "$ENV{${V}}" DEST)
    if(NOT IS_DIRECTORY "${DEST}")
        message(FATAL_ERROR
                "${V} is set to '${DEST}', which is not a directory. "
                "Fix or unset it — failing here rather than letting you test a stale "
                "plugin, which is what the deploy step exists to prevent.")
    endif()
    if(DEFINED DLL)
        deploy("${DLL}" "${DEST}")
    endif()
    if(DEFINED PACK AND NOT "${PACK}" STREQUAL "" AND EXISTS "${PACK}")
        deploy("${PACK}" "${DEST}")
    endif()
endforeach()
