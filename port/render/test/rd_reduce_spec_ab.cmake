# rd_reduce_spec_ab: the reduction drawn by its own entry at scale 1 (port/render/rd_reduce_spec.c,
# fx_reduce_ps: fx_sprite_ps's reduction path alone) against fx_sprite_ps, byte for byte, on
# every fixture of the list (port/render/test/fixtures/lists/reduce_spec.txt: committed frames
# with no art, docs/port/TESTING_FIXTURES.md), rd_replay_tool --pass-dump --stats, arm 0
# ICO_RD_REDUCE_SPEC=0 against arm 1 ICO_RD_REDUCE_SPEC=1 (ICO_RD_REDUCE_SPEC=sabotage with
# -DSABOTAGE=1), at:
#   mali    the Mali-G52's setting (TESTING.md's mali profile: Original at 1x, half height,
#           presented at 1612x720; the reporter's);
#   orig    Original 4:3 at 1x, half height, lavapipe's own class;
#   full    Original 4:3 at 1x, full height (one SCENE row a DISPLAY row).
# Every setting with ICO_RD_UINT_VIEW=0: lavapipe keeps the desktop class under the Mali fakes,
# whose SCENE has the RGBA8_UINT view and so draws the reduction by fx_sprite_u_ps (the twin
# fx_reduce_ps does not replace); the tile-based classes have no such view (rd_profile.c).
# With -DSABOTAGE=1 (rd_reduce_spec_sabotage) the Mali's setting alone.
# Per fixture and setting it asserts:
#   - every PNG of --pass-dump the same bytes in both arms (the same set of targets);
#   - the same draws and passes ("stats: N draws, M passes");
#   - arm 0's "stats: reduce spec off" with 0 reductions by fx_reduce_ps;
#   - arm 1's "reduce spec on (self-test passed" with every reduction seen drawn by it (a
#     reduction the gate refuses fails here: at scale 1 every one is in the form);
#   - sabotage: arm 1 "off" with its self-test failed and 0 reductions by it (the mutation
#     caught);
#   - the path ran: at the Mali's setting arm 1 shows the reductions the fixture declares
#     (reduce_spec_seen, on the fixture or its list line) and, without the sabotage, the ones
#     by fx_reduce_ps (reduce_spec_taken); a fixture no setting ran fails;
# and over the list, at least one reduction seen at every setting and, without the sabotage,
# drawn by fx_reduce_ps.
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures'
# folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
# [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
rd_fixture_list("${LIST}" names)
list(LENGTH names ndumps)

set(args_mali --resolution 1x --present 1612x720)
set(args_orig --aspect 4:3)
set(args_full --aspect 4:3 --full-height)
set(env_mali ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_API=1.1
             ICO_VK_FAKE_NO_DUAL=1 ICO_VK_FAKE_NO_VERTEX_STORES=1 ICO_VK_FAKE_NO_DST=1
             ICO_VK_FAKE_NO_DYNAMIC=1 ICO_RD_UINT_VIEW=0)
set(env_orig ICO_RD_UINT_VIEW=0)
set(env_full ICO_RD_UINT_VIEW=0)
if(SABOTAGE)
  set(settings mali)
else()
  set(settings mali orig full)
endif()
# (the full-height frame has no reduction of list 12's: its picture is held the same, its
# count is not asked for)
set(needSeen ${settings})
list(REMOVE_ITEM needSeen full)
set(arm0 ICO_RD_REDUCE_SPEC=0)
if(SABOTAGE)
  set(arm1 ICO_RD_REDUCE_SPEC=sabotage)
else()
  set(arm1 ICO_RD_REDUCE_SPEC=1)
endif()

# (the output's semicolons read as commas: the list separator replaced)
set(specRe "stats: reduce spec (on|off) \\(self-test ([^)]*)\\): ([0-9]+) reductions by fx_reduce_ps of ([0-9]+)[;,]")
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
    set(skipped FALSE)
    foreach(arm 0 1)
      set(env ${env_${s}} ${arm${arm}})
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
        message(SEND_ERROR "${index} ${s} arm ${arm}: exit ${rc}, no reduce spec line:\n${out}\n${err}")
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
    # the path ran: the reductions the fixture declares, and the ones by fx_reduce_ps
    if(s STREQUAL "mali")
      if(SABOTAGE)
        rd_fixture_require(${index} "${out_1}" reduce_spec_seen)
      else()
        rd_fixture_require(${index} "${out_1}" reduce_spec_seen reduce_spec_taken)
      endif()
    endif()
    set(checked TRUE)
    # the words and the counts
    if(NOT word_0 STREQUAL "off" OR NOT taken_0 EQUAL 0)
      message(SEND_ERROR "${tag}: arm 0 (${arm0}) says ${word_0} with ${taken_0} reductions by fx_reduce_ps")
      math(EXPR failures "${failures} + 1")
    endif()
    if(SABOTAGE)
      if(NOT word_1 STREQUAL "off" OR NOT taken_1 EQUAL 0)
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} with ${taken_1} reductions by fx_reduce_ps (want off, 0)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(SABOTAGE AND NOT test_1 MATCHES "^failed at texel")
        message(SEND_ERROR "${tag}: the sabotaged self-test says \"${test_1}\" (want failed at texel)")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      if(NOT word_1 STREQUAL "on" OR NOT test_1 MATCHES "^passed" OR NOT taken_1 EQUAL seen_1)
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) with ${taken_1} of ${seen_1} reductions by fx_reduce_ps (want on, passed, every one)")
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
    message(STATUS "${tag}: ${np} targets, ${seen_1} reductions seen, ${taken_1} by fx_reduce_ps")
  endforeach()
  if(NOT checked)
    message(SEND_ERROR "${index}: no setting ran it (each drawn narrower than its aspect)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
foreach(s IN LISTS needSeen)
  message(STATUS "rd_reduce_spec_ab ${s}: ${taken_${s}} of ${seen_${s}} reductions by fx_reduce_ps over ${ndumps} fixtures")
  if(seen_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no reduction seen over the list (every frame at 1x has list 12's)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(NOT SABOTAGE AND taken_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no reduction drawn by fx_reduce_ps over the list")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_reduce_spec_ab: ${failures} failures over ${ndumps} fixtures")
endif()
