# rd_fog_ztest_ab: the fog's Z test by the depth test (port/render/rd_fog_ztest.c,
# port/shaders/fog_straight.hlsl FOG_ZTEST: fog_straight_zt_ps, the pipeline's test GEQUAL on SCENE's
# depth bound in the fog's pass) against fog_straight_ps's own discard, byte for byte, on one committed
# frame with no art (-DFIXTURE, docs/port/TESTING_FIXTURES.md), rd_replay_tool --pass-dump --stats
# --repeat 2 (the stats from the second replay: the first fogged replay takes the fog's probe, drawn as
# at 1x, which fog_straight_ps's gate refuses), the fog inside SCENE's pass and fog_straight_ps on in
# both arms (ICO_RD_FOG_EARLY=1 ICO_RD_FOG_STRAIGHT=1), arm 0 ICO_RD_FOG_ZTEST=0 against arm 1
# ICO_RD_FOG_ZTEST=1 (=sabotage with -DSABOTAGE=1; the tool runs the unit's self-test only where the
# word is set), at:
#   p4xl    a 960x672 window, full height (1.5x the GS frame: above 1x as on the phone, a seventh of
#           the Pixel 4 XL's Enhanced texels, so the test stays under 20 s on lavapipe; the unit's
#           gate and compare do not depend on the size) under the tile class's fakes without the
#           local read (ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1, as on the phone);
#   nodual  the same without dual-source blending (ICO_VK_FAKE_NO_DUAL=1: the fog's colour and alpha
#           passes, fog_straight_zt_ps_nodual).
# It asserts, per setting: every target dumped the same bytes in both arms; the same draws and
# passes; the same fogs drawn by fog_straight_ps, each seen by the unit in arm 1; arm 0 off with none
# by the depth test and none counted (not asked: the draw left as it came); arm 1 on, its self-test passed,
# and some fogs drawn by it (the path ran), none more than seen.  With -DSABOTAGE=1 (p4xl alone):
# arm 1 off, its self-test "failed at texel" with the depth test drawn in its second replay (the
# check caught the form's wrong bytes), none drawn by it in play, the same bytes.  Two replays of one
# frame an arm and setting, about 3 s a run on lavapipe under the validation layer: rd_fog_ztest_ab four runs, under 20 s;
# rd_fog_ztest_sabotage two, about 8 s.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures' folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DFIXTURE=<name> -DOUT=<a folder> [-DSABOTAGE=1 | -DDEFAULT=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
rd_fixture_expand(${FIXTURE} "${OUT}/fixtures" dump)
set(args --enhanced --resolution 960x672 --full-height --present 960x672 --repeat 2 --stats)
set(env_p4xl ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(env_nodual ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1)
set(env_all ICO_RD_FOG_EARLY=1 ICO_RD_FOG_STRAIGHT=1)
set(arm0 ICO_RD_FOG_ZTEST=0)
if(SABOTAGE)
  set(settings p4xl)
  set(arm1 ICO_RD_FOG_ZTEST=sabotage)
else()
  set(settings p4xl nodual)
  set(arm1 ICO_RD_FOG_ZTEST=1)
endif()
# both arms run the checks these units ride alone (the lamps', inside which the table's later checks
# run, the fog inside SCENE's pass, fog_straight_ps's and this one's): every other unit's check
# skipped and its unit off in both arms alike (ICO_RD_CHECKS_ONLY, docs/port/TESTING.md)
set(only "ICO_RD_CHECKS_ONLY=lamps,fog early,fog straight,fog ztest")
# (the output's semicolons read as commas; the self-test's words name no bracket)
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(fztRe "stats: fog ztest (on|off) \\(self-test ([^\n]*)\\): ([0-9]+) of ([0-9]+) fogs by fog_straight_zt_ps")
# -DDEFAULT=1 (rd_fog_ztest_default): one run at p4xl with no ICO_RD_FOG_ZTEST, the game's start-up
# checks in its order (--game-selftests: the table reaches this unit's check), held to the build's
# default, off: the start's state line off by the build's default with its self-test not run, no
# self-test line, no fog drawn by the depth test and none counted by it (the draw path as before the
# unit), while fog_straight_ps draws the fog (where the form would apply).  About 4 s on lavapipe.
if(DEFAULT)
  set(dir "${OUT}/${FIXTURE}-default")
  file(REMOVE_RECURSE "${dir}")
  file(MAKE_DIRECTORY "${dir}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=ICO_RD_FOG_ZTEST ${env_p4xl} ${env_all}
                          "${only}" "${TOOL}" "${dump}" "${dir}/picture.png" ${args} --game-selftests
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  file(WRITE "${dir}.txt" "${out}\n--- stderr ---\n${err}")
  string(REPLACE ";" "," flat "${out}\n${err}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "default: exit ${rc} (${dir}.txt)")
  endif()
  set(stateRe "rd: fog ztest: the fog's Z test by the depth test[^\n]*: off \\(the build's default, off in every build: a test switch, ICO_RD_FOG_ZTEST=1 asks for it, self-test not run yet\\)")
  if(NOT flat MATCHES "${stateRe}")
    message(SEND_ERROR "default: no state line off by the build's default with its self-test not run (${dir}.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(flat MATCHES "rd: fog ztest: (self-test of|the fog drawn by the depth test)[^\n]*")
    message(SEND_ERROR "default: ${CMAKE_MATCH_0} (want no self-test and no fog by the depth test; ${dir}.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(NOT flat MATCHES "${fztRe}" OR NOT CMAKE_MATCH_1 STREQUAL "off" OR
     NOT CMAKE_MATCH_2 STREQUAL "not run" OR NOT CMAKE_MATCH_3 EQUAL 0 OR NOT CMAKE_MATCH_4 EQUAL 0)
    message(SEND_ERROR "default: stats '${CMAKE_MATCH_0}' (want off, self-test not run, 0 of 0: the draw uncounted; ${dir}.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(NOT flat MATCHES "stats: fog straight on \\([^\n]*\\): ([0-9]+) of ([0-9]+) fogs by fog_straight_ps" OR
     CMAKE_MATCH_1 EQUAL 0)
    message(SEND_ERROR "default: no fog drawn by fog_straight_ps (the path the form would take did not run; ${dir}.txt)")
    math(EXPR failures "${failures} + 1")
  else()
    message(STATUS "default: fog ztest off, self-test not run; ${CMAKE_MATCH_1} of ${CMAKE_MATCH_2} fogs by fog_straight_ps")
  endif()
  if(failures GREATER 0)
    message(FATAL_ERROR "rd_fog_ztest_default: ${failures} failures")
  endif()
  return()
endif()
foreach(s IN LISTS settings)
  foreach(arm 0 1)
    set(dir "${OUT}/${FIXTURE}-${s}-${arm}")
    file(REMOVE_RECURSE "${dir}")
    file(MAKE_DIRECTORY "${dir}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${s}} ${env_all} ${arm${arm}} "${only}"
                            "${TOOL}" "${dump}" - --pass-dump "${dir}" ${args}
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(rc EQUAL 77)
      message(STATUS "SKIP: no device: ${err}")
      return()
    endif()
    file(WRITE "${dir}.txt" "${out}\n--- stderr ---\n${err}")
    string(REPLACE ";" "," flat "${out}")
    if(NOT rc EQUAL 0 OR NOT flat MATCHES "${fztRe}")
      message(FATAL_ERROR "${s} arm ${arm} (${arm${arm}}): exit ${rc}, no fog ztest line (${dir}.txt)")
    endif()
    set(word_${arm} "${CMAKE_MATCH_1}")
    set(test_${arm} "${CMAKE_MATCH_2}")
    set(taken_${arm} "${CMAKE_MATCH_3}")
    set(seen_${arm} "${CMAKE_MATCH_4}")
    set(straight_${arm} -1)
    if(flat MATCHES "stats: fog straight on \\([^\n]*\\): ([0-9]+) of [0-9]+ fogs by fog_straight_ps")
      set(straight_${arm} "${CMAKE_MATCH_1}")
    endif()
    set(draws_${arm} -1)
    set(passes_${arm} -2)
    if(flat MATCHES "${drawsRe}")
      set(draws_${arm} "${CMAKE_MATCH_1}")
      set(passes_${arm} "${CMAKE_MATCH_2}")
    endif()
  endforeach()
  set(tag "${FIXTURE} ${s}")
  if(NOT draws_0 EQUAL draws_1 OR NOT passes_0 EQUAL passes_1)
    message(SEND_ERROR "${tag}: draws ${draws_0}/${draws_1}, passes ${passes_0}/${passes_1} (want the same)")
    math(EXPR failures "${failures} + 1")
  endif()
  # the same fogs drawn by fog_straight_ps in both arms, each seen by the unit where asked (arm 1);
  # not asked (arm 0) none counted: the draw left as it came
  if(NOT straight_0 EQUAL straight_1 OR NOT seen_1 EQUAL straight_1 OR seen_1 EQUAL 0)
    message(SEND_ERROR "${tag}: fogs by fog_straight_ps ${straight_0}/${straight_1}, seen by the unit ${seen_1} (want the same, above 0)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(NOT word_0 STREQUAL "off" OR NOT taken_0 EQUAL 0 OR NOT seen_0 EQUAL 0)
    message(SEND_ERROR "${tag}: arm 0 (${arm0}) says ${word_0} with ${taken_0} of ${seen_0} by the depth test (want off, 0 of 0)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(SABOTAGE)
    set(sabDrawn 0)
    if(test_1 MATCHES "^failed at texel [0-9]+ of the band: [0-9A-F]+ for [0-9A-F]+, ([0-9]+) fog draws by the depth test")
      set(sabDrawn "${CMAKE_MATCH_1}")
    endif()
    if(NOT word_1 STREQUAL "off" OR NOT taken_1 EQUAL 0 OR sabDrawn EQUAL 0)
      message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) with ${taken_1} by the depth test (want off, failed at texel with the form drawn in the self-test, 0 in play)")
      math(EXPR failures "${failures} + 1")
    endif()
  elseif(NOT word_1 STREQUAL "on" OR NOT test_1 MATCHES "^passed" OR taken_1 EQUAL 0 OR
         taken_1 GREATER seen_1)
    message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) with ${taken_1} of ${seen_1} by the depth test (want on, passed, above 0: the path ran)")
    math(EXPR failures "${failures} + 1")
  endif()
  # every target byte for byte
  set(d0 "${OUT}/${FIXTURE}-${s}-0")
  set(d1 "${OUT}/${FIXTURE}-${s}-1")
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
  message(STATUS "${tag}: ${np} targets; ${taken_1} of ${seen_1} fogs by the depth test (self-test ${test_1})")
endforeach()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_fog_ztest_ab: ${failures} failures")
endif()
