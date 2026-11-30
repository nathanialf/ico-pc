# rd_drawjoin.cmake: the draw joins (rd_drawjoin.h: the two-pass runs drawn
# pass by pass, the counts of the descriptor sets bound together and of what
# dynamic depth state and bind groups kept across pictures would reach; the
# sets bound together themselves in port/rhi/vk/vk_cmd.c, their switch in
# port/rhi/rhi_bind_cache.c), included near the end of
# port/render/CMakeLists.txt (a file of its own: port/render/CMakeLists.txt is
# near the 256 KiB cap, tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_drawjoin.c)

# rd_drawjoin_test (test/rd_drawjoin_test.c, CPU only): the switch's choice
# from the environment (the loss ladder's and the A/B's words), the Vulkan
# sets' switch and the bench's force, the 10 s clause and the stats line to
# the byte, the depth-state-only pipeline changes and the bind groups made
# alike counted, the block's sums
add_executable(rd_drawjoin_test test/rd_drawjoin_test.c)
target_include_directories(rd_drawjoin_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                    "${CMAKE_SOURCE_DIR}/port/rhi"
                                                    "${CMAKE_SOURCE_DIR}/port/shaders")
target_compile_options(rd_drawjoin_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(rd_drawjoin_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_drawjoin_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_drawjoin COMMAND rd_drawjoin_test)
    # the start's choices read from the environment: none of the switches set
    set_tests_properties(rd_drawjoin PROPERTIES ENVIRONMENT
                         "ICO_RD_PASS_JOIN=;ICO_RHI_BIND_JOIN=;ICO_LOSS_ROW=")
endif()

# rd_drawjoin_ab (test/rd_drawjoin_ab.cmake): every fixture of
# test/fixtures/lists/drawjoin.txt (the Mali-G52 reporters' frames; a listed
# fixture that is absent fails) under the Mali's class without dual-source
# blending, with every state in the pipeline keys and with lavapipe's
# dynamic state: each run's two passes together and a call a set
# (ICO_RD_PASS_JOIN=0 ICO_RHI_BIND_JOIN=0) against both joins on, every
# target byte for byte, the same draws, arm 0's pipeline binds less arm 1's
# the count the joins say they left out; the two mutations (the first held
# alpha pass dropped, slot 0's offsets as 0 in a call of two sets) each
# caught on a fixture; the loss ladder (ICO_LOSS_ROW=1) turning both off;
# runs joined and sets bound together over the list (the paths ran).  No
# device: SKIP.
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/drawjoin_ab")
    add_test(NAME rd_drawjoin_ab
             COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                     -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                     "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                     "-DLIST=${ICO_FIXTURE_DIR}/lists/drawjoin.txt"
                     "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/drawjoin_ab"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_drawjoin_ab.cmake")
    set_tests_properties(rd_drawjoin_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 1800)
    if(ICO_SANITIZE MATCHES "address")
        set_tests_properties(rd_drawjoin_ab PROPERTIES ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0")
    endif()
endif()
