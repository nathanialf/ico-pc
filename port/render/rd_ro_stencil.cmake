# rd_ro_stencil.cmake: SCENE's read-only pass leaves its stencil untouched (rd_ro_stencil.c,
# rd_ro_stencil.h; docs/port/RENDER_PERF_3.md, "The shadow break's stencil"), included from
# rd_fog_early.cmake (the read-only pass is rd_fog_ro.c's).
#
# rd_ro_stencil_test (rd_ro_stencil): the rule (rd__ro_stencil_rule) against a model of the
# stencil's users (the shadow window's volumes and resolve, DATE's bit, the shadow tiles' marks)
# over 20000 synthetic frames: no pass left untouched holds a draw with a stencil mode, some
# passes left untouched, none without the load op or off, and the sabotage twin (a live window
# untouched too) caught; the form's table (the load op NONE, else the layout, ICO_RD_RO_STENCIL=
# layout the layout alone), the guard's truth table and the why texts.
target_sources(ico_render PRIVATE rd_ro_stencil.c)

add_executable(rd_ro_stencil_test test/rd_ro_stencil_test.c)
target_compile_options(rd_ro_stencil_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_ro_stencil_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                     "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders"
                                                     "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_ro_stencil_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_ro_stencil_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_ro_stencil COMMAND rd_ro_stencil_test)
endif()

# rd_ro_stencil_ab (test/rd_ro_stencil_ab.cmake): the fixtures of test/fixtures/lists/ro_stencil.txt
# at the Pixel 4 XL's setting on the VkRenderPass path (the phone's), the fog read in place,
# ICO_RD_RO_STENCIL=0 against the default (the load op NONE) and against ICO_RD_RO_STENCIL=layout
# (the Vulkan 1.1 form the phone takes, forced): every target byte for byte, the same passes and
# draws, no guard hit, and at each setting at least one read-only pass with its stencil not loaded
# in each form.  No device, or a device with neither form: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/ro_stencil_ab")
    add_test(NAME rd_ro_stencil_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/ro_stencil.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/ro_stencil_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_ro_stencil_ab.cmake")
    set_tests_properties(rd_ro_stencil_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 600)
    if(_dc_env)
        set_tests_properties(rd_ro_stencil_ab PROPERTIES ENVIRONMENT "${_dc_env}")
    endif()
endif()
