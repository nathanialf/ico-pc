# rd_pp_judge.cmake: the VU pre-pass timed in play on a virtual graphics
# device (rd_pp_judge.c the judge, pure; rd_pp_judge_run.c the renderer's
# side; docs/port/PIPELINES.md, "The pre-pass timed in play"; issue 243),
# included from rd_ab.cmake; rd_held_make.c the pipelines made while a load
# holds the picture.
target_sources(ico_render PRIVATE rd_pp_judge.c rd_pp_judge_run.c rd_pp_ahead.c rd_held_make.c)

# rd_pp_judge (test/rd_pp_judge_test.c, CPU): made-up pictures through the
# judge: which form is kept, the lines, where nothing is timed
add_executable(rd_pp_judge_test test/rd_pp_judge_test.c rd_pp_judge.c rd_ab.c rd_held_make.c)
target_include_directories(rd_pp_judge_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rd_pp_judge_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(NOT WIN32)
    target_link_libraries(rd_pp_judge_test PRIVATE m)
endif()
add_executable(rd_held_make_test test/rd_held_make_test.c)
target_compile_options(rd_held_make_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_held_make_test PRIVATE "${CMAKE_SOURCE_DIR}/port/rhi"
                                                     "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_held_make_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_held_make_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_pp_judge COMMAND rd_pp_judge_test)
endif()

# On llvmpipe as a virtual graphics device (ICO_GL_FAKE_LATE_COMPILE_MS,
# OpenGL 4.3 without buffer storage, as rd_first_draw.cmake), the frames of
# test/fixtures/lists/pp_judge.txt:
#   rd_pp_judge_ab    every target byte for byte with the pre-pass and without it
#                     (0 passes)
#   rd_pp_judge_alt   and after replays with, without, without, with it in turn,
#                     the two without it recording no pass
#   rd_pp_judge_keys  every pipeline the frames draw with in the start-up set, the
#                     game's own start-up tests run first or not, and what the
#                     form with it asks for in the second set
#   rd_held_make      what neither set holds and the second set made while the
#                     picture is held, none between two pictures of play, also for
#                     a command left out so far and for another mesh
#   rd_pp_judge_same  the same switch on a device that is not virtual changes
#                     nothing: the pre-pass draws, no word of a timing
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND TARGET ico_rhi_opengl
   AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
    set(_pj_gl "ICO_RHI_BACKEND=opengl" "LIBGL_ALWAYS_SOFTWARE=1" "SDL_VIDEO_DRIVER=offscreen"
        "MESA_GL_VERSION_OVERRIDE=4.3" "MESA_GLSL_VERSION_OVERRIDE=430"
        "ICO_GL_EXPECT_CONTEXT=4.3" "ICO_GL_FAKE_NO_EXT=GL_ARB_buffer_storage")
    if(ICO_SANITIZE MATCHES "address")
        # Mesa keeps allocations past the context's end (port/rhi/CMakeLists.txt, rhi_gl)
        list(APPEND _pj_gl "ASAN_OPTIONS=detect_leaks=0")
    endif()
    set(_pj_in -DTOOL=$<TARGET_FILE:rd_replay_tool> -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
        "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
        "-DLIST=${ICO_FIXTURE_DIR}/lists/pp_judge.txt")
    foreach(_m ab alt same keys)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/pp_judge_${_m}")
        set(_pj_out "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/pp_judge_${_m}")
        set(_pj_a "ICO_RD_AB=on")
        set(_pj_ra "stats: VU pre-pass timed in play .off.: [1-9][0-9]* replays with it, 0 without")
        set(_pj_more -DFX_A=prepass_vertices)
        if(_m STREQUAL "ab")
            set(_pj_b "ICO_RD_AB=off")
            set(_pj_rb "stats: VU pre-pass on: 0 passes.*timed in play .off.: 0 replays with it, [1-9][0-9]* without[^\n]*recorded: 0 with it, 0 without")
        elseif(_m STREQUAL "alt")
            set(_pj_b "ICO_RD_AB=alt")
            set(_pj_rb "stats: VU pre-pass timed in play .off.: 2 replays with it, 2 without[^\n]*recorded: [1-9][0-9]* with it, 0 without")
            list(APPEND _pj_more "-DARGS=--repeat|4")
        else()
            set(_pj_b "ICO_RD_AB=off")
            set(_pj_ra "stats: VU pre-pass on: [1-9][0-9]* passes")
            set(_pj_rb "${_pj_ra}")
            list(APPEND _pj_more -DFX_B=prepass_vertices "-DFORBID_B=timed in play")
        endif()
        if(_m STREQUAL "keys")
            add_test(NAME rd_pp_judge_keys
                     COMMAND "${CMAKE_COMMAND}" ${_pj_in} "${_pj_out}"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_pp_judge_keys.cmake")
        else()
            add_test(NAME rd_pp_judge_${_m}
                     COMMAND "${CMAKE_COMMAND}" ${_pj_in} "${_pj_out}" -DNAME=rd_pp_judge_${_m}
                             ${_pj_more} "-DENV_A=${_pj_a}" "-DENV_B=${_pj_b}" "-DREQ_A=${_pj_ra}"
                             "-DREQ_B=${_pj_rb}"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_vu_env_ab.cmake")
        endif()
        set(_pj_env ${_pj_gl})
        if(NOT _m STREQUAL "same")
            list(APPEND _pj_env "ICO_GL_FAKE_LATE_COMPILE_MS=1")
        endif()
        set_tests_properties(rd_pp_judge_${_m} PROPERTIES LABELS "gl;gl43" TIMEOUT 900
            SKIP_REGULAR_EXPRESSION "SKIP:" ENVIRONMENT "${_pj_env}")
    endforeach()
    # rd_clock_step: the driver's clock steps back or ahead between pictures, on a
    # virtual device and on one with a driver of its own
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/clock_step")
    list(REMOVE_ITEM _pj_in "-DLIST=${ICO_FIXTURE_DIR}/lists/pp_judge.txt")
    add_test(NAME rd_clock_step
             COMMAND "${CMAKE_COMMAND}" ${_pj_in} "-DLIST=${ICO_FIXTURE_DIR}/lists/clock_step.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/clock_step"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_clock_step.cmake")
    set_tests_properties(rd_clock_step PROPERTIES LABELS "gl;gl43" TIMEOUT 300
        SKIP_REGULAR_EXPRESSION "SKIP:" ENVIRONMENT "${_pj_gl}")
    add_test(NAME rd_held_make COMMAND rd_held_make_test)
    set_tests_properties(rd_held_make PROPERTIES LABELS "gl;gl43" TIMEOUT 300 SKIP_RETURN_CODE 77
        ENVIRONMENT "${_pj_gl};ICO_GL_FAKE_LATE_COMPILE_MS=1")
endif()
