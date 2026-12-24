# rd_start_1x.cmake: what a device played at Original 1x does not pay for, included from
# rd_lamps.cmake after rd_zero_cut.cmake.
#
# rd_above1x_wait (test/rd_above1x_wait_test.c): a start at 1x keeps the pipelines of the units that
# draw only above 1x out of the start-up set and leaves their checks (rd_start_checks.c kAbove1x);
# the first change above 1x makes those pipelines and runs those checks before a replay draws; with
# ICO_RD_ABOVE1X_WAIT=0 (the tests' way) everything at the start, as before. No device: SKIP.
# rd_fades_fold_idle_ab (test/rd_fades_fold_idle_ab.cmake): the fades fold's steps of factor 0 left
# out of the reduction at scale 1 against the same steps run (ICO_RD_FOLD_IDLE=0), every target byte
# for byte. No device: SKIP.
# rd_check_apart, rd_compile_sum: the words of a failed self-test's two pictures (rd_check_apart.h)
# and of the compile time by shader (rd_compile_sum.h), CPU only.
target_sources(ico_render PRIVATE rd_check_apart.c rd_compile_sum.c)
foreach(_t check_apart compile_sum)
    add_executable(rd_${_t}_test test/rd_${_t}_test.c rd_${_t}.c)
    target_include_directories(rd_${_t}_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(rd_${_t}_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    if(UNIX)
        target_link_libraries(rd_${_t}_test PRIVATE m)
    endif()
    if(ICO_RUN_TESTS)
        add_test(NAME rd_${_t} COMMAND rd_${_t}_test)
    endif()
endforeach()

add_executable(rd_above1x_wait_test test/rd_above1x_wait_test.c)
target_compile_options(rd_above1x_wait_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_above1x_wait_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                        "${CMAKE_SOURCE_DIR}/port/rhi"
                                                        "${CMAKE_SOURCE_DIR}/port/shaders"
                                                        "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_above1x_wait_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_above1x_wait_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS)
    add_test(NAME rd_above1x_wait COMMAND rd_above1x_wait_test)
    set_tests_properties(rd_above1x_wait PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
    if(_dc_env)
        set_tests_properties(rd_above1x_wait PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    add_test(NAME rd_fades_fold_idle_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/fades_fold_idle.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/fades_fold_idle_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_fades_fold_idle_ab.cmake")
    set_tests_properties(rd_fades_fold_idle_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 600)
    if(_dc_env)
        set_tests_properties(rd_fades_fold_idle_ab PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()
