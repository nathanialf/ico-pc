# rd_aura_cost_ab: the rc bench's splits of the aura's move and of list 11
# (port/render/rd_aura_cost.h; docs/port/RENDER_PERF.md "The aura's move and list 11 on the
# Adreno 640") on the fixtures of -DLIST (port/render/test/fixtures/lists/aura_cost.txt) at the
# Pixel 4 XL's setting without the local read (ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1;
# Enhanced 3040x1440 Full height), the move's self-test run (ICO_RD_AURA_MOVE=1) and the aura's
# paste split planned by the band's snapshot (ICO_RD_AURA_PASTE=band, as on the phones),
# rd_replay_tool DUMP OUT.png --bench 1 --bench-candidates DIR.  Each run must
#   exit 0 and say "bench: done; every variant ran: N of N" (bench_variants: the path ran),
#   where the frame has the aura: hold a line for each of the move's rows (the three on its
#   paste, then its small passes alone, its paste alone, its paste in the open pass and SCENE
#   begun again without its loads, ..., fx_frame_ps's textured path taken apart: one load, no
#   load, the paste by fx_aura_lerp_ps, the last where its self-test passed: each says "aura
#   cost: WHAT" once it acted) and the aura's
#   bound ("the aura not drawn"); the unblended
#   row's log line "aura cost: WHAT (the rc bench's row" (the row changed the paste: the path ran;
#   rd_aura_cost.c kText); the split's and the GS taps' either that line or "aura cost: WHAT: not
#   taken on this frame: WHY" (each acts on a moved paste of its own premise, a split planned over
#   rows proven alpha 0, a read above 1x by the kernel, which a frame may not have: neither took
#   on fx-phone-4657; the row's line is then the finding),
#   where the frame has list 11: hold the line of the row "list 11 not drawn" (the join's row is
#   offered where the fx plan does not read by the local read; its "aura cost:" line only where
#   the open pass before list 11 has no depth, reported, not required),
#   and give the picture after the bench the bytes of the one before it (or say that the frame's
#   picture differs from one baseline replay to the next).
# No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
# the aura's and list 11's rows alone (ICO_RD_BENCH_ROWS, the remote's bench-run ROWS: every
# row below holds one of the two words), the baseline always run
set(envs ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_RD_AURA_MOVE=1
         ICO_RD_AURA_PASTE=band ICO_RD_BENCH_ROWS=aura+list_11)
set(args --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
# the move's rows: the name in the bench (rd_bench.c) @ the words its mode logs (rd_aura_cost.c)
set(auraRows
  "the aura at the shadow break, its paste split by rows (the alpha alone where FEED128 is 0)@the aura's moved paste split by rows: the alpha alone over the rows its source is proven alpha 0, the blend over the band's"
  "the aura at the shadow break, its paste by the GS's own taps (no above-1x kernel, priced)@the aura's moved paste reading FEED128 by the GS's own taps (not the above-1x kernel)"
  "the aura at the shadow break, its paste unblended (priced: the picture changes)@the aura's moved paste with the blend off (its term written over SCENE)"
  "the aura at the shadow break without its small passes (the paste alone, priced: the picture changes)@the aura at the shadow break without its small passes (the paste alone)"
  "the aura at the shadow break without its paste (the small passes alone, priced: the picture changes)@the aura at the shadow break without its paste (the small passes alone)"
  "the aura at the shadow break, FEED128 readable before SCENE begins again (its paste in the open pass)@FEED128 made readable right after the aura's small passes at the shadow break (the moved paste in SCENE's open pass)"
  "the aura at the shadow break, SCENE begun again after its small passes without its loads (priced: the picture changes)@SCENE begun again after the aura's small passes at the shadow break without its loads"
  "the aura's small passes at the shadow break, its paste by its snapshot as in place (the same picture)@the aura's small passes at the shadow break, its paste by the snapshot as in place"
  "the aura at the shadow break, its paste reading no texture (priced: the picture changes)@the aura's moved paste reading no texture (its RGBAQ alone)"
  "the aura at the shadow break, its paste reading a 1x1 texture (priced: the picture changes)@the aura's moved paste reading a 1 x 1 texture in FEED128's place"
  "the aura at the shadow break, its paste without a depth (priced where it had one)@the aura's moved paste without a depth attached or tested"
  "the aura at the shadow break, its paste at the nearest texel (one load, priced: the picture changes)@the aura's moved paste by fx_frame_ps at the nearest texel (one load)"
  "the aura at the shadow break, its paste's addresses without its loads (fx_frame_noload_ps, priced)@the aura's moved paste by fx_frame_noload_ps (fx_frame_ps's addresses, no texture read)"
  "the aura at the shadow break, its paste by fx_aura_lerp_ps (its own entry, not fx_frame_ps)@the aura's moved paste by fx_aura_lerp_ps (its own entry)")
# the aura's bound (rd_bench.c): offered wherever the frame has the aura
set(auraBound "the aura not drawn (a bound, priced: the picture changes)")
set(joinRow "list 11 joined to the open pass without SCENE's depth (priced: the join's bound)")
set(joinSaid "list 11's draws that use no depth in the open pass on SCENE without its depth")
set(failures 0)
set(first TRUE)
set(i 0)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${name})
  set(pics "${OUT}/pics${i}")
  file(MAKE_DIRECTORY "${pics}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${envs}
                          "${TOOL}" "${dump}" "${OUT}/d${i}.png" ${args} --bench 1
                          --bench-candidates "${pics}"
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(first AND rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  set(first FALSE)
  file(WRITE "${OUT}/d${i}.txt" "${out}\n--- stderr ---\n${err}")
  if(NOT rc EQUAL 0)
    # with the renderer's shadow lines from stderr (the shadow levels' sizes, the shadow
    # count's check and trial, rd_shadow_count.c): a CI log keeps no d${i}.txt, and a row
    # with no timed replay kept was the shadow levels' above the cap in every failed run
    string(REPLACE ";" "," errFlat "${err}")
    string(REGEX MATCHALL "rd: shadow (count|levels)[^\n]*" shadowSaid "${errFlat}")
    string(REPLACE ";" "\n" shadowSaid "${shadowSaid}")
    message(FATAL_ERROR "${name}: the bench's run exited ${rc} (${OUT}/d${i}.txt):\n${out}\n"
                        "--- its shadow lines (stderr) ---\n${shadowSaid}")
  endif()
  if(NOT out MATCHES "bench: done; every variant ran: ([0-9]+) of ([0-9]+)")
    message(FATAL_ERROR "${name}: no \"every variant ran\" line (${OUT}/d${i}.txt)")
  endif()
  if(NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_2)
    message(FATAL_ERROR "${name}: ${CMAKE_MATCH_1} of ${CMAKE_MATCH_2} variants ran")
  endif()
  string(REPLACE ";" "," flat "${out}")
  rd_fixture_require(${name} "${flat}" bench_variants)
  if(NOT out MATCHES "bench: the picture after the bench: the same bytes as before it" AND
     NOT out MATCHES "bench: the frame's picture differs from one baseline replay to the next")
    message(SEND_ERROR "${name}: the picture after the bench is not the one before it "
                       "(${OUT}/d${i}.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  set(rows 0)
  # the move's rows, where the frame has the aura and the move's self-test passed (its first
  # row offered)
  string(FIND "${out}" "bench: frame 1 | the aura at the shadow break, its paste split by rows" atAura)
  string(FIND "${out}" "bench: frame 1 | the aura with its break (not at the shadow break) | " atMove)
  if(atMove GREATER_EQUAL 0 OR atAura GREATER_EQUAL 0)
    foreach(pair IN LISTS auraRows)
      string(FIND "${pair}" "@" at)
      string(SUBSTRING "${pair}" 0 ${at} row)
      math(EXPR from "${at} + 1")
      string(SUBSTRING "${pair}" ${from} -1 said)
      # the paste's own entry's row: offered where its self-test passed (rd_aura_lerp.c)
      string(FIND "${err}" "aura lerp: on (self-test passed" atLerpOn)
      if(row MATCHES "fx_aura_lerp_ps" AND atLerpOn LESS 0)
        message(STATUS "${name}: fx_aura_lerp_ps's self-test did not pass: its row not offered")
        continue()
      endif()
      string(FIND "${out}" "bench: frame 1 | ${row} | " atRow)
      if(atRow LESS 0)
        message(SEND_ERROR "${name}: no line for \"${row}\" (${OUT}/d${i}.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
      string(FIND "${err}" "aura cost: ${said} (the rc bench's row" atSaid)
      string(FIND "${err}" "aura cost: ${said}: not taken on this frame: " atKept)
      if(atSaid LESS 0 AND atKept GREATER_EQUAL 0 AND NOT row MATCHES "unblended")
        string(SUBSTRING "${err}" ${atKept} 400 keptLine)
        string(REGEX REPLACE "\n.*" "" keptLine "${keptLine}")
        message(STATUS "${name}: ${keptLine}")
      elseif(atSaid LESS 0)
        message(SEND_ERROR "${name}: the row \"${row}\" changed no paste and said no why (no "
                           "\"aura cost: ${said}\" line; ${OUT}/d${i}.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
      math(EXPR rows "${rows} + 1")
    endforeach()
    string(FIND "${out}" "bench: frame 1 | ${auraBound} | " atBound)
    if(atBound LESS 0)
      message(SEND_ERROR "${name}: no line for \"${auraBound}\" (${OUT}/d${i}.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  endif()
  # list 11's rows, where the frame has list 11
  string(FIND "${out}" "bench: frame 1 | list 11 not drawn (the pause menu, priced: the picture changes) | " atL11)
  if(atL11 GREATER_EQUAL 0)
    math(EXPR rows "${rows} + 1")
    string(FIND "${out}" "bench: frame 1 | ${joinRow} | " atJoin)
    if(atJoin LESS 0)
      message(SEND_ERROR "${name}: list 11's join row not offered without the local read "
                         "(${OUT}/d${i}.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
    string(FIND "${err}" "aura cost: ${joinSaid}" atJoinSaid)
    if(atJoinSaid LESS 0)
      message(STATUS "${name}: list 11's join row joined nothing (the open pass before it has "
                     "SCENE's depth on this frame)")
    else()
      message(STATUS "${name}: list 11's join row joined a draw")
    endif()
  endif()
  if(rows EQUAL 0)
    message(SEND_ERROR "${name}: neither the move's rows nor list 11's offered (${OUT}/d${i}.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  message(STATUS "${name}: ${rows} rows of the aura's and list 11's split offered and ran")
  math(EXPR i "${i} + 1")
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_aura_cost_ab: no fixture in ${LIST}")
endif()
if(failures GREATER 0 OR RDFX_FAILURES GREATER 0)
  message(FATAL_ERROR "rd_aura_cost_ab: ${failures} failures, ${RDFX_FAILURES} fixtures' declared "
                      "properties did not hold")
endif()
