# rd_native.cmake: the native draw of the world meshes (rd_native.c,
# rd_native.h: a prelit mesh command's draws from the mesh's own stream and
# list through vu_native_prelit_vs and the pixel shaders' no-planes builds,
# behind the tests' ICO_RD_NATIVE_DRAW; docs/port/PIPELINES.md, "The native
# draw"), included at the end of port/render/CMakeLists.txt (a file of its
# own: port/render/CMakeLists.txt is near the 256 KiB cap,
# tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_native.c rd_native_bench.c rd_native_selftest.c
                                   rd_vu_native_arm.c rd_arena_guard.c rd_native_share.c
                                   rd_native_round.c)

# rd_arena_guard (test/rd_arena_guard_test.c): no write into a mesh range an
# unfinished picture may read (rd_arena_guard.h), with the native draw on:
# the in-between pictures with the renderer's own thread, every copy into the
# arena against the ranges the replays not yet past their frame slot's fence
# drew (none), and the fault model (the picture before drawn after the next
# one's copies: the same bytes); rd_arena_guard_inplace the same under the
# tests' ICO_RD_ARENA_IN_PLACE=1 (the old in-place write: the overlap seen,
# the fault model's picture outside the gate).  No device: skipped (77).
add_executable(rd_arena_guard_test test/rd_arena_guard_test.c)
target_compile_options(rd_arena_guard_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_arena_guard_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                       "${CMAKE_SOURCE_DIR}/port/rhi"
                                                       "${CMAKE_CURRENT_SOURCE_DIR}/../shaders")
target_link_libraries(rd_arena_guard_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_arena_guard COMMAND rd_arena_guard_test)
    set_tests_properties(rd_arena_guard PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600
                         ENVIRONMENT "ICO_RD_NATIVE_DRAW=1")
    add_test(NAME rd_arena_guard_inplace COMMAND rd_arena_guard_test)
    set_tests_properties(rd_arena_guard_inplace PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600
                         ENVIRONMENT "ICO_RD_NATIVE_DRAW=1;ICO_RD_ARENA_IN_PLACE=1")
    if(ICO_SANITIZE MATCHES "address")
        # lavapipe's own threads' blocks at exit (4 of 56 bytes, none of the
        # port's frames; main's CI of 2026-12-03 on rd_arena_guard, not on
        # rd_arena_guard_inplace in the same run): as rd_vu_audit
        set_property(TEST rd_arena_guard rd_arena_guard_inplace APPEND PROPERTY ENVIRONMENT
                     "ASAN_OPTIONS=detect_leaks=0")
    endif()
endif()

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

# rd_native_round (test/rd_native_round_test.c): the blend's rounding
# (rd_native_round.h) alone, no device: the judge on each kind's values, the
# HD 2500's and the Adreno's logged tint cells and a blender of 8-bit
# products; the lerp's values and the order cases' bounds in every pair of
# kinds against a brute force (the inputs the gate's levels apart: 48 down,
# 49 to nearest, 50 within a level), the hand-worked cases, the margin to a
# real blend-order fault, the bounds never under the GS arithmetic's, the
# read the same at nine target sizes; code 36's cut rule a bound in every
# kind; the tests' fake's words and the lines' words.
add_executable(rd_native_round_test test/rd_native_round_test.c)
target_compile_options(rd_native_round_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_native_round_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rd_native_round_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_native_round COMMAND rd_native_round_test)
endif()

# rd_native_round_selftest (test/rd_native_round_selftest.cmake): the blend's
# rounding in the native draw's start-up check on fx-mali-frame: lavapipe's
# own measured (with and without dual-source blending: to nearest or within a
# level, bound 49 or 50, passed), a fake device rounding down, the kinds
# swapped, a blend of neither kind and a rounding not measured (bounds 48
# and 192 each, passed): every run passed as under the GS arithmetic's
# bounds alone.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native_round_selftest")
    add_test(NAME rd_native_round_selftest
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}" -DFIXTURE=fx-mali-frame
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/native_round_selftest"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_native_round_selftest.cmake")
    set_tests_properties(rd_native_round_selftest PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                         TIMEOUT 1800)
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

# rd_native_share_ab (test/rd_native_share_ab.cmake): the native draw's shared
# vertices of the skinned and later-marked meshes (rd_native_share.h) against
# each corner's own value (ICO_RD_NATIVE_SHARE=0) on the fixtures of
# test/fixtures/lists/native_share.txt under the Arm fakes, with and without
# dual-source blending and the draw merge: every target byte for byte, the
# vertex invocations at most and, where a draw took them, below the own
# values', skinned draws through them over the list.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/native_share_ab")
    add_test(NAME rd_native_share_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/native_share.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/native_share_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_native_share_ab.cmake")
    set_tests_properties(rd_native_share_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600)
endif()

# rd_native_modes (test/rd_native_modes.cmake): the native draw against the
# reference path in the modes rd_native_ab's single replays do not draw: the
# in-between pictures of two two-tick fixture pairs at alpha 0.25 and 0.75
# (0.5 under the Mali blend), the motion blur (Original and Smooth) and the
# velocity pass after the tick before, the Enhanced preset at 2x and Full
# pixel; every target within the gate, no late refusal.  No device: SKIP.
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

# the position-only stream and the grids' shared vertices (rd_vtx_pos.h)
include(rd_vtx_pos.cmake)
