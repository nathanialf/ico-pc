# rd_vu_early_ab: the premultiplied VU passes with a discard by their early twins
# (port/render/rd_vu_early.c; docs/port/RENDER_PERF_2.md "The premultiplied passes' depth test before
# their pixels") against their premultiplied entries, on every fixture of the list
# (port/render/test/fixtures/lists/vu_early.txt), rd_replay_tool DUMP OUT.png --stats at the Pixel 4
# XL's setting (Enhanced 3040x1440 Full height) with the native draw on (ICO_RD_NATIVE_DRAW=1) and
# the premultiplied entries on in both runs, with dual-source blending and without it
# (ICO_VK_FAKE_NO_DUAL=1: both units off, no pass through the twins).
# The lean entries are on in every run (ICO_RD_VU_LEAN=1, or held with the self-tests), and over the
# list at least one fixture draws through a lean entry's twin (vu_early_lean_*_ps).
# MODE=ab: run A ICO_RD_VU_PM=1 ICO_RD_VU_EARLY=0 against run B ICO_RD_VU_PM=1 ICO_RD_VU_EARLY=1 (on
# without the self-test; both --repeat 2, =1's pipelines made at the second replay's start): the
# pictures byte for byte, B's stats line "N premultiplied passes through the early twins" with N
# above 0 over the list with dual-source blending (the path ran; each fixture's count printed),
# A's 0, 0 without it.  MODE=selftest: B under --game-selftests (of the table's checks the twins'
# alone, ICO_RD_CHECKS_ONLY) with ICO_RD_VU_PM=held and
# ICO_RD_VU_EARLY=held: the twins' self-test passed ("vu early: ... on (self-test passed"), its
# passes naming a lean twin, A's bytes (the play replay's own passes not
# required: its pipelines are made in the background, not waited for).  MODE=sabotage: the same
# with ICO_RD_VU_EARLY=sabotage: refused ("off for the run (self-test failed"), no pass through
# the twins, A's bytes.  Those two modes on the list's first fixture alone.
# MODE=selftest1x: MODE=selftest at Original 1x with the lean entries off (ICO_RD_VU_LEAN=0, as on a
# device whose lean self-test failed): the premultiplied entries' twins get their verdict alone.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder> -DMODE=<mode>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
# MODE=selftest and MODE=sabotage on the list's first fixture alone: the twins' self-test draws
# its own frame, the same verdict on every fixture (each run pays every start-up check); the
# pictures of every fixture are MODE=ab's
if(NOT MODE STREQUAL "ab")
  list(GET names 0 names)
endif()
# and of the table's start-up checks the twins' alone (ICO_RD_CHECKS_ONLY): its inputs are the lean,
# premultiplied and native draw units, whose checks are bracketed and run whatever it names
set(only "ICO_RD_CHECKS_ONLY=vu early")
set(args --enhanced --resolution 3040x1440 --full-height --present 3040x1440 --stats)
set(at1x FALSE)
set(leanOn ICO_RD_VU_LEAN=1)
set(leanHeld ICO_RD_VU_LEAN=held)
if(MODE STREQUAL "selftest1x")
  set(at1x TRUE)
  set(MODE selftest)
  set(args --present 640x480 --stats)
  set(leanOn ICO_RD_VU_LEAN=0)
  set(leanHeld ICO_RD_VU_LEAN=0)
endif()
set(failures 0)
set(first TRUE)
set(total 0)
set(leanTotal 0)
set(leanChecked 0)
set(i 0)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  foreach(blendMode dual nodual)
    set(modeEnv "")
    if(blendMode STREQUAL "nodual")
      set(modeEnv ICO_VK_FAKE_NO_DUAL=1)
    endif()
    set(dir "${OUT}/${name}/${blendMode}")
    file(MAKE_DIRECTORY "${dir}/a" "${dir}/b")
    set(bad FALSE)
    foreach(arm a b)
      set(extra "")
      if(arm STREQUAL "a")
        set(sw ${leanOn} ICO_RD_VU_PM=1 ICO_RD_VU_EARLY=0)
        # =1 asks for the entries' and the twins' pipelines in the first replay and makes them
        # at the next one's start (rd__vpm_replay_begin; one replay drew every pass "not made
        # yet"): --repeat 2 in both arms of MODE=ab, the same replays, the same picture before
        if(MODE STREQUAL "ab")
          set(extra --repeat 2)
        endif()
      elseif(MODE STREQUAL "selftest")
        set(sw ${leanHeld} ICO_RD_VU_PM=held ICO_RD_VU_EARLY=held ${only})
        set(extra --game-selftests)
      elseif(MODE STREQUAL "sabotage")
        set(sw ICO_RD_VU_LEAN=held ICO_RD_VU_PM=held ICO_RD_VU_EARLY=sabotage ${only})
        set(extra --game-selftests)
      else()
        set(sw ICO_RD_VU_LEAN=1 ICO_RD_VU_PM=1 ICO_RD_VU_EARLY=1)
        set(extra --repeat 2)
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_RD_NATIVE_DRAW=1 ${sw} ${modeEnv}
                              "${TOOL}" "${dump}" "${dir}/${arm}/picture.png" ${args} ${extra}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(first AND rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      set(first FALSE)
      file(WRITE "${dir}/${arm}.txt" "${out}\n--- stderr ---\n${err}")
      if(NOT rc EQUAL 0)
        message(SEND_ERROR "${name} ${blendMode} ${arm}: exit ${rc} (${dir}/${arm}.txt)")
        math(EXPR failures "${failures} + 1")
        set(bad TRUE)
        break()
      endif()
      # the stats' words (rd_vu_early.c rd__vez_stats_text): "vu early: N passes through the
      # early twins (vu_early_pmfix_s_ps N, vu_early_lean_b_ps N, ...) | kept on the lean and
      # premultiplied entries: ... | <state>"
      set(n_${arm} 0)
      set(e_${arm} "")
      if("${out}" MATCHES "stats: vu early: ([0-9]+) passes through the early twins ([^\n|]*)")
        set(n_${arm} ${CMAKE_MATCH_1})
        set(e_${arm} "${CMAKE_MATCH_2}")
      endif()
      set(log_${arm} "${out}${err}")
    endforeach()
    if(bad)
      continue()
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${dir}/a/picture.png"
                            "${dir}/b/picture.png" RESULT_VARIABLE same)
    if(NOT same EQUAL 0)
      message(SEND_ERROR "${name} ${blendMode}: the pictures differ (${dir}/a/picture.png, b/)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT n_a EQUAL 0)
      message(SEND_ERROR "${name} ${blendMode}: run A drew ${n_a} passes through the twins")
      math(EXPR failures "${failures} + 1")
    endif()
    if(blendMode STREQUAL "nodual" AND NOT n_b EQUAL 0)
      message(SEND_ERROR "${name} nodual: ${n_b} passes through the twins without dual-source "
                         "blending (none is built for it)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(blendMode STREQUAL "dual" AND MODE STREQUAL "sabotage")
      set(offB FALSE)
      if(log_b MATCHES "vu early: [^\n]*off for the run \\(self-test failed")
        set(offB TRUE)
      endif()
      if(NOT offB OR NOT n_b EQUAL 0)
        message(SEND_ERROR "${name} dual: the sabotaged self-test was not refused, or ${n_b} "
                           "passes went through the twins (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(blendMode STREQUAL "dual" AND MODE STREQUAL "selftest")
      if(NOT log_b MATCHES "vu early: [^\n]*on \\(self-test passed")
        message(SEND_ERROR "${name} dual: the twins' self-test did not pass (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(log_b MATCHES "vu early: [^\n]*on \\(self-test passed[^\n]*vu_early_lean_")
        math(EXPR leanChecked "${leanChecked} + 1")
      endif()
    endif()
    message(STATUS "${name} ${blendMode}: ${n_b} passes through the twins ${e_b}")
    if(blendMode STREQUAL "dual")
      math(EXPR total "${total} + ${n_b}")
      # the lean entries' twins (list 2's splits' second passes on the title's fixtures)
      if("${e_b}" MATCHES "vu_early_lean_")
        math(EXPR leanTotal "${leanTotal} + 1")
      endif()
    endif()
    math(EXPR i "${i} + 1")
  endforeach()
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_vu_early_ab: no fixture ran from ${LIST}")
endif()
# the passes through the twins over the list in MODE=ab alone: after the self-tests the play
# replay's pipelines are made in the background and never waited for (the selftest run's play
# replay kept every pass "not made yet"); there the self-test's own passes line is the path that
# ran ("passes vu_early_lean_b_ps N" among them)
if(MODE STREQUAL "ab" AND leanTotal EQUAL 0)
  message(FATAL_ERROR "rd_vu_early_ab: no fixture drew a pass through a lean entry's twin "
                      "(vu_early_lean_*_ps) with dual-source blending")
endif()
if(MODE STREQUAL "selftest" AND NOT at1x AND leanChecked EQUAL 0)
  message(FATAL_ERROR "rd_vu_early_ab: no fixture's self-test drew a lean entry's twin "
                      "(its passes line names no vu_early_lean_*_ps)")
endif()
if(MODE STREQUAL "ab" AND total EQUAL 0)
  message(FATAL_ERROR "rd_vu_early_ab: no pass went through the early twins over the list")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_vu_early_ab: ${failures} failures")
endif()
