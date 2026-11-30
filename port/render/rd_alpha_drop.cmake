# rd_alpha_drop.cmake: the shadow composites' alpha passes not drawn where SCENE's alpha is
# written again before anything reads it (rd_alpha_drop.c, rd_alpha_drop.h; docs/port/
# RENDER_PERF.md, "The composites' alpha passes not drawn"), included from rd_const_spec.cmake.
# _dc_env is rd_date_cut.cmake's validation layer env.
target_sources(ico_render PRIVATE rd_alpha_drop.c)

# rd_alpha_drop_test: the pure parts (CPU): each command's effect on SCENE's alpha (the
# overwrite and each of its conditions, the top-bit readers, the readers with their reasons),
# the composite's top-bit form, the proof's state machine, the switch's words
add_executable(rd_alpha_drop_test test/rd_alpha_drop_test.c)
target_compile_options(rd_alpha_drop_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_alpha_drop_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                      "${CMAKE_SOURCE_DIR}/port/rhi"
                                                      "${CMAKE_SOURCE_DIR}/port/shaders"
                                                      "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_alpha_drop_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_alpha_drop COMMAND rd_alpha_drop_test)
endif()

# rd_alpha_drop_ab (test/rd_alpha_drop_ab.cmake): the fixtures of
# test/fixtures/lists/alpha_drop.txt under the Mali fakes at 1x into 1612x720,
# ICO_RD_ALPHA_DROP=0 against =1, the whole frame and the frame cut after list 3 (lists 4 to 12
# NOPs, so nothing writes SCENE's alpha again and the end-of-frame SCENE holds it): every PNG
# byte for byte, the draws fewer by exactly the alpha passes not drawn, the cut frame's every
# composite refused with "no overwrite before the replay's end", each fixture's declared
# counts (the drops, the fog's refusals), and with the one-pass blend on (ICO_RD_ONEPASS=plain)
# no drop where it took the pair; rd_alpha_drop_sabotage (ICO_RD_ALPHA_DROP=sabotage, the cut
# frame: every refused alpha pass not drawn): SCENE differs on every fixture with a volume.
# No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    foreach(_ad ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/alpha_drop_${_ad}")
        set(_ad_sab "")
        if(_ad STREQUAL "sabotage")
            set(_ad_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_alpha_drop_${_ad}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/alpha_drop.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/alpha_drop_${_ad}"
                         ${_ad_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_alpha_drop_ab.cmake")
        set_tests_properties(rd_alpha_drop_${_ad} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 14400)
        if(_dc_env)
            set_tests_properties(rd_alpha_drop_${_ad} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
