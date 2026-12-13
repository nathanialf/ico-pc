# rd_flat_hw.cmake: an untextured screen draw (the pause menu's dim) drawn by its own entry,
# sprite_flat_ps (rd_flat_hw.c, rd_flat_hw.h; docs/port/RENDER_PERF.md, "Untextured screen draws
# by their own entry"), included from rd_lamps.cmake after rd_soft_hw.cmake.  _dc_env is
# rd_date_cut.cmake's validation layer env.
#
# rd_flat_hw_test: the pure parts (CPU): the key's form and every field that refuses it, the
# untextured and held flags, the twin, the start-up set's twins, the note and the turn, the loss
# ladder's rung, the switch's words.
# rd_flat_hw_ab (test/rd_flat_hw_ab.cmake): the paused fixtures of test/fixtures/lists/flat_hw.txt
# with the untextured screen draws by sprite_flat_ps (ICO_RD_FLAT_HW=1) against sprite_ps
# (ICO_RD_FLAT_HW=0) at the Pixel 4 XL's Enhanced window, Original 1x, Enhanced 2x and without
# dual-source blending: every PNG byte for byte, the same draws and passes, the self-test passed,
# every untextured draw seen drawn by it (the path ran); rd_flat_hw_sabotage the Pixel 4 XL's
# setting with and without dual-source blending, the self-test sabotaged
# (ICO_RD_FLAT_HW=sabotage): refused, the same bytes.  No device: SKIP.
# rd_flat_hw_row (test/rd_flat_hw_row.cmake): the rc bench's row of the entry over a refused
# self-test (rd_try_rows.h RD_TR_V125_FLAT_REFUSED, row _fh_row of the enum, which the script
# checks by the row's name): one play fixture at Original 1x, off, refused, and refused with the
# row in force: the row draws every untextured screen draw by the entry, the three arms' targets
# byte for byte.  No device: SKIP.
target_sources(ico_render PRIVATE rd_flat_hw.c)

add_executable(rd_flat_hw_test test/rd_flat_hw_test.c)
target_compile_options(rd_flat_hw_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_flat_hw_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_flat_hw_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_flat_hw COMMAND rd_flat_hw_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_fh ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/flat_hw_${_fh}")
        set(_fh_sab "")
        if(_fh STREQUAL "sabotage")
            set(_fh_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_flat_hw_${_fh}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/flat_hw.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/flat_hw_${_fh}"
                         ${_fh_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_flat_hw_ab.cmake")
        set_tests_properties(rd_flat_hw_${_fh} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_flat_hw_${_fh} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    set(_fh_row 19) # RD_TR_V125_FLAT_REFUSED (rd_try_rows.h)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/flat_hw_row")
    add_test(NAME rd_flat_hw_row
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/flat_hw_row" -DROW=${_fh_row}
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_flat_hw_row.cmake")
    set_tests_properties(rd_flat_hw_row PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 900)
    if(_dc_env)
        set_tests_properties(rd_flat_hw_row PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()
