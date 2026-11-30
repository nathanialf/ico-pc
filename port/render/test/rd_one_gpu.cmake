# rd_one_gpu: one picture on the GPU at a time asked for on lavapipe's real
# Vulkan backend (test/rd_one_gpu_test.c; rd_submit_thread.c, its start
# line), run twice:
#   timeline  as the driver is (the timeline semaphore, the frame slots
#             apart): in force, the line "submit thread: one picture on the
#             GPU at a time: on (a test's choice ...)"
#   fences    under ICO_VK_FAKE_API=1.1 (a Vulkan 1.1 driver without
#             timeline semaphores: the fence sync, port/rhi/vk/vk_sync.c):
#             not in force, the line "submit thread: one picture on the GPU
#             at a time: asked for by a test's choice (...), not possible on
#             this driver: no timeline semaphore (the fence sync ...", no
#             "on" line, and the backend's own line "submission sync: a ring
#             of N fences" (the fake took)
# No device (77): SKIP.
# -DPROG=<rd_one_gpu_test>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
foreach(mode timeline fences)
  if(mode STREQUAL "fences")
    set(api ICO_VK_FAKE_API=1.1)
  else()
    set(api ICO_VK_FAKE_API=)
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${api} "${PROG}"
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${out}${err}")
    return()
  endif()
  set(all "${out}${err}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${mode}: the program exited ${rc}:\n${all}")
  endif()
  if(NOT all MATCHES "rd_one_gpu: the renderer's own thread on; one picture on the GPU at a time in force ([01]); the backend's progress read ([01]), frame slots apart ([01])")
    message(FATAL_ERROR "${mode}: no start found (the renderer's own thread not on):\n${all}")
  endif()
  set(inForce ${CMAKE_MATCH_1})
  set(read ${CMAKE_MATCH_2})
  set(apart ${CMAKE_MATCH_3})
  message(STATUS "${mode}: in force ${inForce}, progress read ${read}, slots apart ${apart}")
  set(onRe "submit thread: one picture on the GPU at a time: on \\(a test's choice")
  set(noRe "submit thread: one picture on the GPU at a time: asked for by a test's choice \\(rd__submit_test_one_at_a_time\\), not possible ([a-z ]+): ([^\n]*)")
  if(mode STREQUAL "timeline")
    if(NOT inForce EQUAL 1 OR NOT read EQUAL 1 OR NOT apart EQUAL 1 OR NOT all MATCHES "${onRe}" OR
       all MATCHES "${noRe}")
      message(FATAL_ERROR "timeline: one at a time not in force, or its line not \"on\":\n${all}")
    endif()
  else()
    if(NOT all MATCHES "submission sync: a ring of [0-9]+ fences \\(no timeline semaphores")
      message(FATAL_ERROR "fences: ICO_VK_FAKE_API=1.1 did not give the fence sync:\n${all}")
    endif()
    if(NOT all MATCHES "${noRe}")
      message(FATAL_ERROR "fences: no line saying one at a time is not possible:\n${all}")
    endif()
    set(where "${CMAKE_MATCH_1}")
    set(why "${CMAKE_MATCH_2}")
    if(NOT inForce EQUAL 0 OR NOT read EQUAL 0 OR NOT where STREQUAL "on this driver" OR
       NOT why MATCHES "^no timeline semaphore \\(the fence sync" OR all MATCHES "${onRe}")
      message(FATAL_ERROR "fences: in force ${inForce} (0 wanted), progress read ${read}, \"not "
                          "possible ${where}: ${why}\" (on this driver: no timeline semaphore "
                          "wanted), or an \"on\" line:\n${all}")
    endif()
  endif()
endforeach()
