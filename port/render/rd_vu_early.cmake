# rd_vu_early.cmake: the premultiplied VU passes with a discard drawn with early fragment tests where
# they write no depth and no stencil (rd_vu_early.c, rd_vu_early.h; docs/port/RENDER_PERF_2.md, "The
# premultiplied passes' depth test before their pixels"), included from rd_lamps.cmake after
# rd_vu_pm.cmake.
#
# rd_vu_early (rd_vu_early_test, no device): every premultiplied entry's twin (the nd forms refused,
# the s, a and b forms to the twin of the same factor, levels and form, and back), the Z write and
# the stencil refused in that order, the sabotage letting the Z write through and never the
# stencil, the hook before any self-test turning nothing, the names against the slots, the switch's
# words, vu_prelit.hlsl's attribute condition taking ICO_VU_EARLY.
# rd_vu_early_ab (test/rd_vu_early_ab.cmake, MODE=ab): the fixtures of
# test/fixtures/lists/vu_early.txt at the Pixel 4 XL's setting with the native draw, with and without
# dual-source blending, the premultiplied entries on (ICO_RD_VU_PM=1) in both runs,
# ICO_RD_VU_EARLY=1 against =0: the pictures byte for byte, passes through the twins above 0 over
# the list with dual-source blending (the path ran), none without it; rd_vu_early_selftest
# (MODE=selftest): both units =held under --game-selftests, the twins' self-test passed, the same
# bytes; rd_vu_early_selftest1x (MODE=selftest1x): the same at Original 1x with the lean entries off;
# rd_vu_early_sabotage (MODE=sabotage): refused, nothing through the twins, the same bytes (those
# three on the list's first fixture alone).
# No device: SKIP.
target_sources(ico_render PRIVATE rd_vu_early.c)

add_executable(rd_vu_early_test test/rd_vu_early_test.c)
target_compile_options(rd_vu_early_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_vu_early_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders"
                                                    "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_vu_early_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_vu_early_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_vu_early COMMAND rd_vu_early_test
                                      "${CMAKE_SOURCE_DIR}/port/shaders/vu_prelit.hlsl")
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_vez ab selftest selftest1x sabotage)
        add_test(NAME rd_vu_early_${_vez}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/vu_early.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/vu_early_${_vez}" -DMODE=${_vez}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_vu_early_ab.cmake")
        set_tests_properties(rd_vu_early_${_vez} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 3600)
        if(_dc_env)
            set_tests_properties(rd_vu_early_${_vez} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
