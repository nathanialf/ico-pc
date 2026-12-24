# rd_check_record_runs: the start-up self-tests' record (rd_check_record.h) through five
# rd_replay_tool --game-selftests runs on one committed frame (-DFIXTURE, no art) at a 640x448
# window, the record file and the build's words given as the platform gives them
# (ICO_CHECKS_FILE, ICO_RATECARD_VERSION, ICO_RATECARD_SKIP), for its recorded units
# (rd_ckr_units: the VU passes' lean and premultiplied entries, the shadow count, the volumes'
# stencil entry, the reduction above 1x, the softening's composite, the flat screen draws, the
# motion blur's four units, the screen draws above 1x, the straight sprites, the reduction's float
# bodies, the menu's entries, the last step without SCENE's dead depth, the early twins, the
# shadows over the volumes' rectangles), the table's other checks left out (ICO_RD_CHECKS_ONLY
# names the recorded units and the two checks that run the nested ones; the VU entries' checks are
# bracketed and run whatever it names):
#   first   no file: each test runs, none taken ("passed on"), each pass written under test-1;
#   again   the same key: each verdict taken ("on (self-test passed on <date> under test-1, not
#           rerun"), no test run;
#   badend  the run before ended badly (ICO_RATECARD_SKIP): each recorded verdict not taken
#           ("not taken: the run before ended badly"), each test runs;
#   fail    the lean entries' and the rectangles' verdicts edited to failed (neither changes the
#           digest of a check after it: the lean entries' check is bracketed, the rectangles' the
#           last), the flat draws' word set: both units off ("off for the run (self-test failed
#           on <date> under test-1, not rerun"), the last step's verdict taken, the flat draws'
#           not taken for the word (the early twins' key holds the lean entries' state: a miss);
#   build   another build (test-2): each test runs again, each pass written under test-2.
# The per-unit hit, miss, key change, bad end and recorded failure of every unit are
# rd_check_record's (CPU).  Its run time on lavapipe with the validation layer is in
# tools/ci_costs.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures' folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DFIXTURE=<name> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
rd_fixture_expand(${FIXTURE} "${OUT}/fixtures" dump)
set(args --enhanced --resolution 640x448 --full-height --present 640x448 --game-selftests)
set(file "${OUT}/checks.txt")
file(REMOVE "${file}" "${file}.tmp")
set(units "vu lean" "vu pm" "shadow count" "shadow volumes" "reduce above 1x" "soft" "flat"
          "mblur" "a1x" "mblur forms" "mblur gather" "sprite straight" "reduce float" "menu lean"
          "mblur axis" "tail depth" "vu early" "shadow rects")
set(only "ICO_RD_CHECKS_ONLY=shadow count,shadow volumes,crack fill swap,lamps,reduce above 1x,soft,flat,mblur,a1x,mblur forms,mblur gather,sprite straight,reduce float,menu lean,mblur axis,tail depth,vu early,shadow rects")
set(clean --unset=ICO_RATECARD_SKIP --unset=ICO_LOSS_ROW)
foreach(w ICO_RD_VU_LEAN ICO_RD_VU_LEAN_NODUAL ICO_RD_VU_PM ICO_RD_SHADOW_ONE
          ICO_RD_SHADOW_SABOTAGE ICO_RD_VOLUME_FS ICO_RD_REDUCE_HW ICO_RD_SOFT_HW
          ICO_RD_FLAT_HW ICO_RD_MBLUR_SPEC ICO_RD_A1X_HW ICO_RD_REDUCE_FLOAT
          ICO_RD_MBLUR_DIRECT ICO_RD_MBLUR_TWO ICO_RD_MBLUR_ONE ICO_RD_MBLUR_GATHER
          ICO_RD_SPRITE_STRAIGHT ICO_RD_MENU_LEAN ICO_RD_MBLUR_AXIS ICO_RD_TAIL_DEPTH
          ICO_RD_L11_NODEPTH ICO_RD_VU_EARLY ICO_RD_SHADOW_RECTS)
  list(APPEND clean --unset=${w})
endforeach()

# (at 1x the units that draw above it alone would wait, rd_above1x_wait: everything here)
macro(check_run arm)
  set(dir "${OUT}/${arm}")
  file(MAKE_DIRECTORY "${dir}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${clean} "ICO_CHECKS_FILE=${file}" "${only}"
                          ICO_RD_ABOVE1X_WAIT=0 ${env}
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
  if("${name}" MATCHES "^vu (early|lean|pm)$")
    set(${out} "rd: ${name}: [^\n]*" PARENT_SCOPE)
  elseif("${name}" STREQUAL "sprite straight")
    set(${out} "rd: sprite straight: [^\n]*: " PARENT_SCOPE)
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

# the record's passed line of each unit under a build's words
function(want_written arm version)
  if(NOT EXISTS "${file}")
    message(SEND_ERROR "${arm}: no record written at ${file}")
    math(EXPR f "${failures} + 1")
    set(failures ${f} PARENT_SCOPE)
    return()
  endif()
  file(READ "${file}" text)
  foreach(u IN LISTS units)
    if(NOT text MATCHES "(^|\n)${u}\tpassed\t[^\t\n]+\t[^\t\n]+\t[^\n]* \\| ${version} \\| ")
      message(SEND_ERROR "${arm}: ${u}: no passed line under ${version} in the record:\n${text}")
      math(EXPR f "${failures} + 1")
      set(failures ${f} PARENT_SCOPE)
    endif()
  endforeach()
endfunction()

# first: no file, each test runs, none taken, each written
set(env ICO_RATECARD_VERSION=test-1)
check_run(first)
foreach(u IN LISTS units)
  not_want(first "${u}" "self-test passed on " "a verdict taken from no file")
endforeach()
# the motion blur's gathers and its inside by a table are asked in a release candidate's build
# alone (their defaults): a build without them leaves them out of the record and of the rest
foreach(u "mblur gather" "mblur axis")
  if(EXISTS "${file}")
    file(READ "${file}" text)
    if(NOT text MATCHES "(^|\n)${u}\t")
      message(STATUS "first: ${u}: not asked in this build, left out")
      list(REMOVE_ITEM units "${u}")
    endif()
  endif()
endforeach()
want_written(first test-1)
# the start's one line on the record: no file, then found with every verdict taken
if(NOT flat MATCHES "the kept results \\([^)]*\\): no file there yet[^\n]*, 0 taken from it, [1-9][0-9]* checks run: [^\n]*vu lean \\(no result kept\\)")
  message(SEND_ERROR "first: no line saying there was no record (${OUT}/first.txt)")
  math(EXPR failures "${failures} + 1")
endif()

# again: each verdict taken
check_run(again)
if(NOT flat MATCHES "the kept results \\([^)]*\\): found, [1-9][0-9]* taken from it, 0 checks run")
  message(SEND_ERROR "again: no line saying the record was taken (${OUT}/again.txt)")
  math(EXPR failures "${failures} + 1")
endif()
foreach(u IN LISTS units)
  want(again "${u}" "on \\(self-test passed on [^)]* under test-1, not rerun"
       "the recorded verdict taken")
endforeach()

# badend: the run before ended badly, the records not taken
set(env ICO_RATECARD_VERSION=test-1 "ICO_RATECARD_SKIP=the run before ended badly (a test)")
check_run(badend)
foreach(u IN LISTS units)
  if(NOT flat MATCHES "rd: ${u}: its recorded self-test \\(passed on [^)]*\\) not taken: the run before ended badly \\(a test\\)")
    message(SEND_ERROR "badend: ${u}: no line of its record not taken (${OUT}/badend.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  not_want(badend "${u}" "self-test passed on " "a verdict taken after a bad end")
endforeach()

# fail: the lean entries' and the rectangles' verdicts edited to failed, the flat draws' word set
file(READ "${file}" text)
string(REPLACE "shadow rects\tpassed\t" "shadow rects\tfailed\t" text "${text}")
string(REPLACE "vu lean\tpassed\t" "vu lean\tfailed\t" text "${text}")
file(WRITE "${file}" "${text}")
set(env ICO_RATECARD_VERSION=test-1 ICO_RD_FLAT_HW=1)
check_run(fail)
foreach(u "shadow rects" "vu lean")
  want(fail "${u}" "off for the run \\(self-test failed on [^)]* under test-1, not rerun\\)"
       "the recorded failure kept, the unit off")
  not_want(fail "${u}" "on \\(self-test" "on after a recorded failure")
endforeach()
want(fail "tail depth" "on \\(self-test passed on [^)]* under test-1, not rerun"
     "the recorded verdict taken")
foreach(w "flat;ICO_RD_FLAT_HW=1")
  list(GET w 0 u)
  list(GET w 1 word)
  if(NOT flat MATCHES "rd: ${u}: its recorded self-test \\(passed on [^)]*\\) not taken: the tests' word ${word} asks for the test")
    message(SEND_ERROR "fail: ${u}: its record taken under its word (${OUT}/fail.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()

# build: another build, each test again, each written under it
set(env ICO_RATECARD_VERSION=test-2)
check_run(build)
foreach(u IN LISTS units)
  not_want(build "${u}" "self-test (passed|failed) on " "a verdict of another build taken")
endforeach()
want_written(build test-2)

if(failures GREATER 0)
  message(FATAL_ERROR "rd_check_record_runs: ${failures} failures")
endif()
