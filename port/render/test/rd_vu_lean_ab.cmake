# rd_vu_lean_ab: list 0's no-planes passes by the lean entries (port/render/rd_vu_lean.c;
# docs/port/RENDER_PERF_2.md "The scene's own fragments by lean entries") against vu_np_ps, on every
# fixture of the list (port/render/test/fixtures/lists/vu_lean.txt), rd_replay_tool DUMP OUT.png
# --stats at the Pixel 4 XL's setting (Enhanced 3040x1440 Full height) with the native draw on
# (ICO_RD_NATIVE_DRAW=1), with dual-source blending and with the two-pass blend forced
# (ICO_RD_NO_DUAL=1).
# MODE=ab: run A ICO_RD_VU_LEAN=0 against run B =1 (on without the self-test; both arms --repeat 2,
# the entries' pipelines made at the second replay's start): the pictures byte for
# byte, B's stats line "N passes through the lean entries" with N above 0 over the list (the path
# ran; each fixture's count printed), A's 0.
# MODE=selftest: B under --game-selftests and ICO_RD_VU_LEAN=held: its self-test passed ("vu lean:
# ... on (self-test passed"), A's bytes.  MODE=sabotage: the same with =sabotage: refused ("off for
# the run (self-test failed"), no pass through the entries, A's bytes.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder> -DMODE=<mode>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
set(args --enhanced --resolution 3040x1440 --full-height --present 3040x1440 --stats)
set(failures 0)
set(first TRUE)
set(total 0)
set(i 0)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  foreach(blendMode dual nodual)
    set(modeEnv "")
    if(blendMode STREQUAL "nodual")
      # the two-pass blend forced on the dual-source device (ICO_RD_NO_DUAL=1: the passes the
      # two-pass lean modules draw, rd__vl_init's makeNoDual).  Not ICO_VK_FAKE_NO_DUAL=1: without
      # dual-source blending vu_np_ps itself is never made (rd_replay.c makes only its _nodual
      # twin), so the pixel plan draws no pass without the planes (rd_pixel_plan.c twinLoaded)
      # and the unit says "off (vu_np_ps not loaded: no pass for them)": nothing to compare
      set(modeEnv ICO_RD_NO_DUAL=1)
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
        endif()
      elseif(MODE STREQUAL "selftest")
        set(sw ICO_RD_VU_LEAN=held)
        set(extra --game-selftests)
      elseif(MODE STREQUAL "sabotage")
        set(sw ICO_RD_VU_LEAN=sabotage)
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
    if(MODE STREQUAL "sabotage")
      string(FIND "${log_b}" "off for the run (self-test failed" offB)
      if(offB LESS 0 OR NOT n_b EQUAL 0)
        message(SEND_ERROR "${name} ${blendMode}: the sabotaged self-test was not refused, or "
                           "${n_b} passes went through the entries (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
      # the failure's diagnosis (rd_check_diag.h): the arm's passes with and without the entries
      # (the same keys and DrawCB words, no pipeline bound for two keys: the sabotage is the
      # entry's), the frame without the probe, and the frame without the entries again through
      # pipelines made again without the driver's cache and through it, each as far from the
      # picture with the entries as the failure counted, binds turned (the path ran)
      set(passRe "vu lean: self-test failed in the [a-z]+ arm: its replays' passes with the entries and without: [0-9]+ and [0-9]+ passes, 0 apart in a key's or a DrawCB's words but the entry, 0 pipelines bound for two keys")
      set(diagRe "vu lean: self-test failed in the [a-z]+ arm: ([0-9]+) of [0-9]+x[0-9]+ texels apart, the first at texel [0-9]+: without the depth probe texel [0-9]+ is [0-9A-F]+ with the entries, [0-9A-F]+ without [^|]*\\| the frame without the entries again without the driver's cache: ([0-9]+) of [0-9]+ texels apart from the picture with the entries \\(([0-9]+) binds turned to ([0-9]+) pipelines made again, 0 failed\\) \\| through the driver's cache: ([0-9]+) of [0-9]+ texels apart")
      if(NOT log_b MATCHES "${passRe}")
        message(SEND_ERROR "${name} ${blendMode}: no line of the failed arm's passes, or its "
                           "replays' keys apart (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      elseif(NOT log_b MATCHES "${diagRe}")
        message(SEND_ERROR "${name} ${blendMode}: no diagnosis line (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      elseif(NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_2 OR NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_5 OR
             CMAKE_MATCH_3 LESS 1 OR CMAKE_MATCH_4 LESS 1)
        message(SEND_ERROR "${name} ${blendMode}: the diagnosis's counts (${CMAKE_MATCH_1} apart; "
                           "${CMAKE_MATCH_2} and ${CMAKE_MATCH_5} drawn again; ${CMAKE_MATCH_3} "
                           "binds turned to ${CMAKE_MATCH_4} pipelines) (${dir}/b.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(MODE STREQUAL "selftest")
      string(FIND "${log_b}" "on (self-test passed" onB)
      if(onB LESS 0)
        message(SEND_ERROR "${name} ${blendMode}: the self-test did not pass (${dir}/b.txt)")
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
if(failures GREATER 0)
  message(FATAL_ERROR "rd_vu_lean_ab: ${failures} failures")
endif()
