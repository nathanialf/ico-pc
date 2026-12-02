# rd_onepass_screen.cmake: the screen draws' and the fog's pairs in one pass
# (rd_onepass_screen.c, rd_onepass_screen.h) and the two-pass blend's counts
# (rd_nodual_count.c, rd_nodual_count.h; docs/port/PIPELINES.md, "The one-pass
# blend"; docs/port/RENDER_PERF_2.md, "The scene without dual-source blending on the
# bench"), included from rd_onepass.cmake after the composites' (a file of its own:
# port/render/CMakeLists.txt is near the 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_onepass_screen.c rd_nodual_count.c rd_onepass_check.c)

# rd_onepass_screen_test (test/rd_onepass_screen_test.c, CPU): the entries whose
# alpha is As; a screen sprite's LERP As pair as the planner and
# rd__expand_no_dual make it without dual-source blending taken at As 0..128
# and each refusal alone (As above 128, FBA, PABE, a FIX factor, Z GREATER
# with Z write, two samples, the blend not in use, a lean entry, its
# pipeline not made, the judge's off arm, a coverage entry); the fog's As
# bound over gs_fog_channel and the texture function, enumerated; the
# counts' roles and forms; the words; without a device the take leaves a
# pair as it is
add_executable(rd_onepass_screen_test test/rd_onepass_screen_test.c)
target_include_directories(rd_onepass_screen_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                          "${CMAKE_SOURCE_DIR}/port/rhi"
                                                          "${CMAKE_SOURCE_DIR}/port/shaders"
                                                          "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(rd_onepass_screen_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(rd_onepass_screen_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_onepass_screen_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_onepass_screen COMMAND rd_onepass_screen_test)
endif()

# rd_onepass_screen_ab (test/rd_onepass_screen_ab.cmake): the fixtures of
# test/fixtures/lists/comp_spec.txt without dual-source blending at 1x presented
# at 1612x720, at the Mali reporter's class (the fog from its copy) and at the
# PowerVR phone's with the local read (the fog inside SCENE's pass), the
# one-pass blend on without its check (ICO_RD_ONEPASS=plain) in both arms, the
# screen draws' and the fog's pairs taken against left in two passes
# (ICO_RD_ONEPASS_SCREEN=0), each on the whole frame and on the frame cut after
# list 4 (--nop on lists 5 to 12, so SCENE.png shows the fog's stored alpha):
# every PNG byte for byte, the same passes and traffic, the alpha passes fewer
# by 1 to the pairs taken, and over the list at least one pair taken at each
# setting and frame; rd_onepass_screen_sabotage (ICO_RD_ONEPASS_SABOTAGE=screen
# in arm 1: the taken pair's alpha f/128), on the cut frame alone: some PNG
# differs on some fixture at each setting.  No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    set(_ops_env "")
    if(ICO_SANITIZE MATCHES "address")
        list(APPEND _ops_env "ASAN_OPTIONS=detect_leaks=0")
    endif()
    foreach(_ops ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/onepass_screen_${_ops}")
        set(_ops_sab "")
        if(_ops STREQUAL "sabotage")
            set(_ops_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_onepass_screen_${_ops}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/comp_spec.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/onepass_screen_${_ops}"
                         ${_ops_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_onepass_screen_ab.cmake")
        set_tests_properties(rd_onepass_screen_${_ops} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 7200)
        if(_ops_env)
            set_tests_properties(rd_onepass_screen_${_ops} PROPERTIES ENVIRONMENT "${_ops_env}")
        endif()
    endforeach()
endif()

# rd_onepass_check_ab, rd_onepass_check_sabotage (test/rd_onepass_check_ab.cmake): the one-pass
# blend's device check of the screen draws' and the fog's pairs (rd_onepass_check.c, its start-up
# check RD_CHECK_ONEPASS_SCREEN) under --game-selftests at the Mali reporter's class on the first
# fixture of test/fixtures/lists/comp_spec.txt: both arms "the same bytes" with pairs in one pass
# and their control differing, "in use", the picture the same as with the pairs left two-pass
# (ICO_RD_ONEPASS_SCREEN=0), no more draws or passes; _sabotage (ICO_RD_ONEPASS_SABOTAGE=screen):
# both arms "failed", two-pass for the run, no pair in one pass in play, the same picture.  No
# device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_opk ab sabotage)
        add_test(NAME rd_onepass_check_${_opk}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/comp_spec.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/onepass_check_${_opk}" -DMODE=${_opk}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_onepass_check_ab.cmake")
        set_tests_properties(rd_onepass_check_${_opk} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_ops_env)
            set_tests_properties(rd_onepass_check_${_opk} PROPERTIES ENVIRONMENT "${_ops_env}")
        endif()
    endforeach()
endif()
