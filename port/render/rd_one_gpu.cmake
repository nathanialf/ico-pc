# rd_one_gpu.cmake: one picture on the GPU at a time on the real Vulkan
# backend's two submission syncs (rd_submit_thread.h "one picture on the
# GPU at a time"), included at the end of port/render/CMakeLists.txt (a file
# of its own: that file is near the 256 KiB cap, tools/check_no_rom.sh).
#
# rd_one_gpu (test/rd_one_gpu.cmake, test/rd_one_gpu_test.c): the rule asked
# for by the tests' seam on lavapipe, its start line "on" with the timeline
# semaphore, and under ICO_VK_FAKE_API=1.1 (the fence sync) "asked for by
# ..., not possible on this driver: no timeline semaphore".  No device: SKIP.
add_executable(rd_one_gpu_test test/rd_one_gpu_test.c)
target_compile_options(rd_one_gpu_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_one_gpu_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                   "${CMAKE_SOURCE_DIR}/port/rhi"
                                                   "${CMAKE_CURRENT_SOURCE_DIR}/../shaders")
target_link_libraries(rd_one_gpu_test PRIVATE ico_render)
if(ICO_RUN_TESTS)
    add_test(NAME rd_one_gpu
             COMMAND "${CMAKE_COMMAND}" -DPROG=$<TARGET_FILE:rd_one_gpu_test>
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_one_gpu.cmake")
    set_tests_properties(rd_one_gpu PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 600)
    if(_env)
        set_tests_properties(rd_one_gpu PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()
