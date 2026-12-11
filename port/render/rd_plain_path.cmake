# rd_plain_path.cmake: the plain path (rd_plain_eval.c, rd_plain_eval.h: the
# CPU's evaluation of the VU programs' vertices, a mirror of the shaders;
# rd_plain_tri.c, rd_plain_rule.c, rd_plain_corner.c: the triangle's record
# words, the region rule and the corner's outputs;
# rd_plain_draw.c, rd_plain_cpu.c: the draw, its workers and where they ran;
# rd_plain_ab.c, rd_plain_ab.h: the tests' check of it against the GPU's
# record; docs/port/PIPELINES.md, "The plain path"), included at the end of
# port/render/CMakeLists.txt (a file of its own: port/render/CMakeLists.txt
# is near the 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_plain_eval.c rd_plain_tri.c rd_plain_rule.c rd_plain_corner.c
                                   rd_plain_draw.c rd_plain_cpu.c
                                   rd_plain_ab.c)
# the shader's order, every product and sum on its own (ICO_SEMANTIC_OPTIONS
# says it for the whole library; said again for the files whose bits are
# the gate's)
set_source_files_properties(rd_plain_eval.c rd_plain_tri.c rd_plain_rule.c rd_plain_corner.c
                            PROPERTIES COMPILE_OPTIONS "-ffp-contract=off")

# rd_plain_eval (test/rd_plain_eval_test.c): the evaluator on the CPU alone:
# hand vectors whose bits are worked out in the comments (codes 32, 34 and
# 36), the record words' layout, the shaders' ftoi and divide at their
# edges (zero, denormal and negative w, NaN, saturation), the region bounds
# and the clip flags; against vu1_ref's card test (the same IEEE arithmetic:
# h and the region verdict bit for bit) and against vu1_ref's normal_c
# program (the PS2's divider: within vu1_test's bound, equal where ps2_div
# gives the IEEE quotient); the comparison's classes and the gate; the
# triangle's slots A and B (rd_plain_tri.c) on hand triangles; the region
# rule's cut path, the drop's fate, the tick cameras' slot C and the verdict
# (rd_plain_rule.c) on hand triangles; the corner the main vertex shader
# outputs (rd_plain_corner.c) on hand corners
add_executable(rd_plain_eval_test test/rd_plain_eval_test.c)
target_compile_options(rd_plain_eval_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_plain_eval_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                      "${CMAKE_SOURCE_DIR}/port/rhi"
                                                      "${CMAKE_SOURCE_DIR}/port/shaders"
                                                      "${CMAKE_SOURCE_DIR}/port/math")
target_link_libraries(rd_plain_eval_test PRIVATE ico_render ico_vu1_ref ico_math)
if(ICO_RUN_TESTS)
    add_test(NAME rd_plain_eval COMMAND rd_plain_eval_test)
endif()

# rd_plain_eval_ab (test/rd_plain_eval_ab.cmake): issue 179's Mali-G52
# frames as committed fixtures (test/fixtures/lists/plain_eval.txt) under the
# Arm fakes at the reporter's settings, the record by compute dispatches,
# ICO_RD_PLAIN_AB=1: every prelit vertex and triangle the pre-pass recorded
# evaluated on the CPU and compared with the record (the vertices, slots A
# and B) read back; the run's line printed a
# fixture (the differing words by field), the gate's verdict under
# RD_PLAIN_EXACT pass on every fixture, the vertices compared at least each
# fixture's plain_ab_vertices.  No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/plain_eval_ab")
    add_test(NAME rd_plain_eval_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/plain_eval.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/plain_eval_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_plain_eval_ab.cmake")
    set_tests_properties(rd_plain_eval_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600)
endif()

# rd_plain_draw_ab (test/rd_plain_draw_ab.cmake): the plain path's draw
# (rd_plain_draw.h, the tests' ICO_RD_PLAIN_DRAW=1: the recorded prelit mesh
# draws from the CPU's corners through plain_corner_vs) against the record
# path's (ICO_RD_PLAIN_DRAW=count) on the fixtures of
# test/fixtures/lists/plain_draw.txt under the Arm fakes: every target the same
# pixel for pixel (tools/png_dirs_diff.py), both paths' counts printed, the
# plain draws at least each fixture's plain_draws; a difference bisected to
# its first draw.  No device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND Python3_FOUND)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/plain_draw_ab")
    add_test(NAME rd_plain_draw_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/plain_draw.txt"
                     "-DPYTHON=${Python3_EXECUTABLE}"
                     "-DDIFF=${CMAKE_SOURCE_DIR}/tools/png_dirs_diff.py"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/plain_draw_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_plain_draw_ab.cmake")
    set_tests_properties(rd_plain_draw_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600)
endif()

# rd_plain_cost (test/rd_plain_cost.cmake, test/rd_plain_cost_test.c): the
# plain draw's CPU cost on one thread with lavapipe idle: each fixture of
# test/fixtures/lists/plain_cost.txt captured by one replay
# (ICO_RD_PLAIN_CAPTURE), then the workers' job over the captures 50 times:
# the cost a picture, a vertex, a kept triangle and a vertex by stage;
# the quickest repeat over 120 ns a vertex fails.  No device for the capture: SKIP.
add_executable(rd_plain_cost_test test/rd_plain_cost_test.c)
target_compile_options(rd_plain_cost_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_plain_cost_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rd_plain_cost_test PRIVATE ico_render)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/plain_cost")
    # the ceiling is a speed of optimised code: not held where the build is
    # instrumented and unoptimised (asan in main's CI of 2026-12-03: 287 to
    # 453 ns a vertex); the capture, the draws found and none failed still are
    set(_pc_ceiling 120)
    if(ICO_SANITIZE)
        set(_pc_ceiling 0)
    endif()
    add_test(NAME rd_plain_cost
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DCOST=$<TARGET_FILE:rd_plain_cost_test>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/plain_cost.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/plain_cost" -DCEILING=${_pc_ceiling}
                     -DREPEATS=50
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_plain_cost.cmake")
    set_tests_properties(rd_plain_cost PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 1800)
endif()

# rd_record_check_vk (test/rd_record_check_vk.cmake): the in-play record
# check (rd_plain_ab.h, a release candidate's default) on Vulkan under the
# validation layer in any build (ICO_RD_RECORD_CHECK=1) on the plain scene
# (lists/gles_record.txt): no validation error (its copies out of the VU
# record buffer need the copy source usage, rd_replay_vu.c recEnsure), a
# checked picture with every word the CPU's.  Only with the validation
# layer (without it the test would prove nothing).  No device: SKIP.
set(_rcv_env "")
set(_rcv_vvl "${ICO_DEPS_DIR}/vulkan-validation")
if(NOT WIN32 AND EXISTS "${_rcv_vvl}/VkLayer_khronos_validation.json")
    set(_rcv_env "VK_ADD_LAYER_PATH=${_rcv_vvl}" "VK_KHRONOS_VALIDATION_VALIDATE_SYNC=true"
                 "VK_KHRONOS_VALIDATION_SYNCVAL_SHADER_ACCESSES_HEURISTIC=true"
                 "ICO_VK_VALIDATION=1")
    if(ICO_SANITIZE MATCHES "address")
        list(APPEND _rcv_env "ASAN_OPTIONS=detect_leaks=0")
    endif()
endif()
if(ICO_RUN_TESTS AND TARGET rd_replay_tool AND _rcv_env)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/record_check_vk")
    add_test(NAME rd_record_check_vk
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool> "-DFIXTURES=${ICO_FIXTURE_DIR}"
                     "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/gles_record.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/record_check_vk" -DREPEAT=4
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_record_check_vk.cmake")
    set_tests_properties(rd_record_check_vk PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 300
                         LABELS render ENVIRONMENT "${_rcv_env}")
endif()
