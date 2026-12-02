# rd_vtx_pos.cmake: the native draw's position-only stream and its grids'
# shared vertices (rd_vtx_pos.c, rd_vtx_pos_lay.c, rd_vtx_pos.h;
# docs/port/NATIVE_DRAW.md, "The position-only stream and the grids' shared
# vertices"), included at the end of rd_native.cmake (a file of its own:
# port/render/CMakeLists.txt is near the 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_vtx_pos.c rd_vtx_pos_lay.c)

# rd_vtx_pos_test: pure (no device): the layouts, the copy's words against
# the stream's where the shader reads them, the sabotage, the grids' shared
# list (every value a multiple of 4 naming its corner's own vertex, the
# smallest 8, a strip's vertices once), the bound range's rule, a mesh
# record's lists and copy and the ring's estimate, a draw's VuCB words, the
# decision and the counts' text.  rd_vtx_pos under ICO_RD_NATIVE_DRAW=1,
# rd_vtx_pos_off with ICO_RD_VTX_POS=0 too (none of it asked).
add_executable(rd_vtx_pos_test test/rd_vtx_pos_test.c)
target_compile_options(rd_vtx_pos_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_vtx_pos_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                   "${CMAKE_SOURCE_DIR}/port/rhi"
                                                   "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_vtx_pos_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_vtx_pos COMMAND rd_vtx_pos_test)
    set_tests_properties(rd_vtx_pos PROPERTIES ENVIRONMENT "ICO_RD_NATIVE_DRAW=1")
    add_test(NAME rd_vtx_pos_off COMMAND rd_vtx_pos_test)
    set_tests_properties(rd_vtx_pos_off PROPERTIES
                         ENVIRONMENT "ICO_RD_NATIVE_DRAW=1;ICO_RD_VTX_POS=0")
endif()

# rd_native_vtxpos_ab (test/rd_native_vtxpos_ab.cmake): the position-only
# stream and the grids' shared vertices against the whole vertex and each
# grid corner's own value (ICO_RD_VTX_POS=0) on the fixtures of
# test/fixtures/lists/vtx_pos.txt under the Arm fakes, with and without
# dual-source blending and the draw merge: every target byte for byte, the
# position stage's reads and the vertex invocations before and after, draws
# through the stream and grid draws through shared values over the list.
# rd_native_vtxpos_sabotage (test/rd_native_vtxpos_sabotage.cmake): their
# sabotage (ICO_RD_VTX_POS=sabotage) shows in SCENE.png on fx-mali-frame.
# rd_native_vtxpos_selftest (test/rd_native_vtxpos_selftest.cmake): their
# part of the native draw's start-up check on fx-mali-frame: passed forced,
# off for the run under its sabotage with the native draw on, off on a start
# after a lost one.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native_vtxpos_ab")
    add_test(NAME rd_native_vtxpos_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/vtx_pos.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/native_vtxpos_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_native_vtxpos_ab.cmake")
    set_tests_properties(rd_native_vtxpos_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native_vtxpos_sabotage")
    add_test(NAME rd_native_vtxpos_sabotage
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}" -DFIXTURE=fx-mali-frame
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/native_vtxpos_sabotage"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_native_vtxpos_sabotage.cmake")
    set_tests_properties(rd_native_vtxpos_sabotage PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 900)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native_vtxpos_selftest")
    add_test(NAME rd_native_vtxpos_selftest
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}" -DFIXTURE=fx-mali-frame
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/native_vtxpos_selftest"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_native_vtxpos_selftest.cmake")
    set_tests_properties(rd_native_vtxpos_selftest PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 1800)
endif()
