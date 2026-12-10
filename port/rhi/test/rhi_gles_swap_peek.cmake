# rhi_gles_swap_peek: the release candidates' swap peek (ICO_RHI_GL_SWAP_PEEK,
# port/rhi/gl/gl_swapchain.c) on llvmpipe's OpenGL ES through rhi_gl_test's
# swapchain cell, with ICO_RHI_GL_SWAP_PEEK=6,0 (the first six presents):
# the six frames are cleared to (32 n + 16, 128, 240) for n = 0 to 5; the
# first three (before the cell's resize, which SDL's offscreen window does
# not follow in framebuffer 0) give that colour as their mean, their 64x36
# cells one luma each (0x6b for the first: (16 * 77 + 128 * 150 + 240 * 29)
# >> 8), and the steps from the present before and the one before it (10.0
# and 19.0 at the third: luma 107, 116, 126); every present has its line,
# the last ones' reads still in flight at the surface's end logged there.
# Nothing here skips: rhi_gl_test's 77 (no OpenGL ES device) fails, as
# rhi_gles itself does on such a host.
# -DTOOL=<rhi_gl_test>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
execute_process(COMMAND "${TOOL}" RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
set(all "${out}${err}")
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "rhi_gl_test exited ${rc}:\n${all}")
endif()
if(NOT all MATCHES "rhi_gl: swap peek: on \\(ICO_RHI_GL_SWAP_PEEK=6,0\\): the first 6 presents read")
  message(FATAL_ERROR "the swap peek was not on:\n${all}")
endif()
foreach(n 0 1 2 3 4 5)
  math(EXPR p "${n} + 1")
  math(EXPR r "32 * ${n} + 16")
  set(mean "${r},128,240")
  if(n GREATER 2)
    set(mean "[0-9]+,[0-9]+,[0-9]+")
  endif()
  if(NOT all MATCHES "rhi_gl: swap peek: present ${p} \\(window 1, ${p} of 6, [0-9.]+ ms after the present before\\): mean ${mean}; luma ([^;]*) \\(the mean over the cells\\); the same picture as the present before: ([a-z-]+); 64x36 luma: ([0-9a-f/]+)")
    message(FATAL_ERROR "no swap peek line for present ${p} with the mean ${mean}:\n${all}")
  endif()
  set(steps "${CMAKE_MATCH_1}")
  set(same "${CMAKE_MATCH_2}")
  set(cells "${CMAKE_MATCH_3}")
  string(LENGTH "${cells}" len)
  if(NOT len EQUAL 4643)
    message(FATAL_ERROR "present ${p}: ${len} characters of cells (64x36: 4643)")
  endif()
  string(SUBSTRING "${cells}" 0 2 first)
  string(REPLACE "${first}" "" rest "${cells}")
  string(REPLACE "/" "" rest "${rest}")
  if(n LESS 3 AND NOT rest STREQUAL "")
    message(FATAL_ERROR "present ${p}: the cells of a picture of one colour differ: ${cells}")
  endif()
  if(p EQUAL 1 AND (NOT first STREQUAL "6b" OR NOT same STREQUAL "-"))
    message(FATAL_ERROR "present 1: luma ${first} (6b), the same as before: ${same} (-)")
  endif()
  if(p GREATER 1 AND NOT same STREQUAL "no")
    message(FATAL_ERROR "present ${p}: the same picture as the present before: ${same} (no)")
  endif()
  if(p EQUAL 3 AND NOT steps STREQUAL "from the present before 10.0, from the one before it 19.0")
    message(FATAL_ERROR "present 3: luma ${steps} (from the present before 10.0, from the one "
                        "before it 19.0)")
  endif()
endforeach()
message(STATUS "rhi_gles_swap_peek: six presents read, each its frame's colour")
