# rd_tween_ab.cmake: the pictures between ticks made cheaper (port/render/rd_tween.h) against the
# frame replayed, on committed fixtures (lists/tween.txt: still, prev and move roles), two
# presents a tick at the replay tool's ARGS, every present rendered (ICO_RD_STILL_REPRESENT=0),
# SCENE read back after each (--target SCENE: the tool writes OUT-p0.png and OUT-p1.png).
#   hold_still     the frame as its own tick before: with ICO_RD_TWEEN_SHADOW=hold the self-test
#                  passes, present 1 holds the tick's shadow levels (its line), and both presents'
#                  SCENE are the bytes of the run without the switch
#   hold_moving    the tick before then the frame (the camera moves): hold refuses present 1 for
#                  the camera (its line, no hold); hold-any holds it (its line) and its SCENE
#                  differs from the refused one's (the shadows the first picture's), present 0's
#                  the same bytes
#   hold_sabotage  hold-sabotage on the still case: the self-test fails (the held levels taken as
#                  empty boxes), the hold refuses itself for the run, present 1 says so
#   warp_still     ICO_RD_TWEEN_WARP=stub on the still case: present 0 takes the copy, present 1
#                  is drawn by the warp (their lines); the camera did not move, so the warp reads
#                  the copy where each pixel is: both presents' SCENE the bytes of the run
#                  without the switch
# The path ran: the lines above.  77-style SKIP: no usable Vulkan device or mode.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<dir>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<list> -DOUT=<dir> -DARGS=<a|b|...>
# -DMODE=<hold_still|hold_moving|hold_sabotage|warp_still>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
rd_fixture_list("${LIST}" fixtures)
foreach(_r STILL PREV MOVE)
  set(${_r} "")
endforeach()
foreach(fx IN LISTS fixtures)
  string(REPLACE " " ";" _words "${RDFX_FIELDS_${fx}}")
  set(_path "")
  foreach(_w IN LISTS _words)
    string(TOUPPER "${_w}" _R)
    if(_R MATCHES "^(STILL|PREV|MOVE)$")
      if(_path STREQUAL "")
        rd_fixture_expand(${fx} "${OUT}/fixtures" _path)
      endif()
      set(${_R} "${_path}")
    endif()
  endforeach()
endforeach()
foreach(_r STILL PREV MOVE)
  if("${${_r}}" STREQUAL "")
    message(FATAL_ERROR "${LIST}: no fixture for ${_r}")
  endif()
endforeach()
string(REPLACE "|" ";" ARGS "${ARGS}")

# one run: _case still or moving, _tag the output's name, the rest the environment
function(tween_run _case _tag)
  set(_env ICO_RD_STILL_REPRESENT=0 ${ARGN})
  if(_case STREQUAL "still")
    set(_dump "${STILL}")
    set(_in --interp 0.9 "${STILL}" --interp-any)
  else()
    set(_dump "${MOVE}")
    set(_in --interp 1.0 "${PREV}")
  endif()
  file(MAKE_DIRECTORY "${OUT}/${MODE}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${_env} "${TOOL}" "${_dump}"
                          "${OUT}/${MODE}/${_tag}.png" ${_in} --presents 2 ${ARGS} --target SCENE
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(rc EQUAL 77 OR out MATCHES "SKIP:")
    message(STATUS "SKIP: no usable Vulkan device or mode")
    set(TW_SKIP 1 PARENT_SCOPE)
    return()
  endif()
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${TOOL} (${MODE} ${_tag}) exited ${rc}:\n${out}\n${err}")
  endif()
  string(REPLACE ";" "," flat "${out}${err}")
  set(TW_OUT "${flat}" PARENT_SCOPE)
endfunction()

function(want _text _re _what)
  if(NOT _text MATCHES "${_re}")
    message(FATAL_ERROR "${MODE}: ${_what}: no line matching \"${_re}\":\n${_text}")
  endif()
endfunction()

function(wantNot _text _re _what)
  if(_text MATCHES "${_re}")
    message(FATAL_ERROR "${MODE}: ${_what}: a line matching \"${_re}\":\n${_text}")
  endif()
endfunction()

function(same _a _b _what)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${MODE}/${_a}"
                          "${OUT}/${MODE}/${_b}" RESULT_VARIABLE d)
  if(NOT d EQUAL 0)
    message(FATAL_ERROR "${MODE}: ${_what}: ${_a} and ${_b} differ")
  endif()
endfunction()

function(differ _a _b _what)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${MODE}/${_a}"
                          "${OUT}/${MODE}/${_b}" RESULT_VARIABLE d)
  if(d EQUAL 0)
    message(FATAL_ERROR "${MODE}: ${_what}: ${_a} and ${_b} are the same bytes")
  endif()
endfunction()

set(_held "tween hold: frame [0-9]+'s picture between ticks drew the shadow levels of the tick's first picture")
set(_passed "tween hold: self-test passed: the held picture the same bytes")
set(TW_SKIP 0)
if(MODE STREQUAL "hold_still")
  tween_run(still off)
  set(_off "${TW_OUT}")
  tween_run(still hold ICO_RD_TWEEN_SHADOW=hold)
  if(TW_SKIP)
    return()
  endif()
  want("${TW_OUT}" "${_passed}" "the self-test")
  want("${TW_OUT}" "${_held}" "present 1 held")
  wantNot("${_off}" "tween hold:" "the run without the switch")
  same(off-p0.png hold-p0.png "present 0 (the tick's first picture)")
  same(off-p1.png hold-p1.png "present 1 (the held levels against the window drawn)")
  message(STATUS "hold_still: both presents' SCENE byte-identical held and drawn")
elseif(MODE STREQUAL "hold_moving")
  tween_run(moving hold ICO_RD_TWEEN_SHADOW=hold)
  set(_hold "${TW_OUT}")
  tween_run(moving any ICO_RD_TWEEN_SHADOW=hold-any)
  if(TW_SKIP)
    return()
  endif()
  want("${_hold}" "drew its shadow window: the camera moved since the tick's first picture"
       "hold refused for the camera")
  wantNot("${_hold}" "${_held}" "hold under a moving camera")
  want("${TW_OUT}" "${_held}" "hold-any held")
  same(hold-p0.png any-p0.png "present 0 (the tick's first picture)")
  differ(hold-p1.png any-p1.png "present 1 (the first picture's shadows under the moved camera)")
  message(STATUS "hold_moving: refused for the camera; hold-any held and differs at present 1")
elseif(MODE STREQUAL "hold_sabotage")
  tween_run(still sab ICO_RD_TWEEN_SHADOW=hold-sabotage)
  if(TW_SKIP)
    return()
  endif()
  want("${TW_OUT}" "tween hold: self-test failed: the held picture differs at [0-9]+ of [0-9]+ texels"
       "the self-test failed")
  want("${TW_OUT}" "the hold refused for the run" "the verdict")
  want("${TW_OUT}" "drew its shadow window: its self-test did not pass" "present 1 refused")
  wantNot("${TW_OUT}" "${_held}" "a held picture")
  message(STATUS "hold_sabotage: the self-test failed, the hold refused itself")
elseif(MODE STREQUAL "warp_still")
  tween_run(still off)
  tween_run(still warp ICO_RD_TWEEN_WARP=stub)
  if(TW_SKIP)
    return()
  endif()
  want("${TW_OUT}" "tween warp: frame [0-9]+'s first picture: SCENE's colour and depth copied"
       "present 0 took the copy")
  want("${TW_OUT}" "tween warp: frame [0-9]+'s picture between ticks: lists 0-10 not replayed"
       "present 1 drawn by the warp")
  same(off-p0.png warp-p0.png "present 0 (the copy taken)")
  same(off-p1.png warp-p1.png "present 1 (the warp of a still camera)")
  message(STATUS "warp_still: both presents' SCENE byte-identical warped and replayed")
else()
  message(FATAL_ERROR "rd_tween_ab: MODE ${MODE}?")
endif()
