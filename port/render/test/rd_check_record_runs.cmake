# rd_check_record_runs: the start-up self-tests' record (rd_check_record.h) through five
# rd_replay_tool --game-selftests runs on one committed frame (-DFIXTURE, no art) at a 960x672
# window, the record file and the build's words given as the platform gives them
# (ICO_CHECKS_FILE, ICO_RATECARD_VERSION, ICO_RATECARD_SKIP), for its three units (the last step
# without SCENE's dead depth, the VU passes' early twins, the shadows over the volumes'
# rectangles):
#   first   no file: each test runs and passes ("on (self-test passed: "), each written;
#   again   the same key: each verdict taken ("passed on <date> under test-1, not rerun"), no
#           test run;
#   badend  the run before ended badly (ICO_RATECARD_SKIP): each recorded verdict not taken
#           ("not taken: the run before ended badly"), each test runs;
#   fail    the rectangles' verdict edited to failed, the early twins' word set
#           (ICO_RD_VU_EARLY=held): the rectangles off ("failed on <date> under test-1, not
#           rerun"), the last step's verdict taken, the twins' not taken for the word;
#   build   another build (test-2): each test runs again.
# About 96 s on lavapipe with the validation layer (measured: 1m36 for an earlier order of the
# same five runs): five runs of every start-up check, four of them with tests of the three (the
# other checks cannot be left out: the twins read the lean and premultiplied entries' verdicts,
# and the key holds the checks before each unit).
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures' folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DFIXTURE=<name> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
rd_fixture_expand(${FIXTURE} "${OUT}/fixtures" dump)
set(args --enhanced --resolution 960x672 --full-height --present 960x672 --game-selftests)
set(file "${OUT}/checks.txt")
file(REMOVE "${file}" "${file}.tmp")
set(units "tail depth" "vu early" "shadow rects")
set(clean --unset=ICO_RD_TAIL_DEPTH --unset=ICO_RD_L11_NODEPTH --unset=ICO_RD_VU_EARLY
          --unset=ICO_RD_SHADOW_RECTS --unset=ICO_RATECARD_SKIP --unset=ICO_LOSS_ROW
          --unset=ICO_RD_CHECKS_ONLY)

macro(check_run arm)
  set(dir "${OUT}/${arm}")
  file(MAKE_DIRECTORY "${dir}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${clean} "ICO_CHECKS_FILE=${file}" ${env}
                          "${TOOL}" "${dump}" "${dir}/picture.png" ${args}
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  file(WRITE "${dir}.txt" "${out}\n--- stderr ---\n${err}")
  string(REPLACE ";" "," flat "${out}\n${err}")
  if(NOT rc EQUAL 0)
    message(SEND_ERROR "${arm}: exit ${rc} (${dir}.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
endmacro()

# the unit's state line's lead: vu early's holds its description before the state (functions,
# not macros: a macro's arguments are read again, which would undo the patterns' escapes)
function(lead_of name out)
  if("${name}" STREQUAL "vu early")
    set(${out} "rd: vu early: [^\n]*: " PARENT_SCOPE)
  else()
    set(${out} "rd: ${name}: " PARENT_SCOPE)
  endif()
endfunction()

function(want arm name re what)
  lead_of("${name}" lead)
  if(NOT flat MATCHES "${lead}${re}")
    message(SEND_ERROR "${arm}: ${name}: ${what} (${OUT}/${arm}.txt)")
    math(EXPR f "${failures} + 1")
    set(failures ${f} PARENT_SCOPE)
  else()
    message(STATUS "${arm}: ${name}: ${what}")
  endif()
endfunction()

function(not_want arm name re what)
  lead_of("${name}" lead)
  if(flat MATCHES "${lead}${re}")
    message(SEND_ERROR "${arm}: ${name}: ${what} (${OUT}/${arm}.txt)")
    math(EXPR f "${failures} + 1")
    set(failures ${f} PARENT_SCOPE)
  endif()
endfunction()

# first: no file, each test runs, each written
set(env ICO_RATECARD_VERSION=test-1)
check_run(first)
foreach(u IN LISTS units)
  want(first "${u}" "on \\(self-test passed: " "the test ran and passed")
  not_want(first "${u}" "on \\(self-test passed on " "a verdict taken from no file")
endforeach()
if(NOT EXISTS "${file}")
  message(SEND_ERROR "first: no record written at ${file}")
  math(EXPR failures "${failures} + 1")
else()
  file(READ "${file}" text)
  foreach(u IN LISTS units)
    if(NOT text MATCHES "(^|\n)${u}\tpassed\t[^\t\n]+\t[^\t\n]+\t[^\n]* \\| test-1 \\| ")
      message(SEND_ERROR "first: ${u}: no passed line under test-1 in the record:\n${text}")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
endif()

# again: each verdict taken
check_run(again)
foreach(u IN LISTS units)
  want(again "${u}" "on \\(self-test passed on [^)]* under test-1, not rerun"
       "the recorded verdict taken")
  not_want(again "${u}" "on \\(self-test passed: " "the test ran again on the same key")
endforeach()

# badend: the run before ended badly, the records not taken
set(env ICO_RATECARD_VERSION=test-1 "ICO_RATECARD_SKIP=the run before ended badly (a test)")
check_run(badend)
foreach(u IN LISTS units)
  if(NOT flat MATCHES "rd: ${u}: its recorded self-test \\(passed on [^)]*\\) not taken: the run before ended badly \\(a test\\)")
    message(SEND_ERROR "badend: ${u}: no line of its record not taken (${OUT}/badend.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  want(badend "${u}" "on \\(self-test passed: " "the test ran after a bad end")
endforeach()

# fail: the rectangles' verdict edited to failed (the last of the three in the checks' order, so
# the keys of the two before it hold), the early twins' word set
file(READ "${file}" text)
string(REPLACE "shadow rects\tpassed\t" "shadow rects\tfailed\t" text "${text}")
file(WRITE "${file}" "${text}")
set(env ICO_RATECARD_VERSION=test-1 ICO_RD_VU_EARLY=held)
check_run(fail)
want(fail "shadow rects" "off for the run \\(self-test failed on [^)]* under test-1, not rerun\\)"
     "the recorded failure kept, the unit off")
not_want(fail "shadow rects" "on \\(self-test" "on after a recorded failure")
want(fail "tail depth" "on \\(self-test passed on [^)]* under test-1, not rerun"
     "the recorded verdict taken")
if(NOT flat MATCHES "rd: vu early: its recorded self-test \\(passed on [^)]*\\) not taken: the tests' word ICO_RD_VU_EARLY=held asks for the test")
  message(SEND_ERROR "fail: vu early: its record taken under its word (${OUT}/fail.txt)")
  math(EXPR failures "${failures} + 1")
endif()
want(fail "vu early" "on \\(self-test passed: " "the test ran for its word")

# build: another build, each test again
set(env ICO_RATECARD_VERSION=test-2)
check_run(build)
foreach(u IN LISTS units)
  want(build "${u}" "on \\(self-test passed: " "the test ran again for another build")
  not_want(build "${u}" "self-test failed on " "a verdict of another build taken")
endforeach()

if(failures GREATER 0)
  message(FATAL_ERROR "rd_check_record_runs: ${failures} failures")
endif()
