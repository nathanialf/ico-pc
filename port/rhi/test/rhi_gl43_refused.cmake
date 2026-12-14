# rhi_gl43_refused.cmake: rhi_gl_gl43_no_clip_control's check
# (port/rhi/CMakeLists.txt).  rhi_gl_test on llvmpipe held to OpenGL 4.3
# (MESA_GL_VERSION_OVERRIDE=4.3) with GL_ARB_clip_control hidden from the
# backend's list (ICO_GL_FAKE_NO_EXT): the start is refused naming the
# extension, so the program finds no OpenGL device and exits 77.  Exit 77
# and the line below, or the test fails; nothing here skips.
#   -DTOOL=<rhi_gl_test>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
execute_process(COMMAND "${TOOL}" RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
set(text "${out}\n${err}")
set(failures 0)
if(NOT rc EQUAL 77)
  message(SEND_ERROR "rhi_gl43_refused: exit ${rc}, not 77 (the start was not refused)")
  math(EXPR failures "${failures} + 1")
endif()
set(re "rhi_gl: OpenGL 4\\.3 context: refused: the driver lacks GL_ARB_clip_control")
if(NOT text MATCHES "${re}")
  message(SEND_ERROR "rhi_gl43_refused: no line matching ${re}")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rhi_gl43_refused: ${failures} failures; the program's output:\n${text}")
endif()
message(STATUS "rhi_gl43_refused: refused at OpenGL 4.3, naming GL_ARB_clip_control")
