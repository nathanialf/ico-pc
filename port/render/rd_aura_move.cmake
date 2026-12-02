# rd_aura_move.cmake: the aura's small passes drawn at the shadow break and its paste inside
# SCENE's open pass by the As blend (rd_aura_move.c, rd_aura_move.h; docs/port/RENDER_PERF.md,
# "The aura at the shadow break"), included from rd_lamps.cmake after rd_mblur_pass.cmake.
#
# rd_aura_move_test: the pure parts (CPU): the paste's reasons, the GS's floor against the
# blender models (every Cs, Cd and As up to 128 within one level, 0 and 128 exact), the feedback
# loop run on the CPU within the drift gate, the plan's walk on hand-built frames (moved; a
# depth write, the glow's WORK0, a mesh in the range, no resolve, the paste's state refused),
# the paste's pipeline (its key's blend state on an 8-bit blender model within one level; the
# key without its constant-lerp bit gives the phone's refused bytes), the 10 s line's text.
# rd_aura_move_ab (test/rd_aura_move_ab.cmake): the fixtures of
# test/fixtures/lists/aura_move.txt at the Pixel 4 XL's setting without the local read (one
# picture, the picture gate) and at 1x with --repeat 12 (the drift gate), ICO_RD_AURA_MOVE=1
# against =0; rd_aura_move_sabotage (ICO_RD_AURA_MOVE=sabotage): the self-test refuses and the
# pictures are byte for byte.  No device: SKIP.
target_sources(ico_render PRIVATE rd_aura_move.c)

add_executable(rd_aura_move_test test/rd_aura_move_test.c)
target_compile_options(rd_aura_move_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_aura_move_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                        "${CMAKE_SOURCE_DIR}/port/rhi"
                                                        "${CMAKE_SOURCE_DIR}/port/shaders"
                                                        "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_aura_move_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_aura_move_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_aura_move COMMAND rd_aura_move_test)
endif()

include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    foreach(_am ab sabotage)
        set(_am_sab "")
        if(_am STREQUAL "sabotage")
            set(_am_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_aura_move_${_am}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/aura_move.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/aura_move_${_am}"
                         "-DPYTHON=${Python3_EXECUTABLE}"
                         "-DDIFF=${CMAKE_SOURCE_DIR}/tools/png_dirs_diff.py"
                         "-DHEADER=${CMAKE_CURRENT_SOURCE_DIR}/rd_aura_move.h"
                         ${_am_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_aura_move_ab.cmake")
        set_tests_properties(rd_aura_move_${_am} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 7200)
        if(_dc_env)
            set_tests_properties(rd_aura_move_${_am} PROPERTIES ENVIRONMENT "${_dc_env}")
        endif()
    endforeach()
endif()
