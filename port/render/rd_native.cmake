# rd_native.cmake: the native draw of the world meshes (rd_native.c,
# rd_native.h: a prelit mesh command's draws from the mesh's own stream and
# list through vu_native_prelit_vs and the pixel shaders' no-planes builds,
# behind the tests' ICO_RD_NATIVE_DRAW; docs/port/PIPELINES.md, "The native
# draw"), included at the end of port/render/CMakeLists.txt (a file of its
# own: port/render/CMakeLists.txt is near the 256 KiB cap,
# tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_native.c rd_native_bench.c rd_native_selftest.c
                                   rd_vu_native_arm.c)

# rd_native_proof (test/rd_native_proof_test.c): the native draw's CPU side
# alone: the region proof on hand boxes and its soundness on random cameras
# and boxes against the shader's float region test, the pixel shaders'
# no-planes builds, the refusals' names
add_executable(rd_native_proof_test test/rd_native_proof_test.c)
target_compile_options(rd_native_proof_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_native_proof_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../shaders")
target_link_libraries(rd_native_proof_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_native_proof COMMAND rd_native_proof_test)
endif()

# rd_native_ab (test/rd_native_ab.cmake): the native draw (ICO_RD_NATIVE_DRAW=1)
# against the reference path (ICO_RD_NATIVE_DRAW=count) on the fixtures of
# test/fixtures/lists/native_draw.txt under the Arm fakes: every target within
# the gate (rd_native.h RD_NATIVE_GATE_*, tools/png_dirs_diff.py --gate), both
# paths' counts printed, the native draws at least each fixture's
# native_draws; a failure bisected to its first draw.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native_ab")
    add_test(NAME rd_native_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/native_draw.txt"
                     "-DHEADER=${CMAKE_CURRENT_SOURCE_DIR}/rd_native.h"
                     "-DPYTHON=${Python3_EXECUTABLE}"
                     "-DDIFF=${CMAKE_SOURCE_DIR}/tools/png_dirs_diff.py"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/native_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_native_ab.cmake")
    set_tests_properties(rd_native_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600)
endif()

# rd_native_modes (test/rd_native_modes.cmake): the native draw against the
# reference path in the modes rd_native_ab's single replays do not draw: the
# in-between pictures of two two-tick fixture pairs at alpha 0.25, 0.5 and
# 0.75, the motion blur (Original and Smooth) and the velocity pass after the
# tick before, the Enhanced preset at 2x and 3x and Full pixel; every target
# within the gate, no late refusal.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native_modes")
    add_test(NAME rd_native_modes
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DHEADER=${CMAKE_CURRENT_SOURCE_DIR}/rd_native.h"
                     "-DPYTHON=${Python3_EXECUTABLE}"
                     "-DDIFF=${CMAKE_SOURCE_DIR}/tools/png_dirs_diff.py"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/native_modes"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_native_modes.cmake")
    set_tests_properties(rd_native_modes PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600)
endif()

# rd_native_selftest (test/rd_native_selftest.cmake): the native draw's own
# start-up check through rd_replay_tool --game-selftests on fx-mali-frame:
# passing forced (ICO_RD_NATIVE_DRAW=1) and held (=held), the frame drawn
# natively after it, and the sabotage's failed gate turning only the native
# path off.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native_selftest")
    add_test(NAME rd_native_selftest
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}" -DFIXTURE=fx-mali-frame
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/native_selftest"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_native_selftest.cmake")
    set_tests_properties(rd_native_selftest PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 1800)
endif()
