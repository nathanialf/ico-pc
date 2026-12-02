# rd_native_vtxpos_ab: the native draw's position-only stream and its grids'
# shared vertices (port/render/rd_vtx_pos.h) against the whole vertex and
# each grid corner's own value, byte for byte, with their counts before and
# after.  The frames: every fixture of LIST
# (port/render/test/fixtures/lists/vtx_pos.txt: a fixture, then an aspect to
# replay it at, else 21:9), each expanded into ${OUT}/fixtures
# (docs/port/TESTING_FIXTURES.md).  For every frame, rd_replay_tool
# --pass-dump --stats twice under the Arm fakes (the record by compute
# dispatches, the volumes' stencil-only entry, as rd_native_ab), the native
# draw on (ICO_RD_NATIVE_DRAW=1): A with ICO_RD_VTX_POS=0, B as shipped,
# under dual-source blending and without it (ICO_VK_FAKE_NO_DUAL=1, the
# Mali-G52's), with the draw merge and without it (ICO_RD_VU_MERGE=0: a
# grid's shared list drawn from the ring as written, else rewritten into its
# run's):
#   - every target's PNG (SCENE and DISPLAY among them) equal byte for byte;
#   - A's part "the position-only stream and the grids' shared vertices: off
#     (the tests' ICO_RD_VTX_POS=0): 0 draws through the position stream",
#     its position stage's reads equal to its whole vertex's, no grid draw
#     through shared values;
#   - B's part "...: on: D draws through the position stream (I vertex
#     invocations), ... the position stage's reads P bytes a picture, W
#     through the whole vertex, G grid draws through shared values, J vertex
#     invocations of V index values": W equal to A's (the same draws), P
#     below W where D is above 0, J below V where G is above 0;
#   - B's native line's vertex invocations at most A's, and below them where
#     G is above 0 (the grids' reduction, on the frame's own draws).
# The path ran: over the list, B's D and G above 0.  No frame here, or no
# device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DOUT=<dir> -DLIST=<list> -DFIXTURE_TOOL=...
# -DFIXTURES=... -DFIXTURE_HELPERS=...
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
cmake_policy(SET CMP0057 NEW) # if(... IN_LIST ...) in a -P script
include("${FIXTURE_HELPERS}")
set(failures 0)
set(entries "")
file(STRINGS "${LIST}" lines)
foreach(l IN LISTS lines)
  string(STRIP "${l}" l)
  if(l STREQUAL "" OR l MATCHES "^#")
    continue()
  endif()
  if(NOT l MATCHES "^([A-Za-z0-9_-]+)([ \t]+([0-9.]+:?[0-9]*))?$")
    message(SEND_ERROR "rd_native_vtxpos_ab: ${LIST}: \"${l}\" is not \"fixture [aspect]\"")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  set(name "${CMAKE_MATCH_1}")
  set(aspect "${CMAKE_MATCH_3}")
  if(aspect STREQUAL "")
    set(aspect "21:9")
  endif()
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  list(APPEND entries "${name}|${dump}|${aspect}")
endforeach()
list(LENGTH entries nentries)
if(nentries EQUAL 0)
  if(failures GREATER 0)
    message(FATAL_ERROR "rd_native_vtxpos_ab: ${failures} failures, no frame replayed")
  endif()
  message(STATUS "SKIP: no frame is here")
  return()
endif()

set(env ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_RD_VU_RECORD=compute
        ICO_RD_VOLUME_FS=1 ICO_RD_NATIVE_DRAW=1)
set(blends dual nodual)
set(env_dual "")
set(env_nodual ICO_VK_FAKE_NO_DUAL=1)
set(merges merge nomerge)
set(env_merge "")
set(env_nomerge ICO_RD_VU_MERGE=0)
# the part's text (rd_vtx_pos.c rd__vtx_pos_text); the output's semicolons
# are commas here (a CMake list's separator, flattened below), so [;,]
set(partA "the position-only stream and the grids' shared vertices: off \\(the tests' ICO_RD_VTX_POS=0\\): 0 draws through the position stream \\(0 vertex invocations\\), [0-9]+ read the whole vertex \\([0-9]+ off, [0-9]+ without a stream, [0-9]+ past the bound range[;,] [0-9]+ vertex invocations\\): the position stage's reads ([0-9]+) bytes a picture, ([0-9]+) through the whole vertex[;,] ([0-9]+) grid draws through shared values")
set(partB "the position-only stream and the grids' shared vertices: on: ([0-9]+) draws through the position stream \\(([0-9]+) vertex invocations\\), ([0-9]+) read the whole vertex \\([0-9]+ off, [0-9]+ without a stream, ([0-9]+) past the bound range[;,] [0-9]+ vertex invocations\\): the position stage's reads ([0-9]+) bytes a picture, ([0-9]+) through the whole vertex[;,] ([0-9]+) grid draws through shared values, ([0-9]+) vertex invocations of ([0-9]+) index values")
set(invRe "native draw: on: [0-9]+ draws of mesh commands over [0-9]+ replays from the meshes' own streams: [0-9]+ triangles submitted, [0-9]+ index values, ([0-9]+) vertex invocations at most")
set(allPos 0)
set(allGrid 0)
set(compared 0)
set(index 0)
foreach(e IN LISTS entries)
  string(REPLACE "|" ";" ef "${e}")
  list(GET ef 0 name)
  list(GET ef 1 dump)
  list(GET ef 2 aspect)
  foreach(bl IN LISTS blends)
    foreach(m IN LISTS merges)
      math(EXPR index "${index} + 1")
      set(dirA "${OUT}/${index}-${name}-${bl}-${m}-whole")
      set(dirB "${OUT}/${index}-${name}-${bl}-${m}-pos")
      file(REMOVE_RECURSE "${dirA}" "${dirB}")
      file(MAKE_DIRECTORY "${dirA}" "${dirB}")
      # (under --pass-dump the tool writes <dir>/PRESENT.png, not the argv PNG)
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ${env_${bl}} ${env_${m}}
                              ICO_RD_VTX_POS=0 "${TOOL}" "${dump}" /dev/null
                              --pass-dump "${dirA}" --stats --aspect ${aspect}
                      RESULT_VARIABLE rcA OUTPUT_VARIABLE outA ERROR_VARIABLE errA)
      if(rcA EQUAL 77)
        message(STATUS "SKIP: no device: ${errA}")
        return()
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ${env_${bl}} ${env_${m}}
                              "${TOOL}" "${dump}" /dev/null
                              --pass-dump "${dirB}" --stats --aspect ${aspect}
                      RESULT_VARIABLE rcB OUTPUT_VARIABLE outB ERROR_VARIABLE errB)
      set(tag "${name} ${bl} ${m}")
      if(NOT rcA EQUAL 0 OR NOT rcB EQUAL 0)
        message(SEND_ERROR "${tag}: exit ${rcA} (the whole vertex) and ${rcB} (the position stream):\n${errA}\n${errB}")
        math(EXPR failures "${failures} + 1")
        continue()
      endif()
      string(REPLACE ";" "," flatA "${outA}\n${errA}")
      string(REPLACE ";" "," flatB "${outB}\n${errB}")
      if(NOT flatA MATCHES "${invRe}")
        message(SEND_ERROR "${tag}: the whole vertex's run has no native draw line")
        math(EXPR failures "${failures} + 1")
        continue()
      endif()
      set(invA "${CMAKE_MATCH_1}")
      if(NOT flatB MATCHES "${invRe}")
        message(SEND_ERROR "${tag}: the position stream's run has no native draw line")
        math(EXPR failures "${failures} + 1")
        continue()
      endif()
      set(invB "${CMAKE_MATCH_1}")
      if(NOT flatA MATCHES "${partA}")
        message(SEND_ERROR "${tag}: the whole vertex's run has no part matching \"${partA}\"")
        math(EXPR failures "${failures} + 1")
        continue()
      endif()
      set(readA "${CMAKE_MATCH_1}")
      set(wholeA "${CMAKE_MATCH_2}")
      set(gridA "${CMAKE_MATCH_3}")
      if(NOT readA EQUAL wholeA OR NOT gridA EQUAL 0)
        message(SEND_ERROR "${tag}: off, the position stage's reads ${readA} of ${wholeA} through the whole vertex, ${gridA} grid draws through shared values")
        math(EXPR failures "${failures} + 1")
      endif()
      if(NOT flatB MATCHES "${partB}")
        message(SEND_ERROR "${tag}: the position stream's run has no part matching \"${partB}\"")
        math(EXPR failures "${failures} + 1")
        continue()
      endif()
      set(d "${CMAKE_MATCH_1}")
      set(past "${CMAKE_MATCH_4}")
      set(readB "${CMAKE_MATCH_5}")
      set(wholeB "${CMAKE_MATCH_6}")
      set(g "${CMAKE_MATCH_7}")
      set(gInv "${CMAKE_MATCH_8}")
      set(gVal "${CMAKE_MATCH_9}")
      math(EXPR allPos "${allPos} + ${d}")
      math(EXPR allGrid "${allGrid} + ${g}")
      if(NOT wholeB EQUAL wholeA)
        message(SEND_ERROR "${tag}: the whole vertex's reads ${wholeB} with the stream, ${wholeA} without (not the same draws)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(d GREATER 0 AND NOT readB LESS wholeB)
        message(SEND_ERROR "${tag}: ${d} draws through the position stream read ${readB} bytes of ${wholeB}")
        math(EXPR failures "${failures} + 1")
      endif()
      if(g GREATER 0 AND NOT gInv LESS gVal)
        message(SEND_ERROR "${tag}: ${g} grid draws through shared values: ${gInv} invocations of ${gVal} values")
        math(EXPR failures "${failures} + 1")
      endif()
      if(invB GREATER invA OR (g GREATER 0 AND NOT invB LESS invA))
        message(SEND_ERROR "${tag}: ${invB} vertex invocations with the shared grids, ${invA} without (${g} grid draws)")
        math(EXPR failures "${failures} + 1")
      endif()
      file(GLOB pngs RELATIVE "${dirA}" "${dirA}/*.png")
      foreach(need SCENE.png DISPLAY.png)
        if(NOT need IN_LIST pngs)
          message(SEND_ERROR "${tag}: no ${need} written")
          math(EXPR failures "${failures} + 1")
        endif()
      endforeach()
      set(n 0)
      foreach(png IN LISTS pngs)
        if(NOT EXISTS "${dirB}/${png}")
          message(SEND_ERROR "${tag}: ${png} written through the whole vertex only")
          math(EXPR failures "${failures} + 1")
          continue()
        endif()
        execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${dirA}/${png}"
                                "${dirB}/${png}" RESULT_VARIABLE same)
        if(NOT same EQUAL 0)
          message(SEND_ERROR "${tag}: ${png} differs")
          math(EXPR failures "${failures} + 1")
        endif()
        math(EXPR n "${n} + 1")
      endforeach()
      math(EXPR compared "${compared} + ${n}")
      message(STATUS "${tag}: ${n} targets compared; ${d} draws through the position stream (${past} past the bound range), the position stage's reads ${readB} bytes a picture against ${readA} (the whole vertex ${wholeA}); ${g} grid draws, ${gInv} vertex invocations of ${gVal} values; the native draw's invocations ${invB} against ${invA}")
      if(failures EQUAL 0)
        file(REMOVE_RECURSE "${dirA}" "${dirB}")
      endif()
    endforeach()
  endforeach()
endforeach()
if(allPos EQUAL 0 OR allGrid EQUAL 0)
  message(SEND_ERROR "rd_native_vtxpos_ab: ${allPos} draws through the position stream over the list, ${allGrid} grid draws through shared values (the path did not run)")
  math(EXPR failures "${failures} + 1")
endif()
if(DEFINED RDFX_FAILURES)
  math(EXPR failures "${failures} + ${RDFX_FAILURES}")
endif()
message(STATUS "rd_native_vtxpos_ab: ${compared} targets compared over ${nentries} frames, ${allPos} draws through the position stream, ${allGrid} grid draws through shared values")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_native_vtxpos_ab: ${failures} failures")
endif()
