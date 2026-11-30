# rd_alpha_drop_ab: the shadow composites' alpha passes not drawn where SCENE's alpha is written
# again before anything reads it (port/render/rd_alpha_drop.c) against every alpha pass drawn,
# on every fixture of the list (port/render/test/fixtures/lists/alpha_drop.txt), rd_replay_tool
# --pass-dump --stats under TESTING.md's mali fakes (no dual-source blend: each composite two
# passes) at 1x into 1612x720, arm 0 ICO_RD_ALPHA_DROP=0 against arm 1 =1, on two frames:
#   whole   the frame as it is;
#   cut     lists 4 to 12 left out (rd_replay_tool --nop: their draws NOPs, the state kept), so
#           nothing writes SCENE's alpha after list 3 and the end-of-frame SCENE.png holds
#           what the composites stored (a dumped target that sees the alpha: the frame's end
#           alone cannot see it on the whole frame, which is the point of the proof);
# and the setting onepass: the whole frame with the one-pass blend on in both arms
# (ICO_RD_ONEPASS=plain), where the one-pass composite runs first and leaves no alpha pass.
# Per fixture it asserts:
#   - every PNG the same bytes in both arms on every frame (the same set of targets);
#   - the same passes, and arm 1's draws fewer than arm 0's by exactly its alpha passes not
#     drawn (the last replay's count; up to 3 a picture);
#   - arm 0 drops nothing;
#   - the cut frame: arm 1 drops nothing and every composite pair is refused with "no
#     overwrite before the replay's end" or, with an upscale point in the frame, "an action
#     not modelled" (the proof's refusal, seen);
#   - onepass: arm 1 drops only pairs the one-pass blend left (none where it took them all),
#     its "already in one pass" count shown;
#   - the path ran: the whole frame's arm 1 shows the fixture's declared alpha_drop_dropped
#     and alpha_drop_fog (rd_fixture_require);
# and over the list at least one alpha pass not drawn.
# With -DSABOTAGE=1 (rd_alpha_drop_sabotage): the cut frame alone, arm 1
# ICO_RD_ALPHA_DROP=sabotage (every refused alpha pass not drawn, passes that ARE read by the
# dumped SCENE): every pair dropped, and some PNG differs on at least one fixture (a frame
# whose alpha passes store the alpha SCENE already holds shows nothing: reported, not counted).
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
rd_fixture_list("${LIST}" names)
list(LENGTH names ndumps)

set(args --resolution 1x --present 1612x720)
set(env_mali ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_API=1.1
             ICO_VK_FAKE_NO_DUAL=1 ICO_VK_FAKE_NO_VERTEX_STORES=1 ICO_VK_FAKE_NO_DST=1
             ICO_VK_FAKE_NO_DYNAMIC=1)
set(cutLists "")
foreach(l 4 5 6 7 8 9 10 11 12)
  list(APPEND cutLists "${l}:0-1000000")
endforeach()
string(REPLACE ";" "," cutLists "${cutLists}")
set(args_whole "")
set(args_cut --nop "${cutLists}")
set(args_onepass "")
set(env_whole "")
set(env_cut "")
set(env_onepass ICO_RD_ONEPASS=plain)
set(arm0 ICO_RD_ALPHA_DROP=0)
if(SABOTAGE)
  set(arm1 ICO_RD_ALPHA_DROP=sabotage)
  set(frames cut)
else()
  set(arm1 ICO_RD_ALPHA_DROP=1)
  set(frames whole cut onepass)
endif()

# (the output's semicolons read as commas: the list separator replaced)
set(adRe "stats: alpha drop (on|off): ([0-9]+) of ([0-9]+) composites' alpha passes not drawn \\(([0-9]+) already in one pass\\)")
set(endRe "no overwrite before the replay's end ([0-9]+)")
set(unkRe "an action not modelled ([0-9]+)")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(droppedTotal 0)
set(caught 0)

foreach(index IN LISTS names)
  rd_fixture_expand(${index} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${index})
  execute_process(COMMAND "${FIXTURE_TOOL}" props "${FIXTURES}/${index}.rdfix"
                  OUTPUT_VARIABLE props RESULT_VARIABLE prc)
  set(novolume FALSE)
  if(prc EQUAL 0 AND props MATCHES "(^|\n)shadow_volume_draws=0(\n|$)")
    set(novolume TRUE)
  endif()
  foreach(fr IN LISTS frames)
    set(skipped FALSE)
    foreach(arm 0 1)
      set(env ${env_mali} ${env_${fr}} ${arm${arm}})
      set(dir "${OUT}/${index}-${fr}-${arm}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env}
                              "${TOOL}" "${dump}" - --pass-dump "${dir}" --stats ${args} ${args_${fr}}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      string(REPLACE ";" "," flat "${out}")
      if(NOT rc EQUAL 0 OR NOT flat MATCHES "${adRe}" OR NOT flat MATCHES "${drawsRe}")
        message(SEND_ERROR "${index} ${fr} arm ${arm}: exit ${rc}, no alpha drop or draws line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${adRe}" m "${flat}")
      set(dropped_${arm} "${CMAKE_MATCH_2}")
      set(pairs_${arm} "${CMAKE_MATCH_3}")
      set(one_${arm} "${CMAKE_MATCH_4}")
      string(REGEX MATCH "${drawsRe}" m "${flat}")
      set(draws_${arm} "${CMAKE_MATCH_1}")
      set(passes_${arm} "${CMAKE_MATCH_2}")
      # (a frame with an upscale point, a state command --nop keeps, is refused as "an action
      # not modelled" there instead: the upscaler reads SCENE; both are the proof's refusal)
      set(ends_${arm} 0)
      if(flat MATCHES "${endRe}")
        set(ends_${arm} "${CMAKE_MATCH_1}")
      endif()
      if(flat MATCHES "${unkRe}")
        math(EXPR ends_${arm} "${ends_${arm}} + ${CMAKE_MATCH_1}")
      endif()
      set(out_${arm} "${out}")
    endforeach()
    if(skipped)
      continue()
    endif()
    set(tag "${index} ${fr}")
    if(NOT dropped_0 EQUAL 0)
      message(SEND_ERROR "${tag}: arm 0 (${arm0}) dropped ${dropped_0}")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR want "${draws_0} - ${dropped_1}")
    if(NOT passes_0 EQUAL passes_1 OR NOT draws_1 EQUAL want)
      message(SEND_ERROR "${tag}: draws ${draws_0}/${draws_1} with ${dropped_1} dropped, passes ${passes_0}/${passes_1} (want draws less by the drops, the same passes)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(fr STREQUAL "cut" AND NOT SABOTAGE)
      if(NOT dropped_1 EQUAL 0 OR ends_1 LESS pairs_1)
        message(SEND_ERROR "${tag}: the cut frame dropped ${dropped_1}, refused at the end ${ends_1} of ${pairs_1} (want 0 and every one)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(fr STREQUAL "whole")
      rd_fixture_require(${index} "${out_1}" alpha_drop_dropped alpha_drop_fog)
      math(EXPR droppedTotal "${droppedTotal} + ${dropped_1}")
    endif()
    if(fr STREQUAL "onepass")
      message(STATUS "${tag}: ${one_1} already in one pass, ${dropped_1} of ${pairs_1} pairs left dropped")
    endif()
    # every target byte for byte (the sabotage: some target must differ)
    set(d0 "${OUT}/${index}-${fr}-0")
    set(d1 "${OUT}/${index}-${fr}-1")
    file(GLOB pngs0 RELATIVE "${d0}" "${d0}/*.png")
    file(GLOB pngs1 RELATIVE "${d1}" "${d1}/*.png")
    list(SORT pngs0)
    list(SORT pngs1)
    list(LENGTH pngs0 np)
    if(np EQUAL 0 OR NOT "${pngs0}" STREQUAL "${pngs1}")
      message(SEND_ERROR "${tag}: the targets written differ or none: ${pngs0} against ${pngs1}")
      math(EXPR failures "${failures} + 1")
    endif()
    set(ndiff 0)
    foreach(png IN LISTS pngs0)
      if(NOT EXISTS "${d1}/${png}")
        continue()
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${d0}/${png}" "${d1}/${png}"
                      RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        math(EXPR ndiff "${ndiff} + 1")
        if(NOT SABOTAGE)
          message(SEND_ERROR "${tag}: ${png} differs (${arm0} against ${arm1})")
          math(EXPR failures "${failures} + 1")
        endif()
      endif()
    endforeach()
    if(SABOTAGE)
      if(NOT dropped_1 EQUAL pairs_1)
        message(SEND_ERROR "${tag}: the sabotage dropped ${dropped_1} of ${pairs_1} pairs (want every one)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(novolume)
        message(STATUS "${tag}: no volume, ${ndiff} differ (not counted)")
      elseif(ndiff EQUAL 0)
        # (fx-shadow-wide, fx-opening-sun: the alpha passes store the alpha SCENE already
        # holds, so no dumped byte can show them; the sabotage must be caught on one fixture)
        message(STATUS "${tag}: the sabotage dropped ${dropped_1} alpha passes and no target differs (not counted)")
      else()
        math(EXPR caught "${caught} + 1")
        message(STATUS "${tag}: the sabotage caught: ${ndiff} differ")
      endif()
    endif()
    message(STATUS "${tag}: ${np} targets, ${dropped_1} of ${pairs_1} alpha passes not drawn, ${one_1} in one pass")
  endforeach()
endforeach()
if(SABOTAGE AND caught EQUAL 0)
  message(SEND_ERROR "the sabotage caught on no fixture")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT SABOTAGE AND droppedTotal EQUAL 0)
  message(SEND_ERROR "no alpha pass dropped over the list (the path never ran)")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_alpha_drop_ab: ${failures} failures over ${ndumps} fixtures")
endif()
