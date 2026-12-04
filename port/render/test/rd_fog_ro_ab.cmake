# rd_fog_ro_ab: the fog reading SCENE's depth in place in SCENE's read-only pass
# (port/render/rd_fog_ro.c) against the fog from a copy of the depth (fog early's held form, or
# the fog's own pass), byte for byte, on every fixture of the list
# (port/render/test/fixtures/lists/fog_early.txt: committed frames with no art,
# docs/port/TESTING_FIXTURES.md), rd_replay_tool --pass-dump --stats --repeat 2, both arms with
# the fog inside SCENE's pass (ICO_RD_FOG_EARLY=1), arm 0 ICO_RD_FOG_RO=0 against arm 1
# ICO_RD_FOG_RO=1 (ICO_RD_FOG_RO=sabotage with -DSABOTAGE=1), at:
#   p4xl    the Pixel 4 XL's Enhanced at its window (3040x1440, full height) under the tile
#           class's fakes without the local read (ICO_VK_FAKE_LIMITS=moltenvk
#           ICO_VK_FAKE_NO_DST=1): the fog reads the depth in place, as on the phone;
#   legacy  the same on the VkRenderPass path (ICO_VK_LEGACY_PASSES=1: the phone's, its
#           read-only depth stored with STORE_OP_NONE where the device offers it);
#   nodual  the Pixel 4 XL's setting without dual-source blending (ICO_VK_FAKE_NO_DUAL=1: the
#           fog's LERP as the two-pass blend's pair, both passes in the read-only pass).
# Per fixture and setting it asserts:
#   - every PNG of --pass-dump the same bytes in both arms (the same set of targets);
#   - the same draws ("stats: N draws, M passes"), arm 1 no more passes than arm 0 (a fog read
#     here draws in SCENE's pass, not a pass of its own);
#   - arm 0 "stats: fog in place off" with no fog read in place;
#   - arm 1 "stats: fog in place on (self-test passed", or with -DSABOTAGE=1 "off (self-test
#     failed at texel" with no fog read in place and the same passes as arm 0;
# and over the list, at every setting without the sabotage, at least one fog read in place
# (held or here): the path ran.  A fixture the plan refuses (a Z write after the fog before
# SCENE's pass ends) prints its reason and stays on the copy, the same checks.
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures'
# folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
# [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
rd_fixture_list("${LIST}" names)
list(LENGTH names ndumps)

set(args_p4xl --enhanced --resolution 3040x1440 --full-height --present 3040x1440 --repeat 2)
set(args_legacy ${args_p4xl})
set(args_nodual ${args_p4xl})
set(env_p4xl ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(env_legacy ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_VK_LEGACY_PASSES=1)
set(env_nodual ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1)
if(SABOTAGE)
  set(settings p4xl legacy)
else()
  set(settings p4xl legacy nodual)
endif()
set(arm0 ICO_RD_FOG_EARLY=1 ICO_RD_FOG_RO=0)
if(SABOTAGE)
  set(arm1 ICO_RD_FOG_EARLY=1 ICO_RD_FOG_RO=sabotage)
else()
  set(arm1 ICO_RD_FOG_EARLY=1 ICO_RD_FOG_RO=1)
endif()

# (the output's semicolons read as commas; the self-test's words taken greedily within the line)
set(roRe "stats: fog in place (on|off|not applicable) \\(self-test ([^\n]*)\\): ([0-9]+) held, ([0-9]+) here, ([0-9]+) by a copy or its own pass([^\n]*)")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
foreach(s IN LISTS settings)
  set(read_${s} 0)
endforeach()

foreach(index IN LISTS names)
  rd_fixture_expand(${index} "${OUT}/fixtures" dump)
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
      if(NOT rc EQUAL 0 OR NOT flat MATCHES "${roRe}")
        message(SEND_ERROR "${index} ${s} arm ${arm}: exit ${rc}, no fog in place line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${roRe}" m "${flat}")
      set(word_${arm} "${CMAKE_MATCH_1}")
      set(test_${arm} "${CMAKE_MATCH_2}")
      set(held_${arm} "${CMAKE_MATCH_3}")
      set(here_${arm} "${CMAKE_MATCH_4}")
      set(kept_${arm} "${CMAKE_MATCH_5}")
      set(last_${arm} "${CMAKE_MATCH_6}")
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
    set(checked TRUE)
    set(tag "${index} ${s}")
    math(EXPR read0 "${held_0} + ${here_0}")
    math(EXPR read1 "${held_1} + ${here_1}")
    if(NOT word_0 STREQUAL "off" OR NOT read0 EQUAL 0)
      message(SEND_ERROR "${tag}: arm 0 (${arm0}) says ${word_0} with ${read0} fogs read in place")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT draws_0 EQUAL draws_1 OR draws_0 LESS 0)
      message(SEND_ERROR "${tag}: draws ${draws_0}/${draws_1} (arm 0/arm 1: want equal)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(SABOTAGE)
      if(NOT word_1 STREQUAL "off" OR NOT read1 EQUAL 0 OR NOT test_1 MATCHES "^failed at texel")
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) with ${read1} fogs read in place (want off, failed at texel, 0)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(NOT passes_0 EQUAL passes_1)
        message(SEND_ERROR "${tag}: passes ${passes_0}/${passes_1} with the path refused (want equal)")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      if(NOT word_1 STREQUAL "on" OR NOT test_1 MATCHES "^passed")
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) (want on, passed)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(passes_1 GREATER passes_0 OR passes_1 LESS 0)
        message(SEND_ERROR "${tag}: passes ${passes_0} against ${passes_1} (want no more)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    math(EXPR read_${s} "${read_${s}} + ${read1}")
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
    message(STATUS "${tag}: ${np} targets, ${held_1} held and ${here_1} here in place, ${kept_1} by a copy${last_1}, passes ${passes_0} -> ${passes_1}")
  endforeach()
  if(NOT checked)
    message(SEND_ERROR "${index}: no setting ran it (each drawn narrower than its aspect)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
foreach(s IN LISTS settings)
  message(STATUS "rd_fog_ro_ab ${s}: ${read_${s}} fogs read in place over ${ndumps} fixtures")
  if(NOT SABOTAGE AND read_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no fog read in place over the list")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_fog_ro_ab: ${failures} failures over ${ndumps} fixtures")
endif()
