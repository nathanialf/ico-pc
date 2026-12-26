# rd_gles_ab: the renderer on OpenGL ES draws what it draws on desktop
# OpenGL, byte for byte (port/rhi/gl's two profiles, the ES shader column,
# the every-corner flat outputs; docs/port/BACKENDS.md, "OpenGL ES";
# docs/port/PIPELINES.md, "OpenGL ES").  For every fixture of LIST
# (port/render/test/fixtures/lists/gles.txt), expanded into ${OUT}/fixtures,
# rd_replay_tool --pass-dump --stats --repeat 2 twice on llvmpipe (the test's
# environment: SDL's offscreen driver):
#   gl  ICO_RHI_BACKEND=opengl ICO_GL_FAKE_PROVOKING_LAST=1: its line
#       "context made: OpenGL 4.N core", the fake's line and the flat
#       outputs' every-corner line (desktop OpenGL on OpenGL ES's rule: flat
#       attributes from the triangle's last vertex).  One rule on both sides
#       because llvmpipe's interpolation of the smooth attributes rounds by
#       the rule too: on the first-vertex rule a text sprite with no flat
#       attribute (fx-gate-102) came out a step apart on 24 SCENE pixels,
#       and the fake alone made them the same bytes
#   es  ICO_RHI_BACKEND=opengles, ICO_GL_EXPECT_CONTEXT=es3.2 (the backend
#       ends the process with exit code 3 unless the context is OpenGL ES
#       3.2): "context made: OpenGL ES 3.2", the expectation's "as expected"
#       line, the flat outputs' every-corner line and the renderer's
#       "OpenGL ES choices" line naming them; no shader refused; exit 0 (77
#       is a failure here: the desktop run had a device)
# Both runs drew (their stats lines: draws above 0, the same count); the
# modules each run found without its column ("shader X has no GLSL build",
# "... has no OpenGL ES build": a feature left out) are the same names;
# every target PNG of the two equal byte for byte, SCENE.png and DISPLAY.png
# among them.  No frame here, or no desktop OpenGL (77): SKIP.
# -DTOOL=<rd_replay_tool> -DOUT=<a folder the test may write> -DLIST=<list>
# -DFIXTURE_TOOL=... -DFIXTURES=... -DFIXTURE_HELPERS=...
# [-DES_ENV=<VAR=value;...>] words added to the OpenGL ES run alone (the
# rd_gles_ab_nodual twin: ICO_GL_FAKE_NO_EXT=GL_EXT_blend_func_extended
# against desktop OpenGL's ICO_GL_FAKE_NO_DUAL=1, both two-pass)
# [-DES_REGEX=<regex;...>] lines the OpenGL ES run must also print (the
# replacement twins: the backend's "OpenGL ES replacement ran" line for
# the fake's replacement, docs/port/BACKENDS.md "Replacements")
# [-DES_ONCE=<regex>] a line one OpenGL ES run of the list must print
# [-DES_FORBID=<regex;...>] lines the OpenGL ES run must not print (the
# in-play record check's twins: a check that found words apart)
# [-DGL_ENV=<VAR=value;...>] words added to the desktop run alone
# [-DCHECKS=<names>] ICO_RD_CHECKS_ONLY in both runs (the twins: none, the short form of
# docs/port/TESTING.md: a twin is about one OpenGL ES mechanism, the units' entries off on both
# sides alike; rd_gles_ab itself runs every check, the units' entries compared there)
# [-DARGS=<word;...>] the replay's settings (rd_replay_tool's words, both
# runs; the test gives the Enhanced preset at 2x: a frame wider than 512
# texels at a whole scale, where the attribute planes are drawn)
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
    message(FATAL_ERROR "rd_gles_ab: ${RDFX_FAILURES} failures, no frame replayed")
  endif()
  message(STATUS "SKIP: no frame is here")
  return()
endif()

set(env_gl ICO_RHI_BACKEND=opengl ICO_GL_FAKE_PROVOKING_LAST=1 ${GL_ENV})
# the VU pre-pass forced on (OpenGL ES's default is off): ES_ENV, after it,
# can name ICO_RD_VU_PREPASS itself (rd_gles_ab_prepass_default: empty)
set(env_es ICO_RHI_BACKEND=opengles ICO_GL_EXPECT_CONTEXT=es3.2 ICO_RD_VU_PREPASS=on ${ES_ENV})
if(DEFINED CHECKS)
  list(INSERT env_gl 0 "ICO_RD_CHECKS_ONLY=${CHECKS}")
  list(INSERT env_es 0 "ICO_RD_CHECKS_ONLY=${CHECKS}")
endif()
set(re_gl "rhi_gl: driver: OpenGL version \"[^\n]*; context made: OpenGL 4\\.[0-9] core")
set(re_notgl "context made: OpenGL ES")
set(re_gllast "rhi_gl: ICO_GL_FAKE_PROVOKING_LAST=1: flat attributes from the triangle's last vertex")
set(re_es "rhi_gl: driver: OpenGL ES version \"[^\n]*; context made: OpenGL ES 3\\.2 \\(asked for 3\\.2\\)")
set(re_esexpect "rhi_gl: ICO_GL_EXPECT_CONTEXT=es3\\.2: the context is OpenGL es3\\.2 as expected")
set(re_esflat "rd: VU flat outputs: every corner \\(the device takes them from the triangle's last corner")
set(re_eschoices "rd: OpenGL ES choices: flat outputs from every corner")
set(re_refused "shader [^ \n]+: refused")
set(re_missing "shader ([^ \n]+) has no (GLSL|OpenGL ES) build")
set(re_draws "stats: ([0-9]+) draws, [0-9]+ passes")

set(compared 0)
set(index 0)
foreach(e IN LISTS dumps)
  string(REPLACE "|" ";" ef "${e}")
  list(GET ef 0 name)
  list(GET ef 1 dump)
  math(EXPR index "${index} + 1")
  set(ok TRUE)
  foreach(v gl es)
    set(dir "${OUT}/${index}-${name}-${v}")
    file(REMOVE_RECURSE "${dir}")
    file(MAKE_DIRECTORY "${dir}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${v}} "${TOOL}" "${dump}" /dev/null
                            --pass-dump "${dir}" --stats --repeat 2 ${ARGS}
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    set(text "${out}\n${err}")
    if(rc EQUAL 77 AND v STREQUAL "gl")
      message(STATUS "SKIP: no desktop OpenGL device: ${err}")
      return()
    endif()
    if(NOT rc EQUAL 0)
      message(SEND_ERROR "${name} ${v}: exit ${rc} (OpenGL ES must start where desktop OpenGL did):\n${err}")
      math(EXPR failures "${failures} + 1")
      set(ok FALSE)
      break()
    endif()
    set(draws -1)
    if(text MATCHES "${re_draws}")
      set(draws "${CMAKE_MATCH_1}")
    endif()
    set(draws_${v} "${draws}")
    if(NOT draws GREATER 0)
      message(SEND_ERROR "${name} ${v}: no stats line with draws above 0:\n${text}")
      math(EXPR failures "${failures} + 1")
    endif()
    # the modules left out for want of the column, sorted
    string(REGEX MATCHALL "${re_missing}" lines "${text}")
    set(missing_${v} "")
    foreach(l IN LISTS lines)
      if(l MATCHES "${re_missing}")
        list(APPEND missing_${v} "${CMAKE_MATCH_1}")
      endif()
    endforeach()
    list(REMOVE_DUPLICATES missing_${v})
    list(SORT missing_${v})
    if(text MATCHES "${re_refused}")
      message(SEND_ERROR "${name} ${v}: a shader refused (${CMAKE_MATCH_0}):\n${err}")
      math(EXPR failures "${failures} + 1")
    endif()
    if(v STREQUAL "gl")
      if(NOT text MATCHES "${re_gl}" OR text MATCHES "${re_notgl}" OR NOT text MATCHES "${re_gllast}"
         OR NOT text MATCHES "${re_esflat}")
        message(SEND_ERROR "${name} gl: not a desktop OpenGL context on the last-vertex rule with the every-corner flat outputs:\n${err}")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      foreach(re re_es re_esexpect re_esflat re_eschoices)
        if(NOT text MATCHES "${${re}}")
          message(SEND_ERROR "${name} es: no line matching ${${re}}:\n${err}")
          math(EXPR failures "${failures} + 1")
        endif()
      endforeach()
      foreach(re IN LISTS ES_REGEX)
        if(NOT text MATCHES "${re}")
          message(SEND_ERROR "${name} es: no line matching ${re}:\n${err}")
          math(EXPR failures "${failures} + 1")
        endif()
      endforeach()
      if(ES_ONCE AND text MATCHES "${ES_ONCE}")
        set(esOnceSeen TRUE)
      endif()
      foreach(re IN LISTS ES_FORBID)
        if(text MATCHES "${re}")
          message(SEND_ERROR "${name} es: a line matching ${re}:\n${err}")
          math(EXPR failures "${failures} + 1")
        endif()
      endforeach()
    endif()
    message(STATUS "${name} ${v}: exit 0, ${draws} draws")
  endforeach()
  if(NOT ok)
    continue()
  endif()
  if(NOT draws_gl EQUAL draws_es)
    message(SEND_ERROR "${name}: ${draws_gl} draws on desktop OpenGL, ${draws_es} on OpenGL ES")
    math(EXPR failures "${failures} + 1")
  endif()
  if(NOT "${missing_gl}" STREQUAL "${missing_es}")
    message(SEND_ERROR "${name}: modules left out: desktop OpenGL [${missing_gl}], OpenGL ES [${missing_es}]")
    math(EXPR failures "${failures} + 1")
  endif()
  set(dirA "${OUT}/${index}-${name}-gl")
  set(dirB "${OUT}/${index}-${name}-es")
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
      message(SEND_ERROR "${name}: ${png} written on desktop OpenGL alone")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${dirA}/${png}" "${dirB}/${png}"
                    RESULT_VARIABLE same)
    if(NOT same EQUAL 0)
      message(SEND_ERROR "${name}: ${png} differs on OpenGL ES")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR n "${n} + 1")
  endforeach()
  foreach(png IN LISTS pngsB)
    if(NOT png IN_LIST pngs)
      message(SEND_ERROR "${name}: ${png} written on OpenGL ES alone")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  math(EXPR compared "${compared} + ${n}")
  message(STATUS "${name}: ${n} targets compared, modules left out on both: [${missing_gl}]")
  if(failures EQUAL 0)
    file(REMOVE_RECURSE "${dirA}" "${dirB}")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(ES_ONCE AND NOT esOnceSeen)
  message(SEND_ERROR "rd_gles_ab: no OpenGL ES run printed a line matching ${ES_ONCE}")
  math(EXPR failures "${failures} + 1")
endif()
if(compared EQUAL 0)
  message(SEND_ERROR "rd_gles_ab: nothing compared")
  math(EXPR failures "${failures} + 1")
endif()
message(STATUS "rd_gles_ab: ${compared} targets compared over ${ndumps} frames")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_gles_ab: ${failures} failures")
endif()
