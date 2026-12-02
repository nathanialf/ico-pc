# rd_vu_pm_ab: the additive and subtractive VU passes by the premultiplied lean entries
# (port/render/rd_vu_pm.c; docs/port/RENDER_PERF_2.md "The premultiplied VU draws by lean entries")
# against vu_np_ps, on every fixture of the list (port/render/test/fixtures/lists/vu_pm.txt),
# rd_replay_tool DUMP OUT.png --stats at the Pixel 4 XL's setting (Enhanced 3040x1440 Full height)
# with the native draw on (ICO_RD_NATIVE_DRAW=1), with dual-source blending and without it
# (ICO_VK_FAKE_NO_DUAL=1: the unit off, no pass through the entries).
# MODE=ab: run A ICO_RD_VU_PM=0 against run B =1 (on without the self-test; both arms --repeat 2:
# =1 asks for the entries' pipelines in the first replay and waits for them at the next one's start,
# rd__vpm_replay_begin, so one replay drew every pass "not made yet"): the pictures byte for
# byte, B's stats line "N premultiplied passes through the lean entries" with N above 0 over the
# list with dual-source blending (the path ran; each fixture's count printed), A's 0, 0 without it.
# That count is required in MODE=ab alone (and MODE=unmade's verdict, below): after a self-test
# the play replays ask for the pipelines in the background, never waited for, so whether a pass
# of the tool's one replay drew through an entry is the queue's timing, not the unit's (the
# self-test's own passes, "every entry drawn", are the path that ran there).
# MODE=selftest: B under --game-selftests and ICO_RD_VU_PM=held: its self-test passed ("vu pm: ...
# on (self-test passed") with every entry drawn ("every entry drawn"), A's bytes.  MODE=sabotage:
# the same with =sabotage: refused ("off for the run (self-test failed"), no pass through the
# entries, A's bytes.  MODE=unmade: the first fixture with dual-source blending, B as selftest's with
# the lean entries off (ICO_RD_VU_LEAN=0: rc56's start, no other unit asking through the twins'
# queue) and the tests' ICO_RD_TWIN_FAKE_UNMADE=once (the entries' keys not named by the gathering
# replay, the first waited make makes nothing: the phone's queue that had not made them yet): the
# self-test passed, its entries' pipelines made in 2 replays or more, A's bytes.  MODE=nevermade:
# the same with =1 (never made): "held (self-test not run: pipelines not made (", never "failed",
# nothing through the entries, A's bytes.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder> -DMODE=<mode>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
set(blendModes dual nodual)
set(fake "")
if(MODE STREQUAL "unmade" OR MODE STREQUAL "nevermade")
  # the check's own frame decides: one fixture, the device's dual-source blending (the unit's)
  list(GET names 0 names)
  set(blendModes dual)
  if(MODE STREQUAL "unmade")
    set(fake ICO_RD_TWIN_FAKE_UNMADE=once)
  else()
    set(fake ICO_RD_TWIN_FAKE_UNMADE=1)
  endif()
endif()
set(args --enhanced --resolution 3040x1440 --full-height --present 3040x1440 --stats)
set(failures 0)
set(first TRUE)
set(total 0)
set(i 0)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  foreach(blendMode IN LISTS blendModes)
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
        set(sw ICO_RD_VU_PM=0)
      elseif(MODE STREQUAL "selftest")
        set(sw ICO_RD_VU_PM=held)
        set(extra --game-selftests)
      elseif(MODE STREQUAL "sabotage")
        set(sw ICO_RD_VU_PM=sabotage)
        set(extra --game-selftests)
      elseif(fake)
        set(sw ICO_RD_VU_PM=held ICO_RD_VU_LEAN=0 ${fake})
        set(extra --game-selftests)
      else()
        # =1 asks for the entries' pipelines in the first replay and waits for them at the next
        # one's start (rd__vpm_replay_begin): --repeat 2, the stats from the second replay
        set(sw ICO_RD_VU_PM=1)
        set(extra --repeat 2)
      endif()
      if(arm STREQUAL "a" AND MODE STREQUAL "ab")
        set(extra --repeat 2) # as run B's: the same replays, the same picture before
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
      # the stats' words (rd_vu_pm.c rd__vpm_stats_text): "vu pm: ... | N premultiplied passes
      # through the lean entries (vu_np_pmfix_s_ps N, ...) | kept on vu_np_ps: ..."
      set(n_${arm} 0)
      set(e_${arm} "")
      if("${out}" MATCHES "stats: vu pm: [^\n]* ([0-9]+) premultiplied passes through the lean entries ([^\n|]*)")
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
      message(SEND_ERROR "${name} ${blendMode}: run A drew ${n_a} passes through the entries")
      math(EXPR failures "${failures} + 1")
    endif()
    if(blendMode STREQUAL "nodual" AND NOT n_b EQUAL 0)
      message(SEND_ERROR "${name} nodual: ${n_b} passes through the entries without dual-source "
                         "blending (none is built for it)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(blendMode STREQUAL "dual" AND MODE STREQUAL "sabotage")
      # the unit's own line alone (other units' lines have the same words)
      set(offB -1)
      if(log_b MATCHES "vu pm: [^\n]*off for the run \\(self-test failed")
        set(offB 0)
      endif()
      if(offB LESS 0 OR NOT n_b EQUAL 0)
        message(SEND_ERROR "${name} dual: the sabotaged self-test was not refused, or ${n_b} "
                           "passes went through the entries (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(blendMode STREQUAL "dual" AND MODE STREQUAL "selftest")
      # the unit's own line alone (other units' lines have the same words)
      set(onB -1)
      if(log_b MATCHES "vu pm: [^\n]*on \\(self-test passed")
        set(onB 0)
      endif()
      if(onB LESS 0)
        message(SEND_ERROR "${name} dual: the self-test did not pass (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
      # every entry drawn in it (the code 36 bands: the lod entries' s form through the native
      # draw), so none is left out of play as not tested
      # the unit's own line alone (other units' lines have the same words)
      set(allB -1)
      if(log_b MATCHES "vu pm: [^\n]*every entry drawn")
        set(allB 0)
      endif()
      if(allB LESS 0)
        message(SEND_ERROR "${name} dual: the self-test left an entry undrawn (${dir}/b.txt: "
                           "\"not drawn (not used in play): ...\")")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(MODE STREQUAL "unmade")
      # the check waited for its entries' pipelines and drew again: passed
      if(NOT log_b MATCHES "vu pm: [^\n]*on \\(self-test passed[^\n]*its entries' pipelines made in ([0-9]+) replays")
        message(SEND_ERROR "${name}: the self-test did not pass with its pipelines held back once "
                           "(${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      elseif(CMAKE_MATCH_1 LESS 2)
        message(SEND_ERROR "${name}: its entries' pipelines made in ${CMAKE_MATCH_1} replays: the "
                           "held-back make was not waited for (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      else()
        message(STATUS "${name}: passed, its entries' pipelines made in ${CMAKE_MATCH_1} replays")
      endif()
    elseif(MODE STREQUAL "nevermade")
      # never made: no verdict, held; never "failed", never off for the run
      # the unit's own line alone (other units' lines have the same words)
      set(heldB -1)
      if(log_b MATCHES "vu pm: [^\n]*held \\(self-test not run: pipelines not made \\(")
        set(heldB 0)
      endif()
      # the unit's own line alone (other units' lines have the same words)
      set(offB -1)
      if(log_b MATCHES "vu pm: [^\n]*off for the run \\(self-test")
        set(offB 0)
      endif()
      if(heldB LESS 0 OR offB GREATER -1 OR NOT n_b EQUAL 0)
        message(SEND_ERROR "${name}: pipelines never made: not \"held (self-test not run: "
                           "pipelines not made\", or off for the run, or ${n_b} passes through "
                           "the entries (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    message(STATUS "${name} ${blendMode}: ${n_b} passes through the entries ${e_b}")
    if(blendMode STREQUAL "dual")
      math(EXPR total "${total} + ${n_b}")
    endif()
    math(EXPR i "${i} + 1")
  endforeach()
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_vu_pm_ab: no fixture ran from ${LIST}")
endif()
if(MODE STREQUAL "ab" AND total EQUAL 0)
  message(FATAL_ERROR "rd_vu_pm_ab: no pass went through the premultiplied entries over the list")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_vu_pm_ab: ${failures} failures")
endif()
