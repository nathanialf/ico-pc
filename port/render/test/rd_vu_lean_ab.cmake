# rd_vu_lean_ab: list 0's no-planes passes by the lean entries (port/render/rd_vu_lean.c;
# docs/port/RENDER_PERF_2.md "The scene's own fragments by lean entries") against vu_np_ps, on every
# fixture of the list (port/render/test/fixtures/lists/vu_lean.txt), rd_replay_tool DUMP OUT.png
# --stats at the Pixel 4 XL's setting (Enhanced 3040x1440 Full height) with the native draw on
# (ICO_RD_NATIVE_DRAW=1), with dual-source blending (dual), with the two-pass blend forced
# (nodual: ICO_RD_NO_DUAL=1), on a device without the feature (fake: ICO_VK_FAKE_NO_DUAL=1,
# vu_np_ps made in its _nodual build alone, the twenty two-pass role modules alone) and on the Mali
# reporter's class with the one-pass blend on in both arms (mali: docs/port/TESTING.md's mali fakes
# with ICO_RD_ONEPASS=plain, so a pair the one-pass blend takes draws its colour pass, the carry,
# by a _col role module in one pass).  Every leg: run B draws no more passes and no more draws
# than run A ("stats: N draws, M passes"); the fake and mali legs: the unit's line names its
# _nodual role modules; in MODE=ab the mali leg's colour-role passes above 0 over the list.
# MODE=ab: run A ICO_RD_VU_LEAN=0 against run B =1 (on without the self-test; both arms --repeat 2,
# the entries' pipelines made at the second replay's start): the pictures byte for
# byte, B's stats line "N passes through the lean entries" with N above 0 over the list (the path
# ran; each fixture's count printed), A's 0.
# In every mode but ab run A runs as B does (--game-selftests and the twins' fake), the unit off: the
# other units the start-up checks turn on draw in both arms, so the passes and draws compared are
# the unit's alone.
# MODE=selftest: B under --game-selftests and ICO_RD_VU_LEAN=held: its self-test passed ("vu lean:
# ... on (self-test passed"), A's bytes.  MODE=sabotage: the same with =sabotage: refused ("off for
# the run (self-test failed"), no pass through the entries, A's bytes.  MODE=unmade: the first
# fixture with dual-source blending, B as selftest's with the tests' ICO_RD_TWIN_FAKE_UNMADE=once
# (the entries' keys not named by the gathering replay, the first waited make makes nothing: the
# phone's queue that had not made them yet): the self-test passed, its entries' pipelines made in 2
# replays or more, A's bytes.  MODE=nevermade: the same with =1 (never made): "held (self-test not
# run: pipelines not made (", never "failed", nothing through the entries, A's bytes.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder> -DMODE=<mode>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
set(blendModes dual nodual fake mali)
set(env_nodual ICO_RD_NO_DUAL=1)
set(env_fake ICO_VK_FAKE_NO_DUAL=1)
set(env_mali ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_API=1.1
             ICO_VK_FAKE_NO_DUAL=1 ICO_VK_FAKE_NO_VERTEX_STORES=1 ICO_VK_FAKE_NO_DST=1
             ICO_VK_FAKE_NO_DYNAMIC=1 ICO_RD_ONEPASS=plain)
set(colMali 0)
set(fake "")
if(MODE STREQUAL "unmade" OR MODE STREQUAL "nevermade")
  # the check's own frame decides: one fixture, the device's dual-source blending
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
    # nodual: the two-pass blend forced on the dual-source device (the passes the two-pass lean
    # modules draw, rd__vl_init's makeNoDual); fake and mali: a device without the feature, where
    # vu_np_ps is made in its _nodual build alone (rd_pixel_plan.c rd__vu_np_made) and the unit's
    # start takes it (before this release it said "off (no dual-source blending: ...)" there)
    set(modeEnv "")
    if(NOT blendMode STREQUAL "dual")
      set(modeEnv ${env_${blendMode}})
    endif()
    set(dir "${OUT}/${name}/${blendMode}")
    file(MAKE_DIRECTORY "${dir}/a" "${dir}/b")
    set(bad FALSE)
    foreach(arm a b)
      set(extra "")
      if(arm STREQUAL "a")
        set(sw ICO_RD_VU_LEAN=0)
        if(MODE STREQUAL "ab")
          set(extra --repeat 2) # as run B's: the same replays, the same picture before
        else()
          # as run B's: the game's start-up checks (the other units they turn on, in a release
          # too since 9294ffc35, 0e65673ac and d3b4cb8c4, draw in both arms) and the twins' fake
          set(extra --game-selftests)
          list(APPEND sw ${fake})
        endif()
      elseif(MODE STREQUAL "selftest")
        set(sw ICO_RD_VU_LEAN=held)
        set(extra --game-selftests)
      elseif(MODE STREQUAL "sabotage")
        set(sw ICO_RD_VU_LEAN=sabotage)
        set(extra --game-selftests)
      elseif(fake)
        set(sw ICO_RD_VU_LEAN=held ${fake})
        set(extra --game-selftests)
      else()
        # =1 asks for the entries' pipelines in the first replay and waits for them at the next
        # one's start (rd__vl_replay_begin): --repeat 2, the stats from the second replay
        set(sw ICO_RD_VU_LEAN=1)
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
      # the stats' words (rd_vu_lean.c rd__vl_stats_text): "vu lean: ... | N passes through the
      # lean entries: nd N, ..."
      set(n_${arm} 0)
      if("${out}" MATCHES "stats: vu lean: [^\n]* ([0-9]+) passes through the lean entries: ([^\n|]*)")
        set(n_${arm} ${CMAKE_MATCH_1})
        set(e_${arm} "${CMAKE_MATCH_2}")
      endif()
      set(log_${arm} "${out}${err}")
      # the frame's draws and passes (rd_replay_tool's stats line): never more with the entries
      set(draws_${arm} -1)
      set(passes_${arm} -1)
      if("${out}" MATCHES "stats: ([0-9]+) draws, ([0-9]+) passes")
        set(draws_${arm} ${CMAKE_MATCH_1})
        set(passes_${arm} ${CMAKE_MATCH_2})
      endif()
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
      message(SEND_ERROR "${name} ${blendMode}: run A drew ${n_a} passes through the lean entries")
      math(EXPR failures "${failures} + 1")
    endif()
    if(draws_a LESS 0 OR passes_a LESS 0 OR draws_b LESS 0 OR passes_b LESS 0 OR
       draws_b GREATER draws_a OR passes_b GREATER passes_a)
      message(SEND_ERROR "${name} ${blendMode}: draws ${draws_a} -> ${draws_b}, passes ${passes_a} "
                         "-> ${passes_b} (run B must not draw more of either; no stats line: -1)")
      math(EXPR failures "${failures} + 1")
    endif()
    if((blendMode STREQUAL "fake" OR blendMode STREQUAL "mali") AND NOT MODE STREQUAL "nevermade")
      string(FIND "${log_b}" "no dual-source blending: their twenty _nodual role modules" ndB)
      if(ndB LESS 0)
        message(SEND_ERROR "${name} ${blendMode}: no state line naming the _nodual role modules "
                           "(${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(blendMode STREQUAL "mali" AND "${e_b}" MATCHES "two-pass roles: col_nd ([0-9]+)[.0-9]*, col_s ([0-9]+)[.0-9]*, col_a ([0-9]+)[.0-9]*, col_b ([0-9]+)[.0-9]*")
      math(EXPR colMali "${colMali} + ${CMAKE_MATCH_1} + ${CMAKE_MATCH_2} + ${CMAKE_MATCH_3} + ${CMAKE_MATCH_4}")
    endif()
    if(MODE STREQUAL "sabotage")
      # the unit's own line alone (other units' lines have the same words)
      set(offB -1)
      if(log_b MATCHES "vu lean: [^\n]*off for the run \\(self-test failed")
        set(offB 0)
      endif()
      if(offB LESS 0 OR NOT n_b EQUAL 0)
        message(SEND_ERROR "${name} ${blendMode}: the sabotaged self-test was not refused, or "
                           "${n_b} passes went through the entries (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
      # the failure's diagnosis (rd_check_diag.h): the arm's passes with and without the entries
      # (the same keys and DrawCB words, no pipeline bound for two keys: the sabotage is the
      # entry's), the frame without the probe, the frame without the entries again with its own
      # pipelines after it (the picture without, 0 from it: no replay order's), then through
      # pipelines made again without the driver's cache and through it, each as far from the
      # picture with the entries as the failure counted (the fresh one 0 from the one without),
      # binds turned (the path ran)
      set(passRe "vu lean: self-test failed in the [a-z]+ arm: its replays' passes with the entries and without: [0-9]+ and [0-9]+ passes, 0 apart in a key's or a DrawCB's words but the entry, 0 pipelines bound for two keys")
      set(diagRe "vu lean: self-test failed in the [a-z]+ arm: ([0-9]+) of [0-9]+x[0-9]+ texels apart, the first at texel [0-9]+: without the depth probe texel [0-9]+ is [0-9A-F]+ with the entries, [0-9A-F]+ without [^|]*\\| the frame without the entries again with its own pipelines \\(after the frame without the probe\\): ([0-9]+) from the picture with the entries, ([0-9]+) from the one without \\| without the driver's cache: ([0-9]+) of [0-9]+ texels apart from the picture with the entries \\(([0-9]+) binds turned to ([0-9]+) pipelines made again, 0 failed\\), ([0-9]+) from the one without \\| through the driver's cache: ([0-9]+) of [0-9]+ texels apart")
      if(NOT log_b MATCHES "${passRe}")
        message(SEND_ERROR "${name} ${blendMode}: no line of the failed arm's passes, or its "
                           "replays' keys apart (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      elseif(NOT log_b MATCHES "${diagRe}")
        message(SEND_ERROR "${name} ${blendMode}: no diagnosis line (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      elseif(NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_2 OR NOT CMAKE_MATCH_3 EQUAL 0 OR
             NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_4 OR NOT CMAKE_MATCH_7 EQUAL 0 OR
             NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_8 OR CMAKE_MATCH_5 LESS 1 OR
             CMAKE_MATCH_6 LESS 1)
        message(SEND_ERROR "${name} ${blendMode}: the diagnosis's counts (${CMAKE_MATCH_1} apart; "
                           "with its own pipelines ${CMAKE_MATCH_2} and ${CMAKE_MATCH_3} from the "
                           "one without; ${CMAKE_MATCH_4} (${CMAKE_MATCH_7} from the one without) "
                           "and ${CMAKE_MATCH_8} drawn again; ${CMAKE_MATCH_5} binds turned to "
                           "${CMAKE_MATCH_6} pipelines) (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(MODE STREQUAL "selftest")
      # the unit's own line alone (other units' lines have the same words)
      set(onB -1)
      if(log_b MATCHES "vu lean: [^\n]*on \\(self-test passed")
        set(onB 0)
      endif()
      if(onB LESS 0)
        message(SEND_ERROR "${name} ${blendMode}: the self-test did not pass (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(MODE STREQUAL "unmade")
      # the check waited for its entries' pipelines and drew again: passed
      if(NOT log_b MATCHES "vu lean: [^\n]*on \\(self-test passed[^\n]*its entries' pipelines made in ([0-9]+) replays")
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
      if(log_b MATCHES "vu lean: [^\n]*held \\(self-test not run: pipelines not made \\(")
        set(heldB 0)
      endif()
      # the unit's own line alone (other units' lines have the same words)
      set(offB -1)
      if(log_b MATCHES "vu lean: [^\n]*off for the run \\(self-test")
        set(offB 0)
      endif()
      if(heldB LESS 0 OR offB GREATER -1 OR NOT n_b EQUAL 0)
        message(SEND_ERROR "${name}: pipelines never made: not \"held (self-test not run: "
                           "pipelines not made\", or off for the run, or ${n_b} passes through "
                           "the entries (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    message(STATUS "${name} ${blendMode}: ${n_b} passes through the lean entries (${e_b})")
    math(EXPR total "${total} + ${n_b}")
    math(EXPR i "${i} + 1")
  endforeach()
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_vu_lean_ab: no fixture ran from ${LIST}")
endif()
if(MODE STREQUAL "ab" AND total EQUAL 0)
  message(FATAL_ERROR "rd_vu_lean_ab: no pass went through the lean entries over the list")
endif()
if(MODE STREQUAL "ab" AND colMali EQUAL 0)
  message(FATAL_ERROR "rd_vu_lean_ab: no colour-role pass (the one-pass blend's carry among them) "
                      "through a _col module on the mali leg over the list")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_vu_lean_ab: ${failures} failures")
endif()
