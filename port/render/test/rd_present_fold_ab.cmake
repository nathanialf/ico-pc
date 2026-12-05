# rd_present_fold_ab and rd_present_fold_sabotage: the present fold
# (port/render/rd_present_fold.c; docs/port/RENDER_POST.md "The present
# fold") against the reduction drawn into DISPLAY.  For the fixtures the runs
# below name, from the list (port/render/test/fixtures/lists/present_scene.txt,
# the present from SCENE's: a named fixture that is absent or does not expand
# to its pinned SHA-256 FAILS), rd_replay_tool --stats --repeat 3 (the first replay
# asks the fold's self-test, the second runs it at its start, inside its own
# record, and takes the fold; the third's record holds the frame alone) with
# ICO_RD_PRESENT_SCENE=0 and ICO_RD_PRESENT_FOLD=0, then =1, at the settings
# below, each the window's Resolution (no --resolution: the scene is the
# presentation box's own pixels, so the present is one DISPLAY texel a pixel
# and the nearest window holds; a fixed --resolution keeps the frame's
# cropped columns in DISPLAY and the fold is never taken):
#   phone   the PowerVR phone's Resolution Auto on lavapipe (2364x1080, full
#           height, Full pixel, ICO_VK_FAKE_LIMITS=moltenvk,
#           ICO_RD_VU_PREPASS=0);
#   desk    a 16:9 desktop window (1920x1080, full height, Full pixel);
#   wide    a 2560x1080 window (full height, Full pixel), where a 32:9 frame
#           at its exact width is a 2560x480 box: the open border's strips.
# The runs (the time budget, 120 s on lavapipe): fx-shadow-wide at phone and
# desk (21:9, the frame cropped), fx-maingate at wide (32:9, the strips).
# The presented picture byte for byte (the fold is exact); where the on run's
# stats say "present fold on (self-test passed): 1 of 1 presents" (the path
# ran) its passes (--pass-times: the last replay's passes by name, target,
# list and draws) the off run's less the one pass "reduction DISPLAY" and
# nothing else, its traffic line's passes fewer and its colour stored less
# (DISPLAY's pass not begun, its store gone; the RHI's count, which holds the
# reduction's own begun passes, may fall by more than one).  The off runs must say "present
# fold off".  Some fixture must take the fold, and some fixture must take it
# with the strips (its log's "present fold: self-test passed (... strips on").
# Where the fold is taken the reduction is one texel a pixel, so the on run's
# log must say "reduction: one texel a pixel: read by nearest" (the replay's
# sampler, rd_present_scene.c rd__reduce_nearest_begin) and the self-test's
# pass line "the reduction's sprite read by nearest" (its way A asked the same
# test).
# SABOTAGE=1 (rd_present_fold_sabotage): the first fixture at the phone's
# setting and the main gate at wide with ICO_RD_PRESENT_FOLD=sabotage, the self-test's
# fold arm one SCENE texel off: the log must say "present fold: off for this
# session: the self-test refused", the stats "0 of", and the picture must be
# the off run's byte for byte; the refusal must name way A's DISPLAY exact
# ("DISPLAY is g of SCENE at every middle texel": the self-test's read of
# DISPLAY ran, and the reduction's modulate on the device equals the CPU's
# min((t c) >> 7, 255) at every middle texel).  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the
# fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<a
# fixture list> -DOUT=<a folder the test may write> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(dumps "")
set(failures 0)
rd_fixture_list("${LIST}" names)
# the runs: a fixture and a setting (the settings below)
set(cases "fx-shadow-wide phone" "fx-shadow-wide desk" "fx-maingate wide")
foreach(name IN LISTS names)
  string(FIND "${cases}" "${name} " used)
  if(used LESS 0)
    continue()
  endif()
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  list(APPEND dumps "${d}")
  set(name_${d} "${name}")
endforeach()
list(LENGTH dumps ndumps)
file(MAKE_DIRECTORY "${OUT}/tmp")

set(env_phone ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_VU_PREPASS=0)
set(args_phone --enhanced --full-height --full-pixel --present 2364x1080)
set(env_desk "")
set(args_desk --enhanced --full-height --full-pixel --present 1920x1080)
set(env_wide "")
set(args_wide --enhanced --full-height --full-pixel --present 2560x1080)
set(foldRe "stats: present fold (on|off|sabotage) \\(self-test (passed|refused|not run)\\): ([0-9]+) of ([0-9]+) presents")
set(trafficRe "stats: traffic: colour ([0-9.]+) MB loaded ([0-9.]+) MB stored[^\n]* ([0-9]+) passes")
set(passedRe "present fold: self-test passed \\([^\n]*strips (on|off)")
set(refusedRe "present fold: off for this session: the self-test refused")
set(exactRe "${refusedRe}[^\n]*; DISPLAY is g of SCENE at every middle texel")

# one run: the tool's exit, its output in out_<var>, its picture in png
function(runOne var dump png fold env)
  file(REMOVE "${png}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env "TMPDIR=${OUT}/tmp" ICO_RD_PRESENT_SCENE=0
                          ICO_RD_PRESENT_FOLD=${fold} ${env} "${TOOL}" "${dump}" "${png}" --stats
                          --pass-times --repeat 3 ${ARGN}
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  set(rc_${var} "${rc}" PARENT_SCOPE)
  set(out_${var} "${out}${err}" PARENT_SCOPE)
  set(err_${var} "${err}" PARENT_SCOPE)
endfunction()

# the two pictures byte for byte
function(samePicture tag a b)
  set(bad 0)
  if(NOT EXISTS "${a}" OR NOT EXISTS "${b}")
    message(SEND_ERROR "${tag}: a picture not written (${a}, ${b})")
    set(bad 1)
  else()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${a}" "${b}" RESULT_VARIABLE rcC)
    if(NOT rcC EQUAL 0)
      message(SEND_ERROR "${tag}: the presented picture differs (byte for byte expected)")
      set(bad 1)
    endif()
  endif()
  set(bad_${tag} "${bad}" PARENT_SCOPE)
endfunction()

if(SABOTAGE)
  list(GET dumps 0 first)
  set(sab "${first}")
  set(sabSet_${first} phone)
  foreach(dump IN LISTS dumps)
    if(name_${dump} STREQUAL "fx-maingate")
      list(APPEND sab "${dump}")
      set(sabSet_${dump} wide)
    endif()
  endforeach()
  set(refused 0)
  set(index 0)
  foreach(dump IN LISTS sab)
    math(EXPR index "${index} + 1")
    set(s "${sabSet_${dump}}")
    runOne(off "${dump}" "${OUT}/s${index}-off.png" 0 "${env_${s}}" ${args_${s}})
    if(rc_off EQUAL 77)
      message(STATUS "SKIP: no device: ${err_off}")
      return()
    endif()
    runOne(sab "${dump}" "${OUT}/s${index}-sab.png" sabotage "${env_${s}}" ${args_${s}})
    if(NOT rc_off EQUAL 0 OR NOT rc_sab EQUAL 0)
      message(SEND_ERROR "${dump}: exit ${rc_off} (off) and ${rc_sab} (sabotage):\n${err_off}\n${err_sab}")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    if(NOT out_sab MATCHES "${foldRe}")
      message(SEND_ERROR "${dump}: no present fold stats line:\n${out_sab}")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    set(mode "${CMAKE_MATCH_1}")
    set(state "${CMAKE_MATCH_2}")
    set(n "${CMAKE_MATCH_3}")
    message(STATUS "${dump} sabotage: self-test ${state}, ${n} presents taken")
    if(NOT mode STREQUAL "sabotage" OR NOT n EQUAL 0)
      message(SEND_ERROR "${dump}: the sabotaged fold taken ${n} times (mode ${mode})")
      math(EXPR failures "${failures} + 1")
    endif()
    if(state STREQUAL "refused" AND out_sab MATCHES "${refusedRe}")
      math(EXPR refused "${refused} + 1")
      if(NOT out_sab MATCHES "${exactRe}")
        string(REGEX MATCH "${refusedRe}[^\n]*" line "${out_sab}")
        message(SEND_ERROR "${dump}: the refusal does not name DISPLAY exact: ${line}")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(NOT state STREQUAL "not run")
      message(SEND_ERROR "${dump}: the sabotaged self-test not refused (${state})")
      math(EXPR failures "${failures} + 1")
    endif()
    samePicture("s${index}" "${OUT}/s${index}-off.png" "${OUT}/s${index}-sab.png")
    math(EXPR failures "${failures} + ${bad_s${index}}")
  endforeach()
  if(refused EQUAL 0)
    message(SEND_ERROR "the sabotaged self-test never ran and refused (the path never reached)")
    math(EXPR failures "${failures} + 1")
  endif()
  math(EXPR failures "${failures} + ${RDFX_FAILURES}")
  if(failures GREATER 0)
    message(FATAL_ERROR "rd_present_fold_sabotage: ${failures} failures")
  endif()
  message(STATUS "rd_present_fold_sabotage: ${refused} self-tests refused")
  return()
endif()

set(taken 0)
set(stripsTaken 0)
set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  set(settings "")
  foreach(c IN LISTS cases)
    string(REPLACE " " ";" c "${c}")
    list(GET c 0 cName)
    list(GET c 1 cSet)
    if(cName STREQUAL name_${dump})
      list(APPEND settings ${cSet})
    endif()
  endforeach()
  foreach(s IN LISTS settings)
    set(tag "${index}-${s}")
    runOne(off "${dump}" "${OUT}/${tag}-off.png" 0 "${env_${s}}" ${args_${s}})
    if(rc_off EQUAL 77)
      message(STATUS "SKIP: no device: ${err_off}")
      return()
    endif()
    if(NOT rc_off EQUAL 0 AND "${err_off}" MATCHES "cannot show")
      message(STATUS "${dump} ${s}: skipped (drawn narrower than the setting's aspect)")
      continue()
    endif()
    runOne(on "${dump}" "${OUT}/${tag}-on.png" 1 "${env_${s}}" ${args_${s}})
    if(NOT rc_off EQUAL 0 OR NOT rc_on EQUAL 0)
      message(SEND_ERROR "${dump} ${s}: exit ${rc_off} (off) and ${rc_on} (on):\n${err_off}\n${err_on}")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    if(NOT out_off MATCHES "stats: present fold off \\(self-test not run\\): 0 of")
      message(SEND_ERROR "${dump} ${s}: the off run is not off")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT out_on MATCHES "${foldRe}")
      message(SEND_ERROR "${dump} ${s}: no present fold stats line:\n${out_on}")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    set(state "${CMAKE_MATCH_2}")
    set(n "${CMAKE_MATCH_3}")
    set(m "${CMAKE_MATCH_4}")
    if(state STREQUAL "refused")
      message(SEND_ERROR "${dump} ${s}: the fold's self-test refused:\n${out_on}")
      math(EXPR failures "${failures} + 1")
    endif()
    string(REGEX MATCH "${trafficRe}" t "${out_off}")
    set(storedOff "${CMAKE_MATCH_2}")
    set(passesOff "${CMAKE_MATCH_3}")
    string(REGEX MATCH "${trafficRe}" t "${out_on}")
    set(storedOn "${CMAKE_MATCH_2}")
    set(passesOn "${CMAKE_MATCH_3}")
    set(strips "")
    if(out_on MATCHES "${passedRe}")
      set(strips "${CMAKE_MATCH_1}")
    endif()
    message(STATUS "${dump} ${s}: fold ${n} of ${m} (self-test ${state}, strips ${strips}); passes ${passesOff} -> ${passesOn}, colour stored ${storedOff} -> ${storedOn} MB")
    if(n GREATER 0)
      math(EXPR taken "${taken} + 1")
      if(strips STREQUAL "on")
        math(EXPR stripsTaken "${stripsTaken} + 1")
      endif()
      if(NOT out_on MATCHES "reduction: one texel a pixel: read by nearest" OR
         NOT out_on MATCHES "present fold: self-test passed [^\n]*the reduction's sprite read by nearest")
        message(SEND_ERROR "${dump} ${s}: the fold taken but the reduction not read by nearest (the replay's line or the self-test's way A):\n${out_on}")
        math(EXPR failures "${failures} + 1")
      endif()
      if(NOT passesOn LESS passesOff OR NOT storedOn LESS storedOff)
        message(SEND_ERROR "${dump} ${s}: the fold taken but not fewer passes and less stored (${passesOff} -> ${passesOn} passes, ${storedOff} -> ${storedOn} MB)")
        math(EXPR failures "${failures} + 1")
      endif()
      # the pass lists: the on run's is the off run's less the reduction's pass on DISPLAY
      set(passRe "pass [0-9]+: [^,\n]*, list -?[0-9]+, [0-9]+ draws")
      string(REGEX MATCHALL "${passRe}" listOff "${out_off}")
      string(REGEX MATCHALL "${passRe}" listOn "${out_on}")
      list(TRANSFORM listOff REPLACE "^pass [0-9]+: " "")
      list(TRANSFORM listOn REPLACE "^pass [0-9]+: " "")
      set(gone "")
      set(rest "")
      set(dropped FALSE)
      foreach(e IN LISTS listOff)
        if(NOT dropped AND e MATCHES "^reduction DISPLAY ")
          set(dropped TRUE)
          set(gone "${e}")
        else()
          list(APPEND rest "${e}")
        endif()
      endforeach()
      if(NOT dropped OR NOT "${rest}" STREQUAL "${listOn}")
        message(SEND_ERROR "${dump} ${s}: the fold taken but its passes are not the off run's less the reduction's on DISPLAY (removed: ${gone}):\noff: ${listOff}\non: ${listOn}")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    samePicture("${tag}" "${OUT}/${tag}-off.png" "${OUT}/${tag}-on.png")
    math(EXPR failures "${failures} + ${bad_${tag}}")
  endforeach()
endforeach()
if(taken EQUAL 0)
  message(SEND_ERROR "no fixture took the present fold at any setting (the path never ran)")
  math(EXPR failures "${failures} + 1")
endif()
if(stripsTaken EQUAL 0)
  message(SEND_ERROR "no fixture took the present fold with the open border's strips")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_present_fold_ab: ${failures} failures")
endif()
message(STATUS "rd_present_fold_ab: ${ndumps} fixtures, ${taken} runs with the fold taken (${stripsTaken} with the strips)")
