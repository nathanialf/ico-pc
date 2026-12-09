# rd_adreno_ab: the rc bench's adreno rows, one mechanism of a tile-based GPU each
# (port/render/rd_adreno_rows.h; docs/port/ANDROID_DIAGNOSTICS_BENCH.md "The adreno rows") on the
# fixtures of -DLIST (port/render/test/fixtures/lists/adreno.txt) at the Pixel 4 XL's setting
# without the local read (ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1; Enhanced 3040x1440
# Full height), rd_replay_tool DUMP OUT.png --bench 1 --bench-candidates DIR, a run a fixture with
# the adreno rows alone (ICO_RD_BENCH_ROWS=adreno, the remote's bench-run adreno) and the motion
# blur by its swap (ICO_RD_MBLUR_PASS=0), and where the line names CLERP a second run with the
# constant form drawn (ICO_RD_MBLUR_PASS=bench, its self-test's SCENE case) and that row alone.
# Each run must
#   exit 0 and say "bench: done, every variant ran: N of N" (the path ran),
#   offer each row the line names (a "bench: frame 1 | NAME | " line),
#   for each of them hold its "rd: adreno: NAME: " line (the row took effect: the path ran) with
#   what it did: FRAME_MB "drawn whole by fx_frame_ps", CLERP "the blend off", LRZ0 and LRZ3
#   "an empty draw", NOZ a count of states above 0, the rejection rows (the word REJ) their 4
#   layers drawn in SCENE's open pass where the row puts them with the draws they added, the probe draws (the word PROBES) their
#   module drawn over SCENE in a pass of its own, or in SCENE's open pass where one is open at
#   lists 4 to 7's starts (else the line says it was not), the motion blur's pass's probes (the
#   word MBPROBES) their module drawn over the target in the motion blur's pass in place of its
#   draws (DISPLAY bound as the snapshot too for MB_FULL_DD), MB_NO_EDGE (the word MBEDGE) the
#   motion blur's inside drawn alone with its edge rects left out,
#   give the exact rows' pictures the baseline's (their picture check: "differing 0"),
#   and give the picture after the bench the bytes of the one before it (or say that the frame's
#   picture differs from one baseline replay to the next).
# -DROWS=<ICO_RD_BENCH_ROWS> (optional; default adreno, every adreno row): the rows run; the
# rejection rows' own test (rd_adreno_rej_ab) names those rows alone.
# No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
# the short form (docs/port/TESTING.md "The fixture A/B tests' short forms"): the Pixel 4 XL's
# path at half its size each way (1520x720: the same rows offered, each replay a quarter of the
# pixels); described, not run: 3040x1440
set(args --enhanced --resolution 1520x720 --full-height --present 1520x720)
# the rows' names (rd_adreno_rows.c k_rows), their words, whether exact, what their line says
# (a regex: its brackets escaped)
set(row_FRAME_MB "adreno: the motion blur by fx_frame_ps in its swap's pass (the constant form's module)")
set(said_FRAME_MB ": the motion blur drawn whole by fx_frame_ps in its swap's pass")
set(exact_FRAME_MB TRUE)
set(row_CLERP "adreno: the constant form's motion blur, its blend off, not its swap (priced)")
set(said_CLERP ": the motion blur by fx_frame_ps in place of its swap, the blend off")
set(exact_CLERP FALSE)
set(row_LRZ0 "adreno: LRZ ended at list 0's first draw by an empty draw, Z ALWAYS with Z write")
set(said_LRZ0 ": an empty draw \\(zero area, colour mask 0\\)")
set(exact_LRZ0 TRUE)
set(row_LRZ3 "adreno: the same empty draw at list 2's end in SCENE's open pass")
set(said_LRZ3 ": an empty draw \\(zero area, colour mask 0\\)")
set(exact_LRZ3 TRUE)
set(row_NOZ "adreno: lists 0-2's blended draws without their Z write (priced)")
set(said_NOZ ": [1-9][0-9]* states of lists 0-2 with the blend on drawn without their Z write")
set(exact_NOZ FALSE)
# the probe draws: in a pass of its own after the walk (drawn on every frame with SCENE), and in
# SCENE's open pass at lists 4 to 7's starts (drawn, or said not open there)
set(own_said ": adreno_[a-z]+_ps drawn over SCENE [0-9]+x[0-9]+ in a pass of its own after the walk")
set(open_said ": (adreno_[a-z]+_ps drawn over SCENE [0-9]+x[0-9]+ in its open pass with its depth|no draw: SCENE's pass with its depth not open at lists 4 to 7's starts)")
set(row_PR_CONST_OWN "adreno: one full-target draw in a pass of its own, a constant colour (blend on)")
set(row_PR_POINT_OWN "adreno: one full-target draw in a pass of its own, one point load (blend on)")
set(row_PR_BIL_OWN "adreno: one full-target draw in a pass of its own, one bilinear tap (blend on)")
set(row_PR_POINT_OWN_NB "adreno: one full-target draw in a pass of its own, one point load, blend off")
set(row_PR_POINT_OWN_Z "adreno: one full-target draw in a pass of its own with SCENE's depth, one point load")
set(row_PR_CONST_OPEN "adreno: one full-target draw in SCENE's open pass, a constant colour (blend on)")
set(row_PR_POINT_OPEN "adreno: one full-target draw in SCENE's open pass, one point load (blend on)")
set(row_PR_BIL_OPEN "adreno: one full-target draw in SCENE's open pass, one bilinear tap (blend on)")
set(row_PR_POINT_OPEN_NB "adreno: one full-target draw in SCENE's open pass, one point load, blend off (priced)")
foreach(w PR_CONST_OWN PR_POINT_OWN PR_BIL_OWN PR_POINT_OWN_Z)
  set(said_${w} "${own_said}")
  set(exact_${w} TRUE)
endforeach()
set(said_PR_POINT_OWN_NB "${own_said}")
set(exact_PR_POINT_OWN_NB FALSE)
foreach(w PR_CONST_OPEN PR_POINT_OPEN PR_BIL_OPEN)
  set(said_${w} "${open_said}")
  set(exact_${w} TRUE)
endforeach()
set(said_PR_POINT_OPEN_NB "${open_said}")
set(exact_PR_POINT_OPEN_NB FALSE)
set(probes PR_CONST_OWN PR_POINT_OWN PR_BIL_OWN PR_POINT_OWN_NB PR_POINT_OWN_Z PR_CONST_OPEN
           PR_POINT_OPEN PR_BIL_OPEN PR_POINT_OPEN_NB)
# the motion blur's pass: a probe in place of its draws (all priced), and its inside alone
set(mb_said ": adreno_(const|mb_[a-z0-9]+)_ps drawn over [0-9]+x[0-9]+ in the motion blur's pass \\((colour alone|with a depth attachment)\\) in place of its draws: ")
set(row_MB_CONST "adreno: the motion blur's draw by a constant colour in its pass (priced)")
set(row_MB_D1 "adreno: the motion blur's draw by one load of DISPLAY (priced)")
set(row_MB_D4 "adreno: the motion blur's draw by four loads of DISPLAY (priced)")
set(row_MB_S1 "adreno: the motion blur's draw by one load of its snapshot (priced)")
set(row_MB_FULL "adreno: the motion blur's draw by its arithmetic at fixed offsets (priced)")
set(row_MB_FULL_DD "adreno: the motion blur's draw by its arithmetic, DISPLAY as its snapshot (priced)")
set(mbprobes MB_CONST MB_D1 MB_D4 MB_S1 MB_FULL MB_FULL_DD)
foreach(w IN LISTS mbprobes)
  set(said_${w} "${mb_said}")
  set(exact_${w} FALSE)
endforeach()
set(said_MB_FULL_DD ": adreno_mb_full_ps drawn over [0-9]+x[0-9]+ in the motion blur's pass \\([a-z ]+\\) in place of its draws: its source read four times, and once more bound as the snapshot ")
# the rejection rows (the word REJ): 4 failing layers in SCENE's open pass, the exact ones
# with the baseline's picture, each saying where it drew and the draws it added
set(row_REJ_END "adreno: 4 layers failing the depth test at list 2's end (LRZ as lists 0-2 left it)")
set(said_REJ_END ": 4 full-target layers at depth 0.0 under GREATER, no Z or colour write, drawn in SCENE's open pass [0-9]+x[0-9]+ at list 3's start \\(4 draws added\\)")
set(exact_REJ_END TRUE)
set(row_REJ_OFF "adreno: the 4 failing layers after the LRZ-ending empty draw at list 2's end (no LRZ)")
set(said_REJ_OFF ": 4 full-target layers [^\n]* at list 3's start, after the LRZ-ending empty draw \\(5 draws added\\)")
set(exact_REJ_OFF TRUE)
set(row_REJ_BZ "adreno: the 4 failing layers before lists 0-2's first blended draw with Z write")
set(said_REJ_BZ ": 4 full-target layers [^\n]* at list [012] before its first blended draw with Z write \\(4 draws added\\)")
set(exact_REJ_BZ TRUE)
set(row_REJ_NOZ "adreno: lists 0-2's blended draws without Z write, then the 4 failing layers (priced)")
set(said_REJ_NOZ ": 4 full-target layers [^\n]* \\(4 draws added\\), [1-9][0-9]* states of lists 0-2 with the blend on without Z write")
set(exact_REJ_NOZ FALSE)
set(rejs REJ_END REJ_OFF REJ_BZ REJ_NOZ)
set(row_MB_NO_EDGE "adreno: the motion blur's inside alone, its edge rects left out (priced)")
set(said_MB_NO_EDGE ": the motion blur's inside drawn alone, [1-9][0-9]* edge rects beside it left out")
set(exact_MB_NO_EDGE FALSE)
set(failures 0)
set(first TRUE)
set(i 0)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${name})
  set(runs swap)
  rd_fixture_list_word(${name} CLERP wantClerp)
  rd_fixture_list_word(${name} PROBES hasProbes)
  rd_fixture_list_word(${name} MBPROBES hasMbProbes)
  if(PART STREQUAL "main" OR PART STREQUAL "probes")
    set(wantClerp FALSE) # the constant form's run is the mbprobes shard's
  endif()
  rd_fixture_list_word(${name} FRAME_MB hasFrame)
  rd_fixture_list_word(${name} MBEDGE hasEdge)
  if((PART STREQUAL "main" AND NOT hasFrame) OR (PART STREQUAL "edge" AND (hasFrame OR NOT hasEdge)))
    continue() # main: the frames with the module's row; edge: the MBEDGE-only frame
  endif()
  if(PART STREQUAL "probes" OR PART STREQUAL "mbprobes")
    if((PART STREQUAL "probes" AND NOT hasProbes) OR (PART STREQUAL "mbprobes" AND NOT hasMbProbes))
      continue()
    endif()
  endif()
  if(wantClerp)
    list(APPEND runs const)
  endif()
  foreach(run IN LISTS runs)
    if(run STREQUAL "swap")
      set(rows adreno)
      if(DEFINED ROWS)
        set(rows "${ROWS}")
      endif()
      set(words FRAME_MB LRZ0 LRZ3 NOZ ${probes} ${mbprobes} MB_NO_EDGE ${rejs})
      # -DPART (without -DROWS): the suite's three shards of the adreno rows (each under two
      # minutes on lavapipe, the merge check's budget): main the module's, the LRZ and the Z write
      # rows; edge MBEDGE's run; probes the probe draws; mbprobes the motion blur's pass's
      # eight probes and the constant form's run
      if(NOT DEFINED ROWS AND PART STREQUAL "probes")
        set(rows "one_full-target_draw")
        set(words ${probes})
      elseif(NOT DEFINED ROWS AND PART STREQUAL "mbprobes")
        set(rows "the_motion_blur's_draw_by")
        set(words ${mbprobes})
      elseif(NOT DEFINED ROWS AND PART STREQUAL "main")
        set(rows "constant_form's_module+LRZ_ended+the_same_empty_draw+without_their_Z_write")
        set(words FRAME_MB LRZ0 LRZ3 NOZ)
      endif()
      # a fixture whose one word is MBEDGE runs that row alone (the merge check's time budget)
      rd_fixture_list_word(${name} FRAME_MB anyFrame)
      rd_fixture_list_word(${name} LRZ0 anyLrz)
      rd_fixture_list_word(${name} MBEDGE edge)
      if(edge AND NOT anyFrame AND NOT anyLrz AND NOT DEFINED ROWS)
        set(rows "motion_blur's_inside_alone")
        set(words MB_NO_EDGE)
      endif()
      set(envs ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_RD_MBLUR_PASS=0
               "ICO_RD_BENCH_ROWS=${rows}")
    else()
      set(envs ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_RD_MBLUR_PASS=bench
               "ICO_RD_BENCH_ROWS=constant_form's_motion_blur")
      set(words CLERP)
    endif()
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
    set(tag "${name} (${run})")
    if(NOT rc EQUAL 0)
      message(FATAL_ERROR "${tag}: the bench's run exited ${rc} (${OUT}/d${i}.txt):\n${out}")
    endif()
    # semicolons in the output would split a CMake list: the text flattened first
    string(REPLACE ";" "," flat "${out}")
    string(REPLACE ";" "," flatErr "${err}")
    if(NOT flat MATCHES "bench: done, every variant ran: ([0-9]+) of ([0-9]+)")
      message(FATAL_ERROR "${tag}: no \"every variant ran\" line (${OUT}/d${i}.txt)")
    endif()
    if(NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_2)
      message(FATAL_ERROR "${tag}: ${CMAKE_MATCH_1} of ${CMAKE_MATCH_2} variants ran")
    endif()
    if(NOT flat MATCHES "bench: the picture after the bench: the same bytes as before it" AND
       NOT flat MATCHES "bench: the frame's picture differs from one baseline replay to the next")
      message(SEND_ERROR "${tag}: the picture after the bench is not the one before it "
                         "(${OUT}/d${i}.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
    set(ran "")
    foreach(word IN LISTS words)
      rd_fixture_list_word(${name} ${word} want)
      if(word MATCHES "^PR_")
        rd_fixture_list_word(${name} PROBES want) # every probe row on a fixture with the word
      elseif(word MATCHES "^REJ_")
        rd_fixture_list_word(${name} REJ want) # the four rejection rows
      elseif(word STREQUAL "MB_NO_EDGE")
        rd_fixture_list_word(${name} MBEDGE want)
      elseif(word MATCHES "^MB_")
        rd_fixture_list_word(${name} MBPROBES want) # the motion blur's pass's probes
      endif()
      if(NOT want)
        continue()
      endif()
      set(row "${row_${word}}")
      string(FIND "${flat}" "bench: frame 1 | ${row} | " atRow)
      if(atRow LESS 0)
        message(SEND_ERROR "${tag}: no row \"${row}\" offered (${OUT}/d${i}.txt)")
        math(EXPR failures "${failures} + 1")
        continue()
      endif()
      string(FIND "${flatErr}" "rd: adreno: ${row}: " atSaid)
      if(atSaid LESS 0)
        message(SEND_ERROR "${tag}: \"${row}\" took no effect (no \"rd: adreno: ${row}: \" "
                           "line, ${OUT}/d${i}.txt)")
        math(EXPR failures "${failures} + 1")
        continue()
      endif()
      string(LENGTH "rd: adreno: ${row}" skip)
      math(EXPR atWhat "${atSaid} + ${skip}")
      string(SUBSTRING "${flatErr}" ${atWhat} 300 said)
      if(NOT said MATCHES "^${said_${word}}")
        string(REGEX REPLACE "\n.*" "" first_line "${said}")
        message(SEND_ERROR "${tag}: \"${row}\" said \"${first_line}\", not what it is for "
                           "(${OUT}/d${i}.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(exact_${word} AND NOT said MATCHES "^: no draw: ")
        # exact: the picture check's verdict on it
        string(FIND "${flat}" "bench: frame 1 | ${row} | " atVerdict REVERSE)
        string(SUBSTRING "${flat}" ${atVerdict} 600 verdict)
        if(NOT verdict MATCHES "differing 0")
          message(SEND_ERROR "${tag}: \"${row}\" changed the picture (${OUT}/d${i}.txt)")
          math(EXPR failures "${failures} + 1")
        endif()
      endif()
      list(APPEND ran ${word})
    endforeach()
    message(STATUS "${tag}: the adreno rows offered and taken: ${ran}")
    math(EXPR i "${i} + 1")
  endforeach()
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_adreno_ab: no fixture in ${LIST}")
endif()
if(failures GREATER 0 OR RDFX_FAILURES GREATER 0)
  message(FATAL_ERROR "rd_adreno_ab: ${failures} failures, ${RDFX_FAILURES} fixtures' "
                      "declared properties did not hold")
endif()
