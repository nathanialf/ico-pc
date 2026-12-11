# rd_blind_ab.cmake: the blind test's rows (port/render/rd_blind.h) on committed fixtures
# (lists/tween.txt: still, prev and move roles), two presents a tick at the replay tool's ARGS,
# every present rendered (ICO_RD_STILL_REPRESENT=0), SCENE read back after each (--target SCENE:
# OUT-p0.png, OUT-p1.png).  The row's arms come from the tool's test words
# ICO_RD_BLIND_TEST=ROW:ARMS, one letter a present, set just before that present's replay (as the
# window's thread sets them between pictures); the renderer takes them at the tick's first present
# only.  "BA": arm B asked at present 0 (the tick's first), arm A asked at present 1 (between
# ticks): present 1 must still be arm B's.
#   tweenholdany  moving case (the camera moves): BA draws both presents as
#                 ICO_RD_TWEEN_SHADOW=hold-any does, byte for byte (present 1 held, its line
#                 naming the blind test's arm B; rd_tween_hold_moving shows that picture differs
#                 from the window drawn)
#   tweenhold     plain hold: BB on the moving case takes the hold's arm (its line) and refuses
#                 present 1 for the camera (no hold): the plain hold, not hold-any
#   v124pic       moving case: BA draws both presents as ICO_RD_VOLUME_PAIRS=all with
#                 ICO_RD_TWEEN_SHADOW=hold-any, both units taken at the same present (one line)
# pairsall's picture is rd_blind_frames' (rd_blind_test.c): the fixtures' shadow volumes are
# generated with no shared side quad, so the form changes nothing on them.
# 77-style SKIP: no usable Vulkan device or mode.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<dir>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<list> -DOUT=<dir> -DARGS=<a|b|...>
# -DMODE=<tweenholdany|tweenhold|v124pic>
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
function(blind_run _case _tag)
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
    set(BL_SKIP 1 PARENT_SCOPE)
    return()
  endif()
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${TOOL} (${MODE} ${_tag}) exited ${rc}:\n${out}\n${err}")
  endif()
  string(REPLACE ";" "," flat "${out}${err}")
  set(BL_OUT "${flat}" PARENT_SCOPE)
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

set(_taken "blind: frame [0-9]+: the arms taken at this replay")
set(_waits "blind: frame [0-9]+'s picture between ticks: a flip asked since the tick's first picture waits for the next tick's first picture")
set(_pairsB "the shadow volumes' shared side quads every shared pair left out \\(arm B")
set(_anyB "the shadow levels between ticks the tick's levels held, the camera moving or not \\(arm B")
set(_held "tween hold: frame [0-9]+'s picture between ticks drew the shadow levels of the tick's first picture")
set(BL_SKIP 0)
if(MODE STREQUAL "tweenholdany")
  blind_run(moving env ICO_RD_TWEEN_SHADOW=hold-any)
  set(_env "${BL_OUT}")
  blind_run(moving blind ICO_RD_BLIND_TEST=tweenholdany:BA)
  if(BL_SKIP)
    return()
  endif()
  want("${_env}" "${_held}" "the switch held present 1")
  want("${BL_OUT}" "${_taken}[^\n]*${_anyB}" "arm B taken at present 0")
  want("${BL_OUT}" "${_held}[^\n]*the blind test's arm B, as ICO_RD_TWEEN_SHADOW=hold-any"
       "present 1 held by the row")
  want("${BL_OUT}" "${_waits}" "arm A asked at present 1 left for the next tick")
  same(env-p0.png blind-p0.png "present 0 (the tick's first picture)")
  same(env-p1.png blind-p1.png "present 1 (held under the moved camera, row against switch)")
  message(STATUS "tweenholdany: arm B the bytes of ICO_RD_TWEEN_SHADOW=hold-any, held under the "
                 "moved camera; the flip between ticks left for the next tick")
elseif(MODE STREQUAL "tweenhold")
  blind_run(moving moving ICO_RD_BLIND_TEST=tweenhold:BB)
  if(BL_SKIP)
    return()
  endif()
  want("${BL_OUT}" "${_taken}[^\n]*the camera still \\(arm B, as ICO_RD_TWEEN_SHADOW=hold\\)"
       "arm B taken at present 0")
  want("${BL_OUT}" "drew its shadow window: the camera moved since the tick's first picture"
       "the plain hold refused for the camera")
  wantNot("${BL_OUT}" "${_held}" "a hold under the moved camera")
  message(STATUS "tweenhold: arm B the plain hold (refused for the moved camera; the still "
                 "tick's hold: rd_tween_hold_still)")
elseif(MODE STREQUAL "v124pic")
  blind_run(moving env ICO_RD_VOLUME_PAIRS=all ICO_RD_TWEEN_SHADOW=hold-any)
  blind_run(moving blind ICO_RD_BLIND_TEST=v124pic:BA)
  if(BL_SKIP)
    return()
  endif()
  want("${BL_OUT}" "${_taken}[^\n]*${_pairsB}[^\n]*${_anyB}" "both arms B taken at one present")
  want("${BL_OUT}" "${_held}" "present 1 held")
  want("${BL_OUT}" "${_waits}" "arm A asked at present 1 left for the next tick")
  same(env-p0.png blind-p0.png "present 0 (both units against both switches)")
  same(env-p1.png blind-p1.png "present 1 (both units against both switches)")
  message(STATUS "v124pic: arm B the bytes of ICO_RD_VOLUME_PAIRS=all with "
                 "ICO_RD_TWEEN_SHADOW=hold-any at both presents, taken together")
else()
  message(FATAL_ERROR "rd_blind_ab: MODE ${MODE}?")
endif()
