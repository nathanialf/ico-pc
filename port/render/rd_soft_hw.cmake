# rd_soft_hw.cmake: the softening's composite drawn by the lean sprite entry, sprite_reduce_ps
# (rd_soft_hw.c, rd_soft_hw.h; docs/port/RENDER_POST.md, "The softening's composite by the lean
# sprite entry"), included from rd_lamps.cmake after rd_reduce_hw.cmake.
#
# rd_soft_hw_test: the pure parts (CPU): the key's form and every field that refuses it, the held
# flags, the start-up set's twins, the note and the turn, the switch's words.
# rd_soft_hw_ab (test/rd_soft_hw_ab.cmake): the fixtures of test/fixtures/lists/soft_hw.txt with
# the composite by sprite_reduce_ps (ICO_RD_SOFT_HW=1) against sprite_ps (ICO_RD_SOFT_HW=0) at
# the Pixel 4 XL's Enhanced window, Original 1x, Enhanced 2x and without dual-source blending:
# every PNG byte for byte, the same draws and passes, the self-test passed, every composite draw
# by it; rd_soft_hw_sabotage the Pixel 4 XL's setting with and without dual-source blending, the
# self-test sabotaged (ICO_RD_SOFT_HW=sabotage): refused, the same bytes.  No device: SKIP.
target_sources(ico_render PRIVATE rd_soft_hw.c)

add_executable(rd_soft_hw_test test/rd_soft_hw_test.c)
target_compile_options(rd_soft_hw_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_soft_hw_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_soft_hw_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_soft_hw COMMAND rd_soft_hw_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_sh ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/soft_hw_${_sh}")
        set(_sh_sab "")
        if(_sh STREQUAL "sabotage")
            set(_sh_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_soft_hw_${_sh}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/soft_hw.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/soft_hw_${_sh}"
                         ${_sh_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_soft_hw_ab.cmake")
        set_tests_properties(rd_soft_hw_${_sh} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_soft_hw_${_sh} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
