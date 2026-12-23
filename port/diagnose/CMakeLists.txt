# port/diagnose: ico_pc_diagnose, the diagnostic program for Linux
# (docs/port/DIAGNOSE.md).  Desktop Linux only: never in the Android,
# Windows or Apple builds.  The program is built with the game in a build
# that has the renderer and SDL3; tools/package_diagnose.sh packages it on
# its own (the game's packages do not hold it).

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR ANDROID)
    return()
endif()

set(_dg_platform "${CMAKE_SOURCE_DIR}/port/platform")

# the pure parts and the child runner, which the tests build too
set(_dg_core dg_child.c dg_report.c dg_verdict.c "${_dg_platform}/end_watch.c"
             "${_dg_platform}/gpu_reach.c")

# The child runner: a child's end by status, by a signal, by its stage's
# limit (SIGTERM, then SIGKILL for one that ignores it), its results and
# lines, the protocol's parser and the end's words; children are /bin/sh
# and dg_probe_sys.c for the libraries' file names (dg_lib_file: the C
# library's own files by soname, a soname that does not exist)
add_executable(dg_child_test test/dg_child_test.c dg_probe_sys.c ${_dg_core})
target_include_directories(dg_child_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${_dg_platform}")
target_compile_definitions(dg_child_test PRIVATE _GNU_SOURCE)
target_compile_options(dg_child_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(dg_child_test PRIVATE ${CMAKE_DL_LIBS})
# The report file: its name, written as it goes, the summary put on top,
# what a killed check leaves; it writes under the build folder
add_executable(dg_report_test test/dg_report_test.c ${_dg_core})
target_include_directories(dg_report_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${_dg_platform}")
target_compile_definitions(dg_report_test PRIVATE _GNU_SOURCE)
target_compile_options(dg_report_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(dg_report_test PRIVATE ${CMAKE_DL_LIBS})
# The summary's decision table over fake results
add_executable(dg_verdict_test test/dg_verdict_test.c ${_dg_core})
target_include_directories(dg_verdict_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${_dg_platform}")
target_compile_definitions(dg_verdict_test PRIVATE _GNU_SOURCE)
target_compile_options(dg_verdict_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(dg_verdict_test PRIVATE ${CMAKE_DL_LIBS})
if(ICO_RUN_TESTS)
    add_test(NAME diagnose_child COMMAND dg_child_test)
    add_test(NAME diagnose_report COMMAND dg_report_test "${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME diagnose_verdict COMMAND dg_verdict_test)
endif()

if(NOT TARGET ico_render OR NOT TARGET SDL3::SDL3)
    return()
endif()

# The program: its own main, the probes, the port's renderer and backends
# as the game links them, and the platform files whose readings it reports
# as the game makes them (the device access, the session's sockets, the
# video start, the end words)
add_executable(ico_pc_diagnose
               dg_main.c dg_system.c dg_probe_sys.c dg_probe_gfx.c dg_probe_card.c
               ${_dg_core}
               "${_dg_platform}/gpu_access_linux.c" "${_dg_platform}/start_guard.c"
               "${_dg_platform}/win_bridge.c"
               "${_dg_platform}/video_start.c" "${_dg_platform}/gfx_check.c"
               "${_dg_platform}/gfx_fill.c" "${_dg_platform}/gles_library.c")
target_include_directories(ico_pc_diagnose PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${_dg_platform}"
                           "${CMAKE_SOURCE_DIR}/port/render" "${CMAKE_SOURCE_DIR}/port/rhi"
                           "${CMAKE_BINARY_DIR}/generated")
target_compile_definitions(ico_pc_diagnose PRIVATE _GNU_SOURCE)
target_compile_options(ico_pc_diagnose PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(ico_pc_diagnose PRIVATE ico_render SDL3::SDL3 ${CMAKE_DL_LIBS})
# A hand-run stand-in for the game's window start on ChromeOS's Linux with
# the game's own route files (port/platform/test/card_route_live.c): for a
# replica without a disc; never a ctest, never packaged
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
    add_executable(card_route_live EXCLUDE_FROM_ALL
                   "${_dg_platform}/test/card_route_live.c" dg_child.c
                   "${_dg_platform}/card_route_host.c" "${_dg_platform}/card_route.c"
                   "${_dg_platform}/card_bridge.c" "${_dg_platform}/card_bridge_x.c"
                   "${_dg_platform}/win_frame.c" "${_dg_platform}/gpu_reach.c"
                   "${_dg_platform}/gfx_check.c" "${_dg_platform}/gfx_fill.c"
                   "${_dg_platform}/gles_library.c" "${_dg_platform}/gpu_access_linux.c" "${_dg_platform}/start_guard.c"
                   "${_dg_platform}/win_bridge.c" "${_dg_platform}/video_start.c")
    target_include_directories(card_route_live PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                               "${_dg_platform}" "${CMAKE_SOURCE_DIR}/port/render"
                               "${CMAKE_SOURCE_DIR}/port/rhi" "${CMAKE_SOURCE_DIR}/port/config"
                               "${CMAKE_BINARY_DIR}/generated")
    target_compile_definitions(card_route_live PRIVATE _GNU_SOURCE)
    target_compile_options(card_route_live PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(card_route_live PRIVATE ico_render SDL3::SDL3 ${CMAKE_DL_LIBS})
endif()
if(ICO_PACKAGE_GLIBC_FLOOR)
    # the floor's own twins in the program, as ico_pc has them (CMakeLists.txt)
    target_sources(ico_pc_diagnose PRIVATE "${_dg_platform}/glibc_floor.c")
    set_source_files_properties("${_dg_platform}/glibc_floor.c" TARGET_DIRECTORY ico_pc_diagnose
                                PROPERTIES COMPILE_DEFINITIONS ICO_GLIBC_FLOOR_OFF=1)
endif()
