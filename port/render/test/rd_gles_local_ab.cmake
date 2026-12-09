# rd_gles_local_ab: OpenGL ES's local read (port/rhi/gl/gl_es_local.c: the
# pass's colour by GL_EXT_shader_framebuffer_fetch, its depth by
# GL_ARM_shader_framebuffer_fetch_depth_stencil; docs/port/BACKENDS.md,
# "OpenGL ES") draws what OpenGL ES draws without it, byte for byte.  For
# every fixture of LIST, expanded into ${OUT}/fixtures, rd_replay_tool
# --pass-dump --stats --repeat 2 twice on llvmpipe's OpenGL ES 3.2 as a
# tile-based vendor (ICO_GL_FAKE_VENDOR_ID=5143: the tile-based profile
# class, where the local read's plans apply), the VU pre-pass on (the other
# OpenGL ES tests' setting):
#   a  ICO_RHI_GL_LOCAL_READ=0 (today's path: snapshots and copies), A_ENV:
#      its line "local read: off (ICO_RHI_GL_LOCAL_READ=0)"
#   b  the default, B_ENV: its line "local read: on" (a driver that lacks
#      either fetch, or fails the self-test, says off: SKIP)
# Each exits 0; every target PNG of the two equal byte for byte, SCENE.png
# and DISPLAY.png among them; each line of B_REGEX printed by some b run
# (the paths that read by the fetch ran: the fog's depth, DATE's stencil
# set-up, the fx plan's reads, the crack fill held into a paste pass).  The
# passes and draws of each run are printed (the passes the local read
# saves).
# -DTOOL=<rd_replay_tool> -DOUT=<a folder the test may write> -DLIST=<list>
# -DFIXTURE_TOOL=... -DFIXTURES=... -DFIXTURE_HELPERS=...
# [-DA_ENV=<VAR=value;...>] [-DB_ENV=<VAR=value;...>] [-DB_REGEX=<regex;...>]
# [-DARGS=<word;...>] the replay's settings (both runs)
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
cmake_policy(SET CMP0057 NEW) # if(... IN_LIST ...) in a -P script
cmake_policy(SET CMP0007 NEW) # an empty list field kept
set(failures 0)
include("${FIXTURE_HELPERS}")
rd_fixture_list("${LIST}" fxNames)
set(dumps "")
foreach(name IN LISTS fxNames)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  list(APPEND dumps "${name}|${dump}")
endforeach()
list(LENGTH dumps ndumps)
if(ndumps EQUAL 0)
  if(RDFX_FAILURES GREATER 0)
    message(FATAL_ERROR "rd_gles_local_ab: ${RDFX_FAILURES} failures, no frame replayed")
  endif()
  message(STATUS "SKIP: no frame is here")
  return()
endif()

set(env_common ICO_RHI_BACKEND=opengles ICO_GL_EXPECT_CONTEXT=es3.2 ICO_GL_FAKE_VENDOR_ID=5143
               ICO_RD_VU_PREPASS=on)
set(env_a ${env_common} ICO_RHI_GL_LOCAL_READ=0 ${A_ENV})
set(env_b ${env_common} ${B_ENV})
set(re_a "rhi_gl: local read: off \\(ICO_RHI_GL_LOCAL_READ=0\\)")
set(re_b "rhi_gl: local read: on \\(")
set(re_boff "rhi_gl: local read: off \\(([^\n]*)")
set(re_draws "stats: ([0-9]+) draws, ([0-9]+) passes")

set(compared 0)
set(index 0)
set(textB "")
foreach(e IN LISTS dumps)
  string(REPLACE "|" ";" ef "${e}")
  list(GET ef 0 name)
  list(GET ef 1 dump)
  math(EXPR index "${index} + 1")
  set(ok TRUE)
  foreach(v a b)
    set(dir "${OUT}/${index}-${name}-${v}")
    file(REMOVE_RECURSE "${dir}")
    file(MAKE_DIRECTORY "${dir}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${v}} "${TOOL}" "${dump}" /dev/null
                            --pass-dump "${dir}" --stats --repeat 2 ${ARGS}
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    set(text "${out}\n${err}")
    if(rc EQUAL 77)
      message(STATUS "SKIP: no OpenGL ES 3.2 device: ${err}")
      return()
    endif()
    if(v STREQUAL "b" AND text MATCHES "${re_boff}")
      message(STATUS "SKIP: no local read on this driver (${CMAKE_MATCH_1})")
      return()
    endif()
    if(NOT rc EQUAL 0)
      message(SEND_ERROR "${name} ${v}: exit ${rc}:\n${err}")
      math(EXPR failures "${failures} + 1")
      set(ok FALSE)
      break()
    endif()
    if(NOT text MATCHES "${re_${v}}")
      message(SEND_ERROR "${name} ${v}: no line matching ${re_${v}}:\n${err}")
      math(EXPR failures "${failures} + 1")
    endif()
    set(counts "no stats line")
    if(text MATCHES "${re_draws}")
      set(counts "${CMAKE_MATCH_1} draws, ${CMAKE_MATCH_2} passes")
    endif()
    set(counts_${v} "${counts}")
    if(v STREQUAL "b")
      string(APPEND textB "${text}\n")
    endif()
  endforeach()
  if(NOT ok)
    continue()
  endif()
  set(dirA "${OUT}/${index}-${name}-a")
  set(dirB "${OUT}/${index}-${name}-b")
  file(GLOB pngs RELATIVE "${dirA}" "${dirA}/*.png")
  file(GLOB pngsB RELATIVE "${dirB}" "${dirB}/*.png")
  foreach(need SCENE.png DISPLAY.png)
    if(NOT need IN_LIST pngs)
      message(SEND_ERROR "${name}: no ${need} written")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  set(n 0)
  foreach(png IN LISTS pngs)
    if(NOT png IN_LIST pngsB)
      message(SEND_ERROR "${name}: ${png} written without the local read alone")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${dirA}/${png}" "${dirB}/${png}"
                    RESULT_VARIABLE same)
    if(NOT same EQUAL 0)
      message(SEND_ERROR "${name}: ${png} differs with the local read")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR n "${n} + 1")
  endforeach()
  foreach(png IN LISTS pngsB)
    if(NOT png IN_LIST pngs)
      message(SEND_ERROR "${name}: ${png} written with the local read alone")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  math(EXPR compared "${compared} + ${n}")
  message(STATUS "${name}: ${n} targets the same; without the local read ${counts_a}, with it "
                 "${counts_b}")
  if(failures EQUAL 0)
    file(REMOVE_RECURSE "${dirA}" "${dirB}")
  endif()
endforeach()
foreach(re IN LISTS B_REGEX)
  if(NOT textB MATCHES "${re}")
    message(SEND_ERROR "rd_gles_local_ab: no run with the local read printed a line matching ${re}")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(compared EQUAL 0)
  message(SEND_ERROR "rd_gles_local_ab: nothing compared")
  math(EXPR failures "${failures} + 1")
endif()
message(STATUS "rd_gles_local_ab: ${compared} targets compared over ${ndumps} frames")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_gles_local_ab: ${failures} failures")
endif()
