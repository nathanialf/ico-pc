# rd_onepass_screen_ab: the screen draws' and the fog's pairs in one pass
# (port/render/rd_onepass_screen.c) against their two passes, byte for byte, on every
# fixture the list names (port/render/test/fixtures/lists/comp_spec.txt: fixture names of
# the repository, docs/port/TESTING_FIXTURES.md; a listed fixture that is absent or does
# not expand to its pinned SHA-256 FAILS), expanded into OUT, then rd_replay_tool
# --pass-dump --stats without dual-source blending (ICO_VK_FAKE_NO_DUAL=1) at 1x presented
# at 1612x720, the one-pass blend on without its device check in both arms
# (ICO_RD_ONEPASS=plain, its pipelines made in the draw, its VU pairs and the composites'
# in one pass alike; the alpha drop off: ICO_RD_ALPHA_DROP=0), arm 0 with the screen draws'
# and the fog's pairs left in two passes (ICO_RD_ONEPASS_SCREEN=0) against arm 1 taking
# them, at:
#   mali    docs/port/TESTING.md's mali fakes (Arm's vendor, Vulkan 1.1 without dynamic
#           state, no destination read): the fog by fog_lut_ps from its copy;
#   local   the PowerVR phone's class (ICO_VK_FAKE_LIMITS=moltenvk
#           ICO_VK_FAKE_VENDOR=0x1010 ICO_VK_FAKE_NO_INTERLOCK=1: lavapipe's local read
#           kept): the fog by fog_lut_local_ps inside SCENE's pass, reading its depth;
# each on two frames:
#   whole   the frame as the game draws it;
#   cut     lists 5 to 12 left out (rd_replay_tool --nop: their draws NOPs, the state
#           kept), so SCENE.png holds the RGBA list 4 leaves, the fog's stored alpha
#           among it.  A pair in one pass differs from its two passes in the stored alpha
#           alone, and on the whole frame the effects of lists 7 and 8 store SCENE's
#           alpha again before any target is dumped.
# With -DSABOTAGE=1 (rd_onepass_screen_sabotage) arm 1 adds
# ICO_RD_ONEPASS_SABOTAGE=screen (the taken pair's key without the constant's factor: its
# alpha stored as f/128, not f/255), on the cut frame alone.
# A fixture the setting cannot show ("cannot show") is skipped.
# Per fixture, setting and frame it asserts:
#   - both arms' "stats: one-pass screen draws: S of P screen draws' pairs and F of Q fog
#     pairs" (the path counted); arm 0 S and F 0; arm 1 S at most P and F at most Q;
#   - the same passes ("stats: N draws, M passes") and the same traffic text (the loads,
#     stores and clears: the change is a draw, not a pass);
#   - the two-pass blend's alpha passes ("stats: two-pass blend in force: ... alpha
#     passes A"): arm 1's fewer than arm 0's by 1 to S + F where it took a pair (a screen
#     run of several commands is one draw a pass), equal where it took none;
#   - every PNG of --pass-dump the same bytes in both arms (the same set of targets);
#     under the sabotage, some PNG differs on some fixture at each setting;
# and over the list, at least one pair in one pass at each setting and frame (the path
# ran).  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures
# folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<a fixture list>
# -DOUT=<a folder> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
set(dumps "")
rd_fixture_list("${LIST}" names)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  list(APPEND dumps "${d}")
endforeach()
list(LENGTH dumps ndumps)

set(args --resolution 1x --present 1612x720)
set(env_mali ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_API=1.1
             ICO_VK_FAKE_NO_DUAL=1 ICO_VK_FAKE_NO_VERTEX_STORES=1 ICO_VK_FAKE_NO_DST=1
             ICO_VK_FAKE_NO_DYNAMIC=1)
set(env_local ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_VENDOR=0x1010 ICO_VK_FAKE_NO_INTERLOCK=1
              ICO_VK_FAKE_NO_DUAL=1)
set(settings mali local)
set(arm0 ICO_RD_ONEPASS=plain ICO_RD_ONEPASS_SCREEN=0 ICO_RD_ALPHA_DROP=0)
if(SABOTAGE)
  set(arm1 ICO_RD_ONEPASS=plain ICO_RD_ONEPASS_SABOTAGE=screen ICO_RD_ALPHA_DROP=0)
  set(frames cut)
else()
  set(arm1 ICO_RD_ONEPASS=plain ICO_RD_ALPHA_DROP=0)
  set(frames whole cut)
endif()
set(cutLists "")
foreach(l 5 6 7 8 9 10 11 12)
  list(APPEND cutLists "${l}:0-1000000")
endforeach()
string(REPLACE ";" "," cutLists "${cutLists}")
set(args_whole "")
set(args_cut --nop "${cutLists}")

set(settings_frames "")
foreach(s IN LISTS settings)
  foreach(f IN LISTS frames)
    list(APPEND settings_frames "${s}/${f}")
  endforeach()
endforeach()

set(opsRe "stats: one-pass screen draws: ([0-9]+) of ([0-9]+) screen draws' pairs and ([0-9]+) of ([0-9]+) fog pairs in one pass")
set(alphaRe "stats: two-pass blend in force: the run: [0-9.]+ draws \\(two-pass entries: colour passes [0-9.]+, alpha passes ([0-9]+)\\.")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(trafficRe "stats: traffic: (colour [0-9.]+ MB loaded [0-9.]+ MB stored, depth and stencil [0-9.]+/[0-9.]+ MB loaded/stored, [0-9.]+ MB cleared)")
foreach(s IN LISTS settings)
  set(caught_${s} 0)
  foreach(f IN LISTS frames)
    set(taken_${s}_${f} 0)
  endforeach()
endforeach()
set(compared 0)

set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  foreach(sf IN LISTS settings_frames)
    string(REPLACE "/" ";" sfl "${sf}")
    list(GET sfl 0 s)
    list(GET sfl 1 f)
    set(skipped FALSE)
    foreach(arm 0 1)
      set(env ${env_${s}} ${arm${arm}})
      set(dir "${OUT}/${index}-${s}-${f}-${arm}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env}
                              "${TOOL}" "${dump}" - --pass-dump "${dir}" --stats ${args} ${args_${f}}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      if(NOT rc EQUAL 0 AND arm EQUAL 0 AND "${err}" MATCHES "cannot show")
        message(STATUS "${dump} ${s} ${f}: skipped (the setting cannot show it)")
        set(skipped TRUE)
        break()
      endif()
      string(REPLACE ";" "," flat "${out}")
      if(NOT rc EQUAL 0 OR NOT flat MATCHES "${opsRe}")
        message(SEND_ERROR "${dump} ${s} ${f} arm ${arm}: exit ${rc}, no one-pass screen draws line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${opsRe}" m "${flat}")
      set(sTaken_${arm} "${CMAKE_MATCH_1}")
      set(sSeen_${arm} "${CMAKE_MATCH_2}")
      set(fTaken_${arm} "${CMAKE_MATCH_3}")
      set(fSeen_${arm} "${CMAKE_MATCH_4}")
      set(alpha_${arm} -1)
      if(flat MATCHES "${alphaRe}")
        set(alpha_${arm} "${CMAKE_MATCH_1}")
      endif()
      set(passes_${arm} -1)
      if(flat MATCHES "${drawsRe}")
        set(passes_${arm} "${CMAKE_MATCH_2}")
      endif()
      set(traffic_${arm} "")
      if(flat MATCHES "${trafficRe}")
        set(traffic_${arm} "${CMAKE_MATCH_1}")
      endif()
    endforeach()
    if(skipped)
      continue()
    endif()
    set(tag "${dump} ${s} ${f}")
    if(NOT sTaken_0 EQUAL 0 OR NOT fTaken_0 EQUAL 0)
      message(SEND_ERROR "${tag}: arm 0 (${arm0}) took ${sTaken_0} screen and ${fTaken_0} fog pairs (want 0)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(sTaken_1 GREATER sSeen_1 OR fTaken_1 GREATER fSeen_1)
      message(SEND_ERROR "${tag}: arm 1 took ${sTaken_1} of ${sSeen_1} and ${fTaken_1} of ${fSeen_1}")
      math(EXPR failures "${failures} + 1")
    endif()
    if(passes_0 LESS 0 OR NOT passes_0 EQUAL passes_1)
      message(SEND_ERROR "${tag}: passes ${passes_0}/${passes_1} (arm 0/arm 1: want equal)")
      math(EXPR failures "${failures} + 1")
    endif()
    if("${traffic_0}" STREQUAL "" OR NOT "${traffic_0}" STREQUAL "${traffic_1}")
      message(SEND_ERROR "${tag}: traffic \"${traffic_0}\" against \"${traffic_1}\" (want equal)")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR taken "${sTaken_1} + ${fTaken_1}")
    if(alpha_0 LESS 0 OR alpha_1 LESS 0)
      message(SEND_ERROR "${tag}: no two-pass blend line with its alpha passes (${alpha_0}/${alpha_1})")
      math(EXPR failures "${failures} + 1")
    else()
      math(EXPR fewer "${alpha_0} - ${alpha_1}")
      if(taken GREATER 0 AND (fewer LESS 1 OR fewer GREATER taken))
        message(SEND_ERROR "${tag}: ${taken} pairs in one pass, alpha passes ${alpha_0} -> ${alpha_1} (want fewer by 1 to ${taken})")
        math(EXPR failures "${failures} + 1")
      elseif(taken EQUAL 0 AND NOT fewer EQUAL 0)
        message(SEND_ERROR "${tag}: no pair in one pass, alpha passes ${alpha_0} -> ${alpha_1} (want equal)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    math(EXPR taken_${s}_${f} "${taken_${s}_${f}} + ${taken}")
    # every target byte for byte (under the sabotage: some target differs where taken)
    set(d0 "${OUT}/${index}-${s}-${f}-0")
    set(d1 "${OUT}/${index}-${s}-${f}-1")
    file(GLOB pngs0 RELATIVE "${d0}" "${d0}/*.png")
    file(GLOB pngs1 RELATIVE "${d1}" "${d1}/*.png")
    list(SORT pngs0)
    list(SORT pngs1)
    list(LENGTH pngs0 np)
    if(np EQUAL 0 OR NOT "${pngs0}" STREQUAL "${pngs1}")
      message(SEND_ERROR "${tag}: the targets written differ or none: ${pngs0} against ${pngs1}")
      math(EXPR failures "${failures} + 1")
    endif()
    set(differ 0)
    foreach(png IN LISTS pngs0)
      if(NOT EXISTS "${d1}/${png}")
        continue()
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${d0}/${png}" "${d1}/${png}"
                      RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        math(EXPR differ "${differ} + 1")
        if(NOT SABOTAGE)
          message(SEND_ERROR "${tag}: ${png} differs (${arm0} against ${arm1})")
          math(EXPR failures "${failures} + 1")
        endif()
      else()
        math(EXPR compared "${compared} + 1")
      endif()
    endforeach()
    if(SABOTAGE AND taken GREATER 0)
      if(differ EQUAL 0)
        message(STATUS "${tag}: the sabotage took ${taken} pairs and no target differs (not seen on this fixture)")
      else()
        math(EXPR caught_${s} "${caught_${s}} + 1")
      endif()
    endif()
    if(failures EQUAL 0)
      file(REMOVE_RECURSE "${d0}" "${d1}")
    endif()
    message(STATUS "${tag}: ${np} targets (${differ} differ), ${sTaken_1} of ${sSeen_1} screen and ${fTaken_1} of ${fSeen_1} fog pairs in one pass, alpha passes ${alpha_0} -> ${alpha_1}, passes ${passes_1}")
  endforeach()
endforeach()
foreach(s IN LISTS settings)
  foreach(f IN LISTS frames)
    message(STATUS "rd_onepass_screen_ab ${s} ${f}: ${taken_${s}_${f}} pairs in one pass over ${ndumps} fixtures")
    if(taken_${s}_${f} EQUAL 0)
      message(SEND_ERROR "${s} ${f}: no screen draw's or fog's pair in one pass over the list")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  if(SABOTAGE AND caught_${s} EQUAL 0)
    message(SEND_ERROR "${s}: the sabotage was caught on no fixture")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(compared EQUAL 0 AND NOT SABOTAGE)
  message(SEND_ERROR "rd_onepass_screen_ab: no target compared over ${ndumps} fixtures")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_onepass_screen_ab: ${failures} failures over ${ndumps} fixtures")
endif()
message(STATUS "rd_onepass_screen_ab: ${compared} targets the same bytes over ${ndumps} fixtures")
