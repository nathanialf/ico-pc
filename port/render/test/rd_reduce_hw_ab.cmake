# rd_reduce_hw_ab: the reduction above 1x drawn by its own entry (port/render/rd_reduce_hw.c,
# sprite_reduce_ps: sprite_ps without DATE, the above-1x kernel and the GS's levels) against
# sprite_ps, byte for byte, on every fixture of the list (port/render/test/fixtures/lists/
# reduce_hw.txt: committed frames with no art, docs/port/TESTING_FIXTURES.md), rd_replay_tool
# --pass-dump --stats, arm 0 ICO_RD_REDUCE_HW=0 against arm 1 ICO_RD_REDUCE_HW=1
# (ICO_RD_REDUCE_HW=sabotage with -DSABOTAGE=1), at:
#   phone   the PowerVR phone's Resolution Auto (Enhanced, 2364x1080, full height, Full pixel,
#           presented at 2364x1080) under the tile class's fakes (ICO_VK_FAKE_LIMITS=moltenvk);
#   desk2x  Enhanced 2x at 4:3, full height, lavapipe's own class;
#   (Enhanced 3x is not run: the phone's fractional scale and 2x hold the kernel's
#   arithmetic, which is per pixel; it cost a quarter of the test)
#   nodual  the phone's setting with no dual-source blending (ICO_VK_FAKE_NO_DUAL=1: the
#           _nodual entry).
# The phone's setting on the list's first two fixtures (the aura frame, the shadow drawn at
# 21:9: every frame above 1x draws the one reduction of list 12, and the kernel's arithmetic is
# per pixel), desk2x and nodual on the first alone; the rest of the list is
# rd_sstr_own_run_ab's. Both arms run only the lamps' start-up check and the unit's own
# (ICO_RD_CHECKS_ONLY=lamps,reduce above 1x: the other units' checks cost about 25 s a replay
# and leave those units off in both arms alike, so the pair differs by the unit alone).
# With -DSABOTAGE=1 (rd_reduce_hw_sabotage) the phone's setting alone on the first fixture.
# Per fixture and setting it asserts:
#   - every PNG of --pass-dump the same bytes in both arms (the same set of targets);
#   - the same draws and passes ("stats: N draws, M passes");
#   - arm 0's "stats: reduce hw off" with 0 reductions by sprite_reduce_ps;
#   - arm 1's "reduce hw on (self-test passed" with every reduction above 1x seen drawn by it;
#   - sabotage: arm 1 "off" with its self-test failed and 0 reductions by it (the mutation
#     caught);
#   - the path ran: at the phone's setting arm 1 shows the reductions the fixture declares
#     (reduce_hw_seen) and, without the sabotage, the ones by sprite_reduce_ps
#     (reduce_hw_taken); a fixture no setting ran fails;
# and over the list, at least one reduction seen at every setting and, without the sabotage,
# drawn by sprite_reduce_ps.
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures'
# folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
# [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
rd_fixture_list("${LIST}" names)
# the sabotage twin on the list's first fixture alone: the mutation is the unit's own start-up
# check's, refused the same on every frame (the A/B holds the list)
if(SABOTAGE)
  list(GET names 0 names)
else()
  list(SUBLIST names 0 2 names)
endif()
set(firstName "")
list(GET names 0 firstName)
list(LENGTH names ndumps)

set(args_phone --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
set(args_desk2x --enhanced --resolution 2x --aspect 1.3333 --full-height --present 1280x960)
set(args_nodual ${args_phone})
set(env_phone ICO_VK_FAKE_LIMITS=moltenvk)
set(env_desk2x "")
set(env_nodual ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DUAL=1)
if(SABOTAGE)
  set(settings phone)
else()
  set(settings phone desk2x nodual)
endif()
set(needSeen ${settings})
set(checksOnly "ICO_RD_CHECKS_ONLY=lamps,reduce above 1x")
set(arm0 ICO_RD_REDUCE_HW=0)
if(SABOTAGE)
  set(arm1 ICO_RD_REDUCE_HW=sabotage)
else()
  set(arm1 ICO_RD_REDUCE_HW=1)
endif()

# (the output's semicolons read as commas: the list separator replaced)
set(specRe "stats: reduce hw (on|off) \\(self-test ([^)]*)\\): ([0-9]+) reductions above 1x by sprite_reduce_ps of ([0-9]+)[;,]")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
foreach(s IN LISTS settings)
  set(seen_${s} 0)
  set(taken_${s} 0)
endforeach()

foreach(index IN LISTS names)
  rd_fixture_expand(${index} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${index})
  set(checked FALSE)
  foreach(s IN LISTS settings)
    if(NOT s STREQUAL "phone" AND NOT index STREQUAL firstName)
      continue()
    endif()
    set(skipped FALSE)
    foreach(arm 0 1)
      set(env ${env_${s}} ${arm${arm}} "${checksOnly}")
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
        message(SEND_ERROR "${index} ${s} arm ${arm}: exit ${rc}, no reduce hw line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${specRe}" m "${flat}")
      set(word_${arm} "${CMAKE_MATCH_1}")
      set(test_${arm} "${CMAKE_MATCH_2}")
      set(taken_${arm} "${CMAKE_MATCH_3}")
      set(seen_${arm} "${CMAKE_MATCH_4}")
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
    # the path ran: the reductions the fixture declares, and the ones by sprite_reduce_ps
    if(s STREQUAL "phone")
      if(SABOTAGE)
        rd_fixture_require(${index} "${out_1}" reduce_hw_seen)
      else()
        rd_fixture_require(${index} "${out_1}" reduce_hw_seen reduce_hw_taken)
      endif()
    endif()
    set(checked TRUE)
    # the words and the counts
    if(NOT word_0 STREQUAL "off" OR NOT taken_0 EQUAL 0)
      message(SEND_ERROR "${tag}: arm 0 (${arm0}) says ${word_0} with ${taken_0} reductions by sprite_reduce_ps")
      math(EXPR failures "${failures} + 1")
    endif()
    if(SABOTAGE)
      if(NOT word_1 STREQUAL "off" OR NOT taken_1 EQUAL 0)
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} with ${taken_1} reductions by sprite_reduce_ps (want off, 0)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(SABOTAGE AND NOT test_1 MATCHES "^failed at texel")
        message(SEND_ERROR "${tag}: the sabotaged self-test says \"${test_1}\" (want failed at texel)")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      if(NOT word_1 STREQUAL "on" OR NOT test_1 MATCHES "^passed" OR NOT taken_1 EQUAL seen_1)
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) with ${taken_1} of ${seen_1} reductions by sprite_reduce_ps (want on, passed, every one)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(NOT seen_0 EQUAL seen_1 OR NOT draws_0 EQUAL draws_1 OR NOT passes_0 EQUAL passes_1 OR draws_0 LESS 0)
      message(SEND_ERROR "${tag}: reductions seen ${seen_0}/${seen_1}, draws ${draws_0}/${draws_1}, passes ${passes_0}/${passes_1} (arm 0/arm 1: want equal)")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR seen_${s} "${seen_${s}} + ${seen_1}")
    math(EXPR taken_${s} "${taken_${s}} + ${taken_1}")
    # every target byte for byte
    set(d0 "${OUT}/${index}-${s}-0")
    set(d1 "${OUT}/${index}-${s}-1")
    file(GLOB pngs0 RELATIVE "${d0}" "${d0}/*.png")
    file(GLOB pngs1 RELATIVE "${d1}" "${d1}/*.png")
    list(SORT pngs0)
    list(SORT pngs1)
    list(LENGTH pngs0 np)
    if(np EQUAL 0 OR NOT "${pngs0}" STREQUAL "${pngs1}")
      message(SEND_ERROR "${tag}: the targets written differ or none: ${pngs0} against ${pngs1}")
      math(EXPR failures "${failures} + 1")
    endif()
    foreach(png IN LISTS pngs0)
      if(NOT EXISTS "${d1}/${png}")
        continue()
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${d0}/${png}" "${d1}/${png}"
                      RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${tag}: ${png} differs (${arm0} against ${arm1})")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
    message(STATUS "${tag}: ${np} targets, ${seen_1} reductions seen, ${taken_1} by sprite_reduce_ps")
  endforeach()
  if(NOT checked)
    message(SEND_ERROR "${index}: no setting ran it (each drawn narrower than its aspect)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
foreach(s IN LISTS needSeen)
  message(STATUS "rd_reduce_hw_ab ${s}: ${taken_${s}} of ${seen_${s}} reductions by sprite_reduce_ps over ${ndumps} fixtures")
  if(seen_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no reduction seen over the list (every frame above 1x has list 12's)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(NOT SABOTAGE AND taken_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no reduction drawn by sprite_reduce_ps over the list")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_reduce_hw_ab: ${failures} failures over ${ndumps} fixtures")
endif()
