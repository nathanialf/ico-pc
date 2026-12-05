# rd_tail_depth_ab: the last step's screen draws on SCENE without its dead depth
# (port/render/rd_tail_depth.c; docs/port/WORK_BUFFERS.md, "The last step without SCENE's dead
# depth") against the depth and its writes kept, byte for byte, on the first two fixtures of the list
# (port/render/test/fixtures/lists/tail_depth.txt), rd_replay_tool --pass-dump --stats under the
# fades fold off (ICO_RD_FADES_FOLD=0: list 11's last sprites drawn into SCENE), the store plan
# (ICO_RD_STORE_PLAN=1) and its poison (ICO_RD_STORE_POISON=1: a depth or stencil load the plan
# leaves undefined clears to garbage, so a depth the unit wrongly called dead would show), the
# fixed-function blend (ICO_RD_BLEND=fixed).  Arms: 0 ICO_RD_TAIL_DEPTH=0, 1 =1 (both forms),
# at the Pixel 4 XL's setting also 2 =writes (form 1 alone: the dead Z writes off, the depth
# attached); with -DSABOTAGE=1 (rd_tail_depth_sabotage) arm 1 is =sabotage.  At:
#   p4xl    the Pixel 4 XL's Enhanced at its window (3040x1440, full height, a fractional scale)
#           under the tile class's fakes (ICO_VK_FAKE_LIMITS=moltenvk);
#   desk2x  Enhanced 2x at 4:3, full height, lavapipe's own class (a whole scale: form 2 takes
#           textured draws too);
#   nodual  the Pixel 4 XL's setting with no dual-source blending (ICO_VK_FAKE_NO_DUAL=1: the
#           two-pass blend's passes).
# With -DSABOTAGE=1 the Pixel 4 XL's setting and nodual: the self-test catches its own sabotage
# (the bars at FIX 0x7F without the depth), arm 1 is off for the run with "failed at texel" and
# the targets are arm 0's bytes.
# Per fixture and setting it asserts:
#   - every PNG of --pass-dump the same bytes in every arm (the same set of targets);
#   - the same draws; arm 1 no more passes than arm 0 (form 2 may join an open pass), arm 2 as
#     many;
#   - arm 0's "stats: tail depth off" with 0 draws changed;
#   - arm 1's "tail depth on (self-test passed", arm 2's the same with 0 draws without the depth
#     (where the self-test's way without the depth differed, "; without the depth refused: ...",
#     arm 1 keeps the writes off alone: lavapipe's linear path draws the corners' band apart
#     without a depth attached; printed);
#   - sabotage: arm 1 "off" with its self-test failed and 0 draws changed;
#   - the path ran: at the Pixel 4 XL's setting arm 1 shows the replays the fixture declares
#     (tail_replays); a fixture no setting ran fails;
# and over the list at the Pixel 4 XL's setting, without the sabotage, at least one draw changed
# in arm 1 and at least one dead Z write left out in arm 2.
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures'
# folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
# [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
rd_fixture_list("${LIST}" names)
# the A/B on the list's first two fixtures, the settings but p4xl on the first alone; the sabotage
# on the first (the mutation is the unit's start-up check's, refused the same on every frame).  No
# start-up check of the table (the unit's own is the tool's, ICO_RD_TAIL_DEPTH asks; the others cost
# about 25 s a run and leave their units off in both arms alike)
if(SABOTAGE)
  list(GET names 0 names)
else()
  list(SUBLIST names 0 2 names)
endif()
list(GET names 0 firstName)
list(LENGTH names ndumps)

set(args_p4xl --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
set(args_desk2x --enhanced --resolution 2x --aspect 1.3333 --full-height --present 1280x960)
set(args_nodual ${args_p4xl})
set(common ICO_RD_FADES_FOLD=0 ICO_RD_STORE_PLAN=1 ICO_RD_STORE_POISON=1 ICO_RD_BLEND=fixed)
set(env_p4xl ${common} ICO_VK_FAKE_LIMITS=moltenvk)
set(env_desk2x ${common})
set(env_nodual ${common} ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DUAL=1)
if(SABOTAGE)
  set(settings p4xl nodual)
else()
  set(settings p4xl desk2x nodual)
endif()
set(arm0 ICO_RD_TAIL_DEPTH=0)
if(SABOTAGE)
  set(arm1 ICO_RD_TAIL_DEPTH=sabotage)
else()
  set(arm1 ICO_RD_TAIL_DEPTH=1)
endif()
set(arm2 ICO_RD_TAIL_DEPTH=writes)

# (the output's semicolons read as commas: the list separator replaced)
# (the self-test's words greedily within the line: a failure's words name a case, no bracket)
set(specRe "stats: tail depth (on|off) \\(self-test ([^\n]*)\\): ([0-9]+) of ([0-9]+) replays with SCENE's depth dead in the last step, ([0-9]+) draws changed: ([0-9]+) dead Z writes left out, ([0-9]+) draws without the depth")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(changed_list 0)
set(writes_list 0)

foreach(index IN LISTS names)
  rd_fixture_expand(${index} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${index})
  set(checked FALSE)
  foreach(s IN LISTS settings)
    if(NOT s STREQUAL "p4xl" AND NOT index STREQUAL firstName)
      continue()
    endif()
    set(arms 0 1)
    if(s STREQUAL "p4xl" AND NOT SABOTAGE)
      set(arms 0 1 2)
    endif()
    set(skipped FALSE)
    foreach(arm IN LISTS arms)
      set(env ${env_${s}} ${arm${arm}} "ICO_RD_CHECKS_ONLY=none")
      set(dir "${OUT}/${index}-${s}-${arm}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env}
                              "${TOOL}" "${dump}" - --pass-dump "${dir}" --stats ${args_${s}}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      if(NOT rc EQUAL 0 AND arm EQUAL 0 AND "${err}" MATCHES "cannot show")
        message(STATUS "${index} ${s}: skipped (drawn narrower than the setting's aspect)")
        set(skipped TRUE)
        break()
      endif()
      string(REPLACE ";" "," flat "${out}")
      if(NOT rc EQUAL 0 OR NOT flat MATCHES "${specRe}")
        message(SEND_ERROR "${index} ${s} arm ${arm}: exit ${rc}, no tail depth line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${specRe}" m "${flat}")
      set(word_${arm} "${CMAKE_MATCH_1}")
      set(test_${arm} "${CMAKE_MATCH_2}")
      set(replays_${arm} "${CMAKE_MATCH_3}")
      set(changed_${arm} "${CMAKE_MATCH_5}")
      set(writes_${arm} "${CMAKE_MATCH_6}")
      set(nodepth_${arm} "${CMAKE_MATCH_7}")
      set(out_${arm} "${out}")
      set(draws_${arm} -1)
      set(passes_${arm} -1)
      if(flat MATCHES "${drawsRe}")
        set(draws_${arm} "${CMAKE_MATCH_1}")
        set(passes_${arm} "${CMAKE_MATCH_2}")
      endif()
    endforeach()
    if(skipped)
      continue()
    endif()
    set(tag "${index} ${s}")
    if(s STREQUAL "p4xl" AND NOT SABOTAGE)
      rd_fixture_require(${index} "${out_1}" tail_replays)
    endif()
    set(checked TRUE)
    # the words and the counts
    if(NOT word_0 STREQUAL "off" OR NOT changed_0 EQUAL 0)
      message(SEND_ERROR "${tag}: arm 0 (${arm0}) says ${word_0} with ${changed_0} draws changed")
      math(EXPR failures "${failures} + 1")
    endif()
    if(SABOTAGE)
      if(NOT word_1 STREQUAL "off" OR NOT changed_1 EQUAL 0 OR NOT test_1 MATCHES "^failed at texel")
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) with ${changed_1} draws changed (want off, failed at texel, 0)")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      if(NOT word_1 STREQUAL "on" OR NOT test_1 MATCHES "^passed")
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) (want on, passed)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(NOT draws_0 EQUAL draws_1 OR draws_0 LESS 0 OR passes_1 GREATER passes_0)
      message(SEND_ERROR "${tag}: draws ${draws_0}/${draws_1}, passes ${passes_0}/${passes_1} (arm 0/arm 1: want the same draws, no more passes)")
      math(EXPR failures "${failures} + 1")
    endif()
    list(FIND arms 2 has2)
    set(cmp 1)
    if(has2 GREATER -1)
      set(cmp 1 2)
      if(NOT word_2 STREQUAL "on" OR NOT nodepth_2 EQUAL 0 OR NOT draws_0 EQUAL draws_2 OR NOT passes_0 EQUAL passes_2)
        message(SEND_ERROR "${tag}: arm 2 (${arm2}) says ${word_2} with ${nodepth_2} draws without the depth, draws ${draws_2}, passes ${passes_2} (want on, 0, ${draws_0}, ${passes_0})")
        math(EXPR failures "${failures} + 1")
      endif()
      math(EXPR writes_list "${writes_list} + ${writes_2}")
    endif()
    if(s STREQUAL "p4xl" AND NOT SABOTAGE)
      math(EXPR changed_list "${changed_list} + ${changed_1}")
    endif()
    # every target byte for byte, each arm against arm 0
    set(d0 "${OUT}/${index}-${s}-0")
    file(GLOB pngs0 RELATIVE "${d0}" "${d0}/*.png")
    list(SORT pngs0)
    list(LENGTH pngs0 np)
    foreach(arm IN LISTS cmp)
      set(dA "${OUT}/${index}-${s}-${arm}")
      file(GLOB pngsA RELATIVE "${dA}" "${dA}/*.png")
      list(SORT pngsA)
      if(np EQUAL 0 OR NOT "${pngs0}" STREQUAL "${pngsA}")
        message(SEND_ERROR "${tag}: the targets written differ or none: ${pngs0} against ${pngsA} (arm ${arm})")
        math(EXPR failures "${failures} + 1")
      endif()
      foreach(png IN LISTS pngs0)
        if(NOT EXISTS "${dA}/${png}")
          continue()
        endif()
        execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${d0}/${png}" "${dA}/${png}"
                        RESULT_VARIABLE same)
        if(NOT same EQUAL 0)
          message(SEND_ERROR "${tag}: ${png} differs (${arm0} against ${arm${arm}})")
          math(EXPR failures "${failures} + 1")
        endif()
      endforeach()
    endforeach()
    if(test_1 MATCHES "without the depth refused: [^)]*")
      message(STATUS "${tag}: arm 1's self-test ${CMAKE_MATCH_0} (the writes off alone)")
    endif()
    message(STATUS "${tag}: ${np} targets, arm 1: ${replays_1} replays with the dead depth, ${changed_1} draws changed (${writes_1} writes off, ${nodepth_1} without the depth), passes ${passes_0} -> ${passes_1}")
  endforeach()
  if(NOT checked)
    message(SEND_ERROR "${index}: no setting ran it (each drawn narrower than its aspect)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(NOT SABOTAGE)
  message(STATUS "rd_tail_depth_ab p4xl: ${changed_list} draws changed over ${ndumps} fixtures, ${writes_list} dead Z writes left out with the writes alone")
  if(changed_list EQUAL 0)
    message(SEND_ERROR "p4xl: no draw changed over the list")
    math(EXPR failures "${failures} + 1")
  endif()
  if(writes_list EQUAL 0)
    message(SEND_ERROR "p4xl: no dead Z write left out over the list with the writes alone")
    math(EXPR failures "${failures} + 1")
  endif()
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_tail_depth_ab: ${failures} failures over ${ndumps} fixtures")
endif()
