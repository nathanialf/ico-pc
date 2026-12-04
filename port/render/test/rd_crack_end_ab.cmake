# rd_crack_end_ab and rd_crack_end_sabotage: the crack fill at the end
# (port/render/rd_crack_end.c; docs/port/RENDER_PERF_2.md "The crack fill at
# the end") against the fill at its place after lists 4-6.  For every
# fixture the list names (port/render/test/fixtures/lists/present_scene.txt:
# a listed fixture that is absent or does not expand to its pinned SHA-256
# FAILS), rd_replay_tool --stats --repeat 3 (the first replay asks the
# present fold's self-test, the second runs it and folds its reduction, the
# third owes its fill at the end and the fold's read takes it) with
# ICO_RD_PRESENT_SCENE=0 and ICO_RD_PRESENT_FOLD=1, at the phone's and a
# desktop's exact width (rd_present_fold_ab's settings), three ways:
# ICO_RD_CRACK_END=0 (today), =1 (the fill at the end) and =0 with
# --no-crack-fill (no fill).  tools/crack_end_ab.py (its own self-test
# first, both ways) measures the three pictures: the pixels today's fill
# changed (T), those of them the fill at the end left as without a fill (U,
# which must be 0), the pixels over 2 levels from today's (D, with their
# box, a 4 x 4 grid of counts and the first eight: reported, not held: the
# owner's ruling decides).  Where the end run's stats say "the last replay
# took it" its passes are no more than today's run (one fewer where today's
# fill has a pass of its own; the line prints both).  Some fixture must
# take it, and some end run's log must say "crack fill at the end:
# self-test passed".
# SABOTAGE=1 (rd_crack_end_sabotage): the first fixture at the phone's
# setting with ICO_RD_CRACK_END=sabotage: the log must say "crack fill at the
# end: off for this session: the self-test refused", the stats "did not",
# and the picture must be today's byte for byte.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the
# fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<a
# fixture list> -DPY=<python3> -DMEASURE=<tools/crack_end_ab.py> -DOUT=<a
# folder the test may write> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(dumps "")
set(failures 0)
rd_fixture_list("${LIST}" names)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  list(APPEND dumps "${d}")
endforeach()
list(LENGTH dumps ndumps)
file(MAKE_DIRECTORY "${OUT}/tmp")

set(settings phone desk)
set(env_phone ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_VU_PREPASS=0)
set(args_phone --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
set(env_desk "")
set(args_desk --enhanced --resolution 1920x1080 --full-height --full-pixel --present 1920x1080)
set(endRe "stats: crack end (on|off|sabotage) \\(self-test (passed|refused|not run)\\): the last replay (took it|did not)")
set(trafficRe "stats: traffic: colour ([0-9.]+) MB loaded ([0-9.]+) MB stored[^\n]* ([0-9]+) passes")
set(measureRe "today filled ([0-9]+), the end fill left ([0-9]+) unfilled, ([0-9]+) over")

# one run: the tool's exit, its output in out_<var>, its picture in png
function(runOne var dump png mode env)
  file(REMOVE "${png}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env "TMPDIR=${OUT}/tmp" ICO_RD_PRESENT_SCENE=0
                          ICO_RD_PRESENT_FOLD=1 ICO_RD_CRACK_END=${mode} ${env} "${TOOL}"
                          "${dump}" "${png}" --stats --repeat 3 ${ARGN}
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  set(rc_${var} "${rc}" PARENT_SCOPE)
  set(out_${var} "${out}${err}" PARENT_SCOPE)
  set(err_${var} "${err}" PARENT_SCOPE)
endfunction()

foreach(arm pass sabotage)
  set(word "")
  if(arm STREQUAL "sabotage")
    set(word sabotage)
  endif()
  execute_process(COMMAND "${PY}" -I "${MEASURE}" --selftest ${word} RESULT_VARIABLE rcS
                  OUTPUT_VARIABLE outS)
  if((arm STREQUAL "pass" AND NOT rcS EQUAL 0) OR (arm STREQUAL "sabotage" AND rcS EQUAL 0))
    message(FATAL_ERROR "crack_end_ab.py's self-test (${arm}) exit ${rcS}: ${outS}")
  endif()
endforeach()

if(SABOTAGE)
  list(GET dumps 0 dump)
  runOne(today "${dump}" "${OUT}/s-today.png" 0 "${env_phone}" ${args_phone})
  if(rc_today EQUAL 77)
    message(STATUS "SKIP: no device: ${err_today}")
    return()
  endif()
  runOne(sab "${dump}" "${OUT}/s-sab.png" sabotage "${env_phone}" ${args_phone})
  if(NOT rc_today EQUAL 0 OR NOT rc_sab EQUAL 0)
    message(FATAL_ERROR "${dump}: exit ${rc_today} (today) and ${rc_sab} (sabotage):\n${err_today}\n${err_sab}")
  endif()
  if(NOT out_sab MATCHES "crack fill at the end: off for this session: the self-test refused")
    message(SEND_ERROR "${dump}: the sabotaged self-test did not refuse:\n${out_sab}")
    math(EXPR failures "${failures} + 1")
  endif()
  if(NOT out_sab MATCHES "${endRe}")
    message(SEND_ERROR "${dump}: no crack end stats line")
    math(EXPR failures "${failures} + 1")
  elseif(NOT CMAKE_MATCH_3 STREQUAL "did not")
    message(SEND_ERROR "${dump}: the sabotaged fill at the end taken")
    math(EXPR failures "${failures} + 1")
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/s-today.png"
                          "${OUT}/s-sab.png" RESULT_VARIABLE rcC)
  if(NOT rcC EQUAL 0)
    message(SEND_ERROR "${dump}: the sabotaged run's picture is not today's")
    math(EXPR failures "${failures} + 1")
  endif()
  math(EXPR failures "${failures} + ${RDFX_FAILURES}")
  if(failures GREATER 0)
    message(FATAL_ERROR "rd_crack_end_sabotage: ${failures} failures")
  endif()
  message(STATUS "rd_crack_end_sabotage: the self-test refused, today's picture kept")
  return()
endif()

set(taken 0)
set(passed 0)
set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  foreach(s IN LISTS settings)
    set(tag "${index}-${s}")
    runOne(today "${dump}" "${OUT}/${tag}-today.png" 0 "${env_${s}}" ${args_${s}})
    if(rc_today EQUAL 77)
      message(STATUS "SKIP: no device: ${err_today}")
      return()
    endif()
    if(NOT rc_today EQUAL 0 AND "${err_today}" MATCHES "cannot show")
      message(STATUS "${dump} ${s}: skipped (drawn narrower than the setting's aspect)")
      continue()
    endif()
    runOne(end "${dump}" "${OUT}/${tag}-end.png" 1 "${env_${s}}" ${args_${s}})
    runOne(none "${dump}" "${OUT}/${tag}-none.png" 0 "${env_${s}}" ${args_${s}} --no-crack-fill)
    if(NOT rc_today EQUAL 0 OR NOT rc_end EQUAL 0 OR NOT rc_none EQUAL 0)
      message(SEND_ERROR "${dump} ${s}: exit ${rc_today} (today), ${rc_end} (end), ${rc_none} (no fill):\n${err_end}")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    if(out_end MATCHES "crack fill at the end: self-test passed")
      math(EXPR passed "${passed} + 1")
    endif()
    if(NOT out_end MATCHES "${endRe}")
      message(SEND_ERROR "${dump} ${s}: no crack end stats line:\n${out_end}")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    set(took "${CMAKE_MATCH_3}")
    string(REGEX MATCH "${trafficRe}" t "${out_today}")
    set(passesToday "${CMAKE_MATCH_3}")
    string(REGEX MATCH "${trafficRe}" t "${out_end}")
    set(passesEnd "${CMAKE_MATCH_3}")
    execute_process(COMMAND "${PY}" -I "${MEASURE}" "${OUT}/${tag}-today.png"
                            "${OUT}/${tag}-end.png" "${OUT}/${tag}-none.png"
                    RESULT_VARIABLE rcM OUTPUT_VARIABLE outM)
    string(STRIP "${outM}" outM)
    message(STATUS "${dump} ${s}: the end fill ${took}; passes ${passesToday} -> ${passesEnd}; ${outM}")
    if(NOT rcM EQUAL 0 OR NOT outM MATCHES "${measureRe}")
      message(SEND_ERROR "${dump} ${s}: the measure failed (${rcM}): ${outM}")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    if(NOT CMAKE_MATCH_2 EQUAL 0)
      message(SEND_ERROR "${dump} ${s}: the fill at the end left ${CMAKE_MATCH_2} of today's ${CMAKE_MATCH_1} filled pixels unfilled")
      math(EXPR failures "${failures} + 1")
    endif()
    if(took STREQUAL "took it")
      math(EXPR taken "${taken} + 1")
      # one fewer where today's fill has a pass of its own; as many where it
      # is the first draw of another pass (the aura's paste, list 11's)
      if(passesEnd GREATER passesToday)
        message(SEND_ERROR "${dump} ${s}: the fill at the end taken but more passes (${passesToday} -> ${passesEnd})")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
  endforeach()
endforeach()
if(taken EQUAL 0 OR passed EQUAL 0)
  message(SEND_ERROR "no fixture took the fill at the end (${taken}) or its self-test never passed (${passed}): the path never ran")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_crack_end_ab: ${failures} failures")
endif()
message(STATUS "rd_crack_end_ab: ${ndumps} fixtures, ${taken} runs with the fill at the end taken")
