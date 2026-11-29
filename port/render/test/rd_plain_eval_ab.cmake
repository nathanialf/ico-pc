# rd_plain_eval_ab: the plain path's CPU evaluation (port/render/rd_plain_eval.h)
# against the GPU's record (port/render/rd_plain_ab.h) over issue 179's
# Mali-G52 frames under the Arm fakes at the reporter's settings (1x, 21:9,
# presented at 1612x720; a line that names an aspect after the fixture, a
# frame drawn at that aspect alone, at it), the record by compute dispatches made at start-up
# (ICO_RD_EARLY_PREPARE=1), the volumes' stencil-only entry on as the phone
# ran it.  Each frame is replayed twice (both frame slots, each slot's copy
# read back when the slot comes round, the last after the --stats wait) with
# ICO_RD_PLAIN_AB=1: every prelit vertex the pre-pass recorded is evaluated
# on the CPU from the same VuCB and stream bytes and compared with its
# twelve record words, and every prelit triangle's slots A and B (the rule
# and planes stages: rd_plain_tri.h, the region rule's cut path:
# rd_plain_rule.h) and, under the tick cameras, slot C's two lanes with the
# CPU's.  A fixture's run line (the vertices and words
# compared, the differing words by field, the vertices within the bound and
# past it) is printed; the gate's verdict under RD_PLAIN_EXACT
# (rd_plain_eval.h: 1 every word the same, 0 within the bound) must be pass
# on every fixture; the path ran: the vertices compared at least each
# fixture's declared plain_ab_vertices, plain_ab_triangles and plain_ab_cut
# (the triangles the cut path decided; the list's total printed)
# (rd_fixture_helpers.cmake), and more
# than 0 over the list.  The frames are committed fixtures
# (lists/plain_eval.txt; docs/port/TESTING_FIXTURES.md: the command
# structure kept, the geometry generated).  No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<dir>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<lists/plain_eval.txt>
# -DOUT=<a folder the test may write>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
rd_fixture_list("${LIST}" names)
set(env ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_RD_VU_RECORD=compute
        ICO_RD_EARLY_PREPARE=1 ICO_RD_VOLUME_FS=1 ICO_RD_PLAIN_AB=1)
# two expressions: a CMake match keeps at most nine groups (CMAKE_MATCH_1 ..
# CMAKE_MATCH_9)
set(runRe "plain path A/B: ([0-9]+) prelit vertices of [0-9]+ entries over [0-9]+ pictures compared with the GPU's record: ([0-9]+) of [0-9]+ words differ \\(([^)]*)\\); [0-9]+ vertices within the bound[^;]*, ([0-9]+) past it; ")
set(triRe "plain path A/B: [^\n]* past it; ([0-9]+) triangles[^;]* compared with slots A[^:]*: ([0-9]+) of ([0-9]+) words differ \\(([^)]*)\\); ([0-9]+) triangles within the bound, ([0-9]+) past it; ([0-9]+) entries not compared; the gate \\(RD_PLAIN_EXACT ([01])[^)]*\\): ([a-z]+)")
set(failures 0)
set(total 0)
set(cutTotal 0)
set(index 0)
foreach(name IN LISTS names)
  rd_fixture_list_props(${name})
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  math(EXPR index "${index} + 1")
  # the reporter's settings, or the frame's own aspect when the line names
  # one after the fixture (a dump drawn at an aspect shows only that one)
  set(view --aspect 21:9 --present 1612x720)
  if(RDFX_FIELDS_${name} MATCHES "^([0-9.]+(:[0-9]+)?)([ \t]|$)")
    set(view --aspect ${CMAKE_MATCH_1})
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} "${TOOL}" "${dump}"
                          "${OUT}/${index}-${name}.png" ${view} --repeat 2 --stats
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  set(all "${out}\n${err}")
  file(WRITE "${OUT}/${index}-${name}.log" "${all}")
  if(NOT rc EQUAL 0)
    message(SEND_ERROR "rd_plain_eval_ab: ${name}: the tool exited ${rc} (${OUT}/${index}-${name}.log)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(NOT all MATCHES "${runRe}")
    message(SEND_ERROR "rd_plain_eval_ab: ${name}: no A/B line (${OUT}/${index}-${name}.log)")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  set(vertices "${CMAKE_MATCH_1}")
  set(differ "${CMAKE_MATCH_2}")
  set(fields "${CMAKE_MATCH_3}")
  set(past "${CMAKE_MATCH_4}")
  if(NOT all MATCHES "${triRe}")
    message(SEND_ERROR "rd_plain_eval_ab: ${name}: the A/B line has no triangle part (${OUT}/${index}-${name}.log)")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  set(tris "${CMAKE_MATCH_1}")
  set(tdiffer "${CMAKE_MATCH_2}")
  set(tfields "${CMAKE_MATCH_4}")
  set(tpast "${CMAKE_MATCH_6}")
  set(verdict "${CMAKE_MATCH_9}")
  string(REGEX MATCH "plain path A/B: [0-9]+ prelit[^\n]*" line "${all}")
  message(STATUS "rd_plain_eval_ab: ${name}: vertices: ${differ} differing words (${fields}), ${past} past the bound, of ${vertices}; triangles: ${tdiffer} differing words (${tfields}), ${tpast} past the bound, of ${tris}: ${line}")
  rd_fixture_require(${name} "${all}" plain_ab_vertices plain_ab_triangles plain_ab_cut)
  rd_fixture_quantity(plain_ab_cut "${all}" cut)
  if(cut STREQUAL "")
    set(cut 0)
  endif()
  math(EXPR cutTotal "${cutTotal} + ${cut}")
  math(EXPR total "${total} + ${vertices}")
  if(NOT verdict STREQUAL "pass")
    message(SEND_ERROR "rd_plain_eval_ab: ${name}: the gate refused: ${line}")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(total EQUAL 0)
  message(SEND_ERROR "rd_plain_eval_ab: no prelit vertex was compared over the list")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_plain_eval_ab: ${failures} failures")
endif()
message(STATUS "rd_plain_eval_ab: ${total} prelit vertices compared (${cutTotal} triangles by the region rule's cut path), the gate passed on every fixture")
