# rd_plain_cost: the plain draw's CPU cost on one thread with no device at work
# (port/render/rd_plain_draw.h rd_plain_cost_file).  For each fixture of
# LIST (test/fixtures/lists/plain_cost.txt) one replay under the Arm fakes at
# 21:9 with the plain draw on (ICO_RD_PLAIN_DRAW=1, ICO_RD_PLAIN_WORKERS=0)
# captures its first replay's prelit commands (ICO_RD_PLAIN_CAPTURE: each
# command's words, stream, marks, index range and draws); then
# rd_plain_cost_test runs the workers' job over every capture REPEATS times
# on one thread, lavapipe idle, and prints the cost a picture, a vertex, a
# kept triangle and a vertex by stage; its quickest repeat over CEILING ns a vertex fails.
# No device for the capture (77): SKIP.
# -DTOOL=<rd_replay_tool> -DCOST=<rd_plain_cost_test> -DFIXTURE_TOOL=<rd_fixture_tool>
# -DFIXTURES=<dir> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<list>
# -DOUT=<a folder the test may write> -DCEILING=<ns> -DREPEATS=<n>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
rd_fixture_list("${LIST}" names)
set(env ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_RD_VU_RECORD=compute
        ICO_RD_VOLUME_FS=1 ICO_RD_PLAIN_DRAW=1 ICO_RD_PLAIN_WORKERS=0)
set(args "")
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  set(cap "${OUT}/${name}.plcap")
  file(REMOVE "${cap}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} "ICO_RD_PLAIN_CAPTURE=${cap}"
                          "${TOOL}" "${dump}" "${OUT}/${name}.png" --aspect 21:9 --stats
                  RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE e)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device for the capture: ${e}")
    return()
  endif()
  if(NOT rc EQUAL 0 OR NOT EXISTS "${cap}")
    message(FATAL_ERROR "rd_plain_cost: ${name}: the capture run exited ${rc}:\n${e}")
  endif()
  list(APPEND args "${name}=${cap}")
endforeach()
execute_process(COMMAND "${COST}" "${CEILING}" "${REPEATS}" ${args}
                RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE e)
message(STATUS "${o}${e}")
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "rd_plain_cost: failed (exit ${rc})")
endif()
