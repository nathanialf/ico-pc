# rd_why_ab: the why's steps 1 and 2 (port/render/rd_bench_why.h) over
# planted faults (port/render/rd_why_fake.h, the tests' ICO_RD_WHY_FAKE) on
# lavapipe, through rd_replay_tool --bench 1 --bench-candidates DIR (the
# phone's candidates and the picture check, rd_bench_pic_ab's run, with the
# planted fault as one more exact candidate).  The target is a static VU
# mesh drawn once, on the picture, that the draws after it cover least
# (rd_bench.c whyFakeTarget; on fx-phone-4657 by hand: list 2's last mesh at
# its model's place, 201 of 256 samples of its box uncovered), named once by
# the renderer ("why fake: <mode>: the target mesh <name>").  For each fault
# the planted candidate's picture
# must differ, and its why must name:
#   upload   the pass and draw of the target mesh ("where (A baseline, B ...;
#            each drawn one at a time with the GPU drained): pass K of N ...
#            differs first, its draw D of M first: the model <name>"), and
#            the input: "the input that differs: the mesh <name>'s range,
#            written by its upload"
#   state    the same pass and draw, its pipeline differing ("its pipeline:
#            differs" and "the inputs read are equal and its pipeline
#            differs")
#   overlap  the same pass and draw found back to back ("each posted right
#            behind a picture of its own still on the GPU"), the input as
#            upload's, and the condition ("it differs only when posted right
#            behind a picture still on the GPU")
# The dump: the first of the fixtures LIST names at the PowerVR phone's
# setting (a listed fixture that is absent or does not expand to its pinned
# SHA-256 FAILS).  No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool>
# -DFIXTURES=<the fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake>
# -DLIST=<a fixture list> -DOUT=<a folder the test may write>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" fxNames)
list(LENGTH fxNames nfx)
if(nfx EQUAL 0)
  message(FATAL_ERROR "no fixture in ${LIST}")
endif()
list(GET fxNames 0 fx)
rd_fixture_expand(${fx} "${OUT}/fixtures" dump)

set(planted "a planted fault (the tests' ICO_RD_WHY_FAKE)")
set(head "bench: frame 1 | ${planted} | ")
set(first TRUE)
foreach(mode upload state overlap)
  set(pics "${OUT}/pics-${mode}")
  file(MAKE_DIRECTORY "${pics}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_RD_WHY_FAKE=${mode}
                          ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_CLEAR_SKIP=1
                          "${TOOL}" "${dump}" "${OUT}/d-${mode}.png" --enhanced
                          --resolution 2364x1080 --full-height --full-pixel --present 2364x1080
                          --bench 1 --bench-candidates "${pics}"
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(first AND rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  set(first FALSE)
  set(log "${OUT}/d-${mode}.txt")
  file(WRITE "${log}" "${out}\n--- stderr ---\n${err}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${mode}: the bench's run exited ${rc} (${log})")
  endif()
  if(NOT "${out}\n${err}" MATCHES "why fake: ${mode}: the target mesh ([^ ]+) \\(id")
    message(FATAL_ERROR "${mode}: no target mesh named (${log})")
  endif()
  set(mesh "${CMAKE_MATCH_1}")
  string(REPLACE ";" "," flat "${out}")
  string(REPLACE "\n" ";" lines "${flat}")
  set(verdict "")
  set(where "")
  set(inputs "")
  foreach(l IN LISTS lines)
    string(FIND "${l}" "${head}candidate: " atV)
    string(FIND "${l}" "${head}where" atW)
    string(FIND "${l}" "${head}inputs of that draw" atI)
    if(atV EQUAL 0)
      set(verdict "${l}")
    elseif(atW EQUAL 0)
      set(where "${l}")
    elseif(atI EQUAL 0)
      set(inputs "${l}")
    endif()
  endforeach()
  if(NOT verdict MATCHES "\\| pictures compared ([0-9]+), differing ([0-9]+)")
    message(FATAL_ERROR "${mode}: no picture check line for the planted fault (${log})")
  endif()
  if(CMAKE_MATCH_2 LESS 1)
    message(FATAL_ERROR "${mode}: the planted fault's picture never differed: ${verdict}")
  endif()
  if(mode STREQUAL "overlap")
    set(how "each posted right behind a picture of its own still on the GPU")
  else()
    set(how "each drawn one at a time with the GPU drained")
  endif()
  string(FIND "${where}" "${how}): pass " atHow) # (";" read as "," in the list)
  string(FIND "${where}" "first: the model ${mesh} (" atMesh)
  if(atHow LESS 0 OR atMesh LESS 0 OR NOT where MATCHES "differs first, its draw [0-9]+ of [0-9]+ first: ")
    message(FATAL_ERROR "${mode}: the where line does not name the pass and draw of the model "
                        "${mesh} found ${how}: '${where}' (${log})")
  endif()
  if(mode STREQUAL "state")
    string(FIND "${inputs}" "its pipeline: differs" atKey)
    string(FIND "${inputs}" "the inputs read are equal and its pipeline differs" atVerdict)
  else()
    string(FIND "${inputs}" "the mesh ${mesh}'s range: uploaded in the replay" atKey)
    string(FIND "${inputs}" "the input that differs: the mesh ${mesh}'s range, written by its upload" atVerdict)
  endif()
  if(atKey LESS 0 OR atVerdict LESS 0)
    message(FATAL_ERROR "${mode}: the inputs line does not name the ${mode} fault: '${inputs}' "
                        "(${log})")
  endif()
  if(mode STREQUAL "overlap")
    string(FIND "${inputs}" "the condition: it differs only when posted right behind a picture still on the GPU" atCond)
    if(atCond LESS 0)
      message(FATAL_ERROR "overlap: the condition is not named: '${inputs}' (${log})")
    endif()
  endif()
  message(STATUS "${mode}: ${where}")
  message(STATUS "${mode}: ${inputs}")
endforeach()
