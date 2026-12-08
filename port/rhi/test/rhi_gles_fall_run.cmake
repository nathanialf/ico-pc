# rhi_gles_fall_run.cmake: a test of the OpenGL ES replacements
# (port/rhi/gl/gl_es_fall.c; docs/port/BACKENDS.md, "OpenGL ES"): CMD run
# under the test's environment (its fakes: ICO_GL_FAKE_NO_EXT,
# ICO_GL_FAKE_VERTEX_SSBO), which must exit 0 and print a line matching
# each of REGEX (the backend's "OpenGL ES replacement ran" lines: the
# replacement was used, not only judged).  Used by port/rhi/CMakeLists.txt
# (rhi_gles_buffer_copies) and port/render/rd_gles.cmake (the renderer
# tests' replacement twins).  Nothing here skips: a 77 fails.
#   -DCMD=<program;arg;...> -DREGEX=<regex;...> -DNAME=<the test's name>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
cmake_policy(SET CMP0007 NEW) # an empty list field kept
execute_process(COMMAND ${CMD} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
set(text "${out}\n${err}")
set(failures 0)
if(NOT rc EQUAL 0)
  message(SEND_ERROR "${NAME}: exit ${rc}, not 0")
  math(EXPR failures "${failures} + 1")
endif()
foreach(re IN LISTS REGEX)
  if(NOT text MATCHES "${re}")
    message(SEND_ERROR "${NAME}: no line matching ${re}")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(failures GREATER 0)
  message(FATAL_ERROR "${NAME}: ${failures} failures; the program's output:\n${text}")
endif()
message(STATUS "${NAME}: exit 0, every replacement line found")
