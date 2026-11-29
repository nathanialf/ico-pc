# rhi_gl42_refused.cmake: rhi_gl_gl42_refused's check (port/rhi/CMakeLists.txt).
# rhi_gl_test on llvmpipe held to OpenGL 4.2 (MESA_GL_VERSION_OVERRIDE=4.2,
# MESA_GLSL_VERSION_OVERRIDE=420) with ARB_shader_storage_buffer_object
# masked (MESA_EXTENSION_OVERRIDE=-GL_ARB_shader_storage_buffer_object): the
# 4.2 context is made after the 4.3 request is refused, and the start is
# refused naming the missing extension, so the program finds no OpenGL
# device and exits 77.  Exit 77 and every line below, or the test fails;
# nothing here skips.
#   -DTOOL=<rhi_gl_test>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
execute_process(COMMAND "${TOOL}" RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
set(text "${out}\n${err}")
set(failures 0)
if(NOT rc EQUAL 77)
  message(SEND_ERROR "rhi_gl42_refused: exit ${rc}, not 77 (the start was not refused)")
  math(EXPR failures "${failures} + 1")
endif()
foreach(re
        "rhi_gl: no OpenGL 4\\.3 core context \\([^\n]*\\); asking for an OpenGL 4\\.2 core context"
        "rhi_gl: driver: OpenGL version \"4\\.2[^\n]*; context made: OpenGL 4\\.2 core \\(asked for 4\\.3 core, refused, then 4\\.2 core\\)"
        "rhi_gl: OpenGL 4\\.2 context: refused: the driver lacks [1-9][0-9]* of the extensions the game takes there in place of OpenGL 4\\.3: [^\n]*GL_ARB_shader_storage_buffer_object \\(storage buffers")
  if(NOT text MATCHES "${re}")
    message(SEND_ERROR "rhi_gl42_refused: no line matching ${re}")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(text MATCHES "rhi_gl: OpenGL 4\\.2 context: taken from extensions")
  message(SEND_ERROR "rhi_gl42_refused: the 4.2 context was accepted")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rhi_gl42_refused: ${failures} failures; the program's output:\n${text}")
endif()
message(STATUS "rhi_gl42_refused: refused at OpenGL 4.2, naming GL_ARB_shader_storage_buffer_object")
