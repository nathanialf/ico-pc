# rd_present_scene.cmake: the present from SCENE (rd_present_scene.c,
# rd_present_scene.h; docs/port/RENDER_POST.md "The present from SCENE (off by
# default until measured)"), included from port/render/CMakeLists.txt after
# ico_render and rd_replay_tool (a file of its own: port/render/CMakeLists.txt
# is at the 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_present_scene.c rd_present_fold.c rd_present_fold_test.c
                                   rd_crack_end.c)

# rd_present_scene_test: CPU only (rd__init_record_only): the reduction's map
# at the corpus's settings (one SCENE texel a DISPLAY texel at a whole offset:
# the Pixel's x + 1; refused at 2x and at half height), the bound's model
# (one fold step between levels before or after the filter: at most one
# level), the predicate's reason for every reader, and the debt's verdict on
# recorded frames (play drops it, a keep frame and the held copy draw
# DISPLAY first, the still re-present keeps it)
add_executable(rd_present_scene_test test/rd_present_scene_test.c)
target_compile_options(rd_present_scene_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_present_scene_test PRIVATE "${CMAKE_SOURCE_DIR}/port/rhi"
                                                         "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_present_scene_test PRIVATE ico_render)

if(ICO_RUN_TESTS)
    add_test(NAME rd_present_scene COMMAND rd_present_scene_test)
endif()

# rd_present_scene_ab (test/rd_present_scene_ab.cmake): the fixtures of
# test/fixtures/lists/present_scene.txt (committed frames, rd_fixture.cmake,
# docs/port/TESTING_FIXTURES.md; a listed fixture that is absent fails)
# replayed by rd_replay_tool --pass-dump with ICO_RD_PRESENT_SCENE=0
# and =1 at the PowerVR phone's profile on lavapipe (2364x1080, full height,
# Full pixel, ICO_VK_FAKE_LIMITS=moltenvk, ICO_RD_VU_PREPASS=0), a 16:9
# desktop window (1920x1080) and Enhanced 2x 4:3: every target byte for byte
# (DISPLAY drawn on demand for its read), PRESENT within the derived bound
# (two levels a channel; the levels' counts printed), the reduction not drawn
# at the phone's setting (one pass fewer), kept at 2x with its reason; on the
# first fixture the readers: the CRT filter, FSR 1.0, the display layer (the
# test's upscaler), Downsampling and the effects depth keep it (each its
# reason, every target and PRESENT byte for byte), the mirror takes it; the
# presents from SCENE each fixture declares at the phone's setting (the path
# ran).  No device: SKIP (77).
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    set(_ps_env "")
    if(ICO_SANITIZE MATCHES "address")
        list(APPEND _ps_env "ASAN_OPTIONS=detect_leaks=0")
    endif()
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/present_scene_ab")
    add_test(NAME rd_present_scene_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/present_scene.txt"
                     "-DPY=${Python3_EXECUTABLE}"
                     "-DDIFF=${CMAKE_CURRENT_SOURCE_DIR}/test/png_level_diff.py"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/present_scene_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_present_scene_ab.cmake")
    set_tests_properties(rd_present_scene_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 5400)
    if(_ps_env)
        set_tests_properties(rd_present_scene_ab PROPERTIES ENVIRONMENT "${_ps_env}")
    endif()
    # rd_present_fold_ab and rd_present_fold_sabotage
    # (test/rd_present_fold_ab.cmake): the same fixtures replayed twice
    # (--repeat 2: the fold's self-test asked, then run) with
    # ICO_RD_PRESENT_FOLD=0 and =1 at the phone's and a desktop's exact
    # width: the presented picture byte for byte, the fold taken with one
    # pass fewer and less stored, some fixture with the open border's
    # strips; the sabotage (=sabotage) refused by the self-test, nothing
    # taken, the picture the off run's.  No device: SKIP (77).
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/present_fold_ab")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/present_fold_sabotage")
    add_test(NAME rd_present_fold_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/present_scene.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/present_fold_ab" -DSABOTAGE=0
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_present_fold_ab.cmake")
    set_tests_properties(rd_present_fold_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 3600)
    if(_ps_env)
        set_tests_properties(rd_present_fold_ab PROPERTIES ENVIRONMENT "${_ps_env}")
    endif()
    add_test(NAME rd_present_fold_sabotage
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/present_scene.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/present_fold_sabotage" -DSABOTAGE=1
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_present_fold_ab.cmake")
    set_tests_properties(rd_present_fold_sabotage PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 3600)
    if(_ps_env)
        set_tests_properties(rd_present_fold_sabotage PROPERTIES ENVIRONMENT "${_ps_env}")
    endif()
    # rd_crack_end_ab and rd_crack_end_sabotage (test/rd_crack_end_ab.cmake):
    # the same fixtures replayed three times (--repeat 3: the fold's self-test
    # asked, the fold taken, the crack fill owed at the end and taken) with
    # the present fold on and ICO_RD_CRACK_END=0, =1 and no fill at all at
    # the phone's and a desktop's exact width: tools/crack_end_ab.py counts
    # the pixels today's fill changed that the fill at the end left (0) and
    # those over 2 levels from today's (reported, with where); passes no
    # more than today's; the sabotage (=sabotage) refused by the self-test,
    # nothing taken, today's picture.  No device: SKIP (77).
    foreach(_ce ab sabotage)
        set(_ce_sab 0)
        if(_ce STREQUAL "sabotage")
            set(_ce_sab 1)
        endif()
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/crack_end_${_ce}")
        add_test(NAME rd_crack_end_${_ce}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/present_scene.txt"
                         "-DPY=${Python3_EXECUTABLE}"
                         "-DMEASURE=${CMAKE_SOURCE_DIR}/tools/crack_end_ab.py"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/crack_end_${_ce}" -DSABOTAGE=${_ce_sab}
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_crack_end_ab.cmake")
        set_tests_properties(rd_crack_end_${_ce} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 5400)
        if(_ps_env)
            set_tests_properties(rd_crack_end_${_ce} PROPERTIES ENVIRONMENT "${_ps_env}")
        endif()
    endforeach()
    # rd_present_scene_edges (test/rd_present_scene_edges.cmake): the fixtures
    # of test/fixtures/lists/present_scene_edges.txt at the owner's Pixel's
    # setting of release candidate 25 (SCENE 2366x1080 into 2364x1080 at
    # aspect 2.189, Full pixel, the turned twin of ICO_VK_FAKE_TRANSFORM=90),
    # presented with ICO_RD_PRESENT_SCENE=0 and =1 and no target read before
    # the present (the window's present from SCENE ran: its stats and line):
    # no column of the two pictures more than 2 levels apart, the edges'
    # columns printed.  No device: SKIP (77).
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/present_scene_edges")
    add_test(NAME rd_present_scene_edges
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/present_scene_edges.txt"
                     "-DPY=${Python3_EXECUTABLE}"
                     "-DDIFF=${CMAKE_CURRENT_SOURCE_DIR}/test/png_level_diff.py"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/present_scene_edges"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_present_scene_edges.cmake")
    set_tests_properties(rd_present_scene_edges PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 1800)
    if(_ps_env)
        set_tests_properties(rd_present_scene_edges PROPERTIES ENVIRONMENT "${_ps_env}")
    endif()
endif()
