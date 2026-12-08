# rhi_gles_refused.cmake: rhi_gles_refused's check (port/rhi/CMakeLists.txt).
# rhi_gl_test on the OpenGL ES profile (ICO_RHI_BACKEND=opengles) on
# llvmpipe held to OpenGL ES 3.1 (MESA_GLES_VERSION_OVERRIDE=3.1), with
# every extension that gives a hard requirement read away from the
# driver's list, the three the backend replaces too, and no vertex storage
# block (ICO_GL_FAKE_NO_EXT, ICO_GL_FAKE_VERTEX_SSBO=0): the 3.1 context is
# made, the requirements line says MISSING for the six hard items an
# extension gives (precise, clip control, copy image, base vertex, indexed
# blend, RGBA16F targets; the seventh, storage bindings, stays met:
# llvmpipe offers 80) and replacement
# for noperspective varyings, vertex storage blocks and buffer storage
# (gl_es_fall.c), its verdict is refused, and the one refusal line names
# the six missing with what each is for, so the program finds no OpenGL ES
# device and exits 77.  Exit 77 and every line below, or the test fails;
# nothing here skips.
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
        "rhi_gl: ICO_GL_FAKE_NO_EXT=[^\n]*GL_EXT_copy_image[^\n]*: the driver's extension list read without them \\(tests\\)"
        "rhi_gl: driver: OpenGL ES version \"[^\n]*; context made: OpenGL ES 3\\.1 \\(asked for 3\\.2, refused, then 3\\.1\\)"
        "rhi_gl: OpenGL ES 3\\.1 requirements: noperspective varyings replacement: [^\n]*; precise MISSING; vertex storage blocks 0, replacement \\(3 needed\\): [^\n]*; storage bindings [0-9]+ \\(4 needed\\); clip control MISSING; buffer storage replacement: [^\n]*; copy image MISSING; base vertex MISSING; indexed blend MISSING; RGBA16F targets MISSING; [^\n]*; verdict: refused"
        "rhi_gl: OpenGL ES 3\\.1 context: refused: the driver lacks 6 of the features the game needs: precise: [^\n]*, clip control: GL_EXT_clip_control for the clip origin[^\n]*, copy image: [^\n]*, base vertex: [^\n]*, indexed blend: [^\n]*, RGBA16F targets: [^\n]*; it offers ")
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
message(STATUS "rhi_gles_refused: refused at OpenGL ES 3.1 naming the six missing hard items, the three replaced ones not among them")
