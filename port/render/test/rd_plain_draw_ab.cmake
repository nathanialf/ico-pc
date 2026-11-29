# rd_plain_draw_ab: the plain path's draw (port/render/rd_plain_draw.h: a
# recorded prelit mesh draw drawn from the CPU's corners through
# plain_corner_vs, ICO_RD_PLAIN_DRAW=1) against the record path's draw of the
# same frame (ICO_RD_PLAIN_DRAW=count: every draw through vu_main_vs, the
# same draws counted), every target byte for byte, over issue 179's Mali-G52
# frames and three drop-sheet frames (lists/plain_draw.txt) under the Arm
# fakes, the record by compute dispatches (ICO_RD_VU_RECORD=compute), the
# volumes' stencil-only entry, at 21:9 (or the aspect a line names after the
# fixture: a dump drawn at one aspect shows only that one).  For each fixture,
# rd_replay_tool --pass-dump --stats twice:
#   - both runs exit 0; the =1 run's line "plain draw: on: N draws ..." shows
#     the fixture's declared plain_draws (the path ran);
#   - every PNG the same pixel for pixel (tools/png_dirs_diff.py: each
#     differing image's count of differing pixels, the first one's place and
#     both values);
#   - printed for both paths: the GPU draws and passes (the stats line), the
#     draws, triangles submitted, index values (vertex invocations at most)
#     and varying bytes a vertex of the plain path's draws, the triangles the
#     plain path left out, the corners it wrote and shared, its ring bytes a
#     picture against the unshared form's, the draws it kept on the record
#     path.
# When a fixture's pictures differ, the first plain draw that makes them
# differ is found by bisection over ICO_RD_PLAIN_DRAW_MAX (the first N such
# draws drawn plain, the rest through the record) and its place printed (its
# replay, pass, list, mesh and vertices: the tool's "plain draw: draw N"
# line), with the differing pixels at it.  No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<dir>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<lists/plain_draw.txt>
# -DPYTHON=<python3> -DDIFF=<tools/png_dirs_diff.py> -DOUT=<a folder the test may write>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
rd_fixture_list("${LIST}" names)
set(env ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_RD_VU_RECORD=compute
        ICO_RD_VOLUME_FS=1)
# two expressions: a CMake match keeps nine groups
set(onRe "plain draw: on: ([0-9]+) draws of the record's prelit meshes over [0-9]+ replays from the CPU's corners: ([0-9]+) triangles submitted of ([0-9]+) \\(([0-9]+) left out[^)]*\\), ([0-9]+) index values")
set(onRe2 "plain draw: on: [^\n]* ([0-9]+) corners written and ([0-9]+) shared through the list[^(]*\\(([0-9]+) bytes with the lists, ([0-9]+) in the unshared form\\), ([0-9]+) varying bytes a vertex, ([0-9]+) draws kept on the record path")
set(onRe3 "the evaluation: ([0-9]+) vertices of [0-9]+ commands over ([0-9]+) replays that evaluated on ([0-9]+) workers, ([0-9.]+) ms wall \\(the start to the last worker's end\\) and ([0-9.]+) ms CPU a replay that evaluated, commands evaluated none of whose draws took the plain path ([0-9]+) \\(([0-9]+) vertices\\), records: ([0-9]+) dense")
set(countRe "plain draw: counted: ([0-9]+) draws of the record's prelit meshes over [0-9]+ replays through the record: ([0-9]+) triangles submitted, ([0-9]+) index values[^,]*, ([0-9]+) varying bytes a vertex")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(failures 0)
set(index 0)
set(total 0)

# one run: the tool under the env words, the targets into dir; its exit,
# stdout and stderr in rc, all
macro(plain_run words dir)
  file(REMOVE_RECURSE "${dir}")
  file(MAKE_DIRECTORY "${dir}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ${words} "${TOOL}" "${dump}" -
                          --pass-dump "${dir}" --stats ${view}
                  RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE e)
  string(REPLACE ";" "," all "${o}\n${e}")
endmacro()

foreach(name IN LISTS names)
  rd_fixture_list_props(${name})
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  math(EXPR index "${index} + 1")
  set(view --aspect 21:9)
  if(RDFX_FIELDS_${name} MATCHES "^([0-9.]+(:[0-9]+)?)([ \t]|$)")
    set(view --aspect ${CMAKE_MATCH_1})
  endif()
  set(dirA "${OUT}/${index}-${name}-record")
  set(dirB "${OUT}/${index}-${name}-plain")
  plain_run(ICO_RD_PLAIN_DRAW=count "${dirA}")
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${e}")
    return()
  endif()
  set(allA "${all}")
  set(rcA ${rc})
  file(WRITE "${OUT}/${index}-${name}-record.log" "${o}\n${e}")
  plain_run(ICO_RD_PLAIN_DRAW=1 "${dirB}")
  set(allB "${all}")
  set(rcB ${rc})
  file(WRITE "${OUT}/${index}-${name}-plain.log" "${o}\n${e}")
  if(NOT rcA EQUAL 0 OR NOT rcB EQUAL 0)
    message(SEND_ERROR "rd_plain_draw_ab: ${name}: the tool exited ${rcA} (record) and ${rcB} (plain): ${OUT}/${index}-${name}-*.log")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  if(NOT allA MATCHES "${countRe}")
    message(SEND_ERROR "rd_plain_draw_ab: ${name}: the record run has no counted line")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  set(aDraws "${CMAKE_MATCH_1}")
  set(aTris "${CMAKE_MATCH_2}")
  set(aValues "${CMAKE_MATCH_3}")
  set(aBytes "${CMAKE_MATCH_4}")
  if(NOT allB MATCHES "${onRe}")
    message(SEND_ERROR "rd_plain_draw_ab: ${name}: the plain run has no line of the plain draw")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  set(bDraws "${CMAKE_MATCH_1}")
  set(bTris "${CMAKE_MATCH_2}")
  set(bTrisIn "${CMAKE_MATCH_3}")
  set(bOut "${CMAKE_MATCH_4}")
  set(bValues "${CMAKE_MATCH_5}")
  if(NOT allB MATCHES "${onRe2}")
    message(SEND_ERROR "rd_plain_draw_ab: ${name}: the plain run's line has no corner counts")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  set(bCorners "${CMAKE_MATCH_1}")
  set(bShared "${CMAKE_MATCH_2}")
  set(bRing "${CMAKE_MATCH_3}")
  set(bRingWas "${CMAKE_MATCH_4}")
  set(bBytes "${CMAKE_MATCH_5}")
  set(bKept "${CMAKE_MATCH_6}")
  set(evalLine "?")
  if(allB MATCHES "${onRe3}")
    set(evalLine "${CMAKE_MATCH_1} vertices evaluated over ${CMAKE_MATCH_2} replays on ${CMAKE_MATCH_3} workers, ${CMAKE_MATCH_4} ms wall and ${CMAKE_MATCH_5} ms CPU a replay that evaluated, ${CMAKE_MATCH_6} commands evaluated and not drawn (${CMAKE_MATCH_7} vertices), records ${CMAKE_MATCH_8} dense")
    # every command handed to the workers is drawn: where no draw was kept on
    # the record path, none was evaluated for nothing
    if(bKept EQUAL 0 AND NOT CMAKE_MATCH_6 EQUAL 0)
      message(SEND_ERROR "rd_plain_draw_ab: ${name}: ${CMAKE_MATCH_6} commands evaluated though none of their draws took the plain path, and no draw was refused")
      math(EXPR failures "${failures} + 1")
    endif()
  else()
    message(SEND_ERROR "rd_plain_draw_ab: ${name}: the plain run's line has no evaluation part")
    math(EXPR failures "${failures} + 1")
  endif()
  string(REGEX MATCH "records: [0-9]+ dense, [0-9]+ GS of their own, [0-9]+ clipped, [0-9]+ culled, [0-9]+ later" recLine "${allB}")
  set(sharePct 0)
  if(bValues GREATER 0)
    math(EXPR sharePct "100 * ${bShared} / ${bValues}")
  endif()
  set(gpuA "?")
  set(gpuB "?")
  if(allA MATCHES "${drawsRe}")
    set(gpuA "${CMAKE_MATCH_1} draws, ${CMAKE_MATCH_2} passes")
  endif()
  if(allB MATCHES "${drawsRe}")
    set(gpuB "${CMAKE_MATCH_1} draws, ${CMAKE_MATCH_2} passes")
  endif()
  rd_fixture_require(${name} "${allB}" plain_draws)
  math(EXPR total "${total} + ${bDraws}")
  execute_process(COMMAND "${PYTHON}" -I "${DIFF}" "${dirA}" "${dirB}"
                  RESULT_VARIABLE same OUTPUT_VARIABLE diff ERROR_VARIABLE derr)
  string(REGEX MATCH "png_dirs_diff: [^\n]*" diffLine "${diff}")
  message(STATUS "rd_plain_draw_ab: ${name} (${view}): record path: ${gpuA} on the GPU; "
                 "${aDraws} prelit draws, ${aTris} triangles submitted, ${aValues} index values "
                 "(vertex invocations at most), ${aBytes} varying bytes a vertex | plain path: "
                 "${gpuB} on the GPU; ${bDraws} prelit draws, ${bTris} triangles submitted of "
                 "${bTrisIn} (${bOut} left out), ${bValues} index values (vertex invocations at "
                 "most), ${bCorners} corners written and ${bShared} shared (${sharePct} % of the values), ${bRing} bytes a picture "
                 "(${bRingWas} in the unshared form), ${bBytes} varying bytes a vertex, ${bKept} draws kept on the record path; ${evalLine} (${recLine}) | ${diffLine}")
  if(same EQUAL 0)
    file(REMOVE_RECURSE "${dirA}" "${dirB}")
    continue()
  endif()
  message(SEND_ERROR "rd_plain_draw_ab: ${name}: the pictures differ:\n${diff}${derr}")
  math(EXPR failures "${failures} + 1")
  # the first plain draw that makes them differ: N in (lo, hi], the first
  # N draws plain
  set(lo 0)
  math(EXPR hi "${bDraws} + ${bKept}")
  while(1)
    math(EXPR span "${hi} - ${lo}")
    if(span LESS_EQUAL 1)
      break()
    endif()
    math(EXPR mid "(${lo} + ${hi}) / 2")
    plain_run("ICO_RD_PLAIN_DRAW=1;ICO_RD_PLAIN_DRAW_MAX=${mid}" "${OUT}/${index}-${name}-bisect")
    execute_process(COMMAND "${PYTHON}" -I "${DIFF}" "${dirA}" "${OUT}/${index}-${name}-bisect"
                    RESULT_VARIABLE s OUTPUT_QUIET ERROR_QUIET)
    if(s EQUAL 0)
      set(lo ${mid})
    else()
      set(hi ${mid})
    endif()
  endwhile()
  plain_run("ICO_RD_PLAIN_DRAW=1;ICO_RD_PLAIN_DRAW_MAX=${hi}" "${OUT}/${index}-${name}-first")
  string(REGEX MATCH "plain draw: draw [0-9]+ [^\n]*" place "${all}")
  execute_process(COMMAND "${PYTHON}" -I "${DIFF}" "${dirA}" "${OUT}/${index}-${name}-first"
                  OUTPUT_VARIABLE firstDiff ERROR_QUIET)
  message(STATUS "rd_plain_draw_ab: ${name}: the first plain draw whose picture differs is "
                 "number ${hi} of ${bDraws}: ${place}\n${firstDiff}")
endforeach()
if(total EQUAL 0)
  message(SEND_ERROR "rd_plain_draw_ab: no draw was drawn by the plain path over the list")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_plain_draw_ab: ${failures} failures")
endif()
message(STATUS "rd_plain_draw_ab: ${total} prelit draws drawn by the plain path, every picture the record path's")
