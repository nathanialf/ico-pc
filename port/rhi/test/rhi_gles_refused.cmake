# rhi_gles_refused.cmake: rhi_gles_refused's check (port/rhi/CMakeLists.txt).
# rhi_gl_test on the OpenGL ES profile (ICO_RHI_BACKEND=opengles) on
# llvmpipe with two hard extensions read away from the driver's list
# (ICO_GL_FAKE_NO_EXT=GL_EXT_clip_control,GL_NV_shader_noperspective_interpolation):
# the OpenGL ES 3.2 context is made, the requirements line says MISSING for
# both and its verdict is refused, and the one refusal line names both with
# what each is for, so the program finds no OpenGL ES device and exits 77.
# Exit 77 and every line below, or the test fails; nothing here skips.
#   -DTOOL=<rhi_gl_test>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
execute_process(COMMAND "${TOOL}" RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
set(text "${out}\n${err}")
set(failures 0)
if(NOT rc EQUAL 77)
  message(SEND_ERROR "rhi_gles_refused: exit ${rc}, not 77 (the start was not refused)")
  math(EXPR failures "${failures} + 1")
endif()
foreach(re
        "rhi_gl: creating the OpenGL ES 3\\.2 context"
        "rhi_gl: ICO_GL_FAKE_NO_EXT=GL_EXT_clip_control,GL_NV_shader_noperspective_interpolation: the driver's extension list read without them \\(tests\\)"
        "rhi_gl: driver: OpenGL ES version \"[^\n]*; context made: OpenGL ES 3\\.2 \\(asked for 3\\.2\\)"
        "rhi_gl: OpenGL ES 3\\.2 requirements: noperspective varyings MISSING; [^\n]*clip control MISSING; [^\n]*; verdict: refused"
        "rhi_gl: OpenGL ES 3\\.2 context: refused: the driver lacks 2 of the features the game needs: noperspective varyings: GL_NV_shader_noperspective_interpolation for [^\n]*, clip control: GL_EXT_clip_control for the clip origin[^\n]*; it offers ")
  if(NOT text MATCHES "${re}")
    message(SEND_ERROR "rhi_gles_refused: no line matching ${re}")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(text MATCHES "verdict: every hard requirement met")
  message(SEND_ERROR "rhi_gles_refused: the OpenGL ES context was accepted")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rhi_gles_refused: ${failures} failures; the program's output:\n${text}")
endif()
message(STATUS "rhi_gles_refused: refused at OpenGL ES 3.2, naming GL_NV_shader_noperspective_interpolation and GL_EXT_clip_control")
