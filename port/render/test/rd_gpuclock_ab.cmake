# rd_gpuclock_ab: the rc bench's calibration pass (port/render/rd_gpuclock.h;
# docs/port/ANDROID_DIAGNOSTICS_BENCH.md "The calibration pass") on lavapipe.  One fixture
# (-DFIXTURE, a fixture of port/render/test/fixtures) at a small size, the baseline alone (no
# row matches ICO_RD_BENCH_ROWS), rd_replay_tool DUMP OUT.png --bench 1, run twice:
#   ICO_RD_BENCH_CAL=1: exit 0, "every variant ran: 1 of 1", the calibration's line once ("bench:
#     calibration: every replay of the bench ends its walk"), the GPU clock files' line, the
#     baseline's row line with "| calibration X ms (... n N) |" and its CSV row's cal_n above 0
#     with cal_ms above 0 (the two stamps came: the path ran), and one pass and the calibration's
#     draws more than the run without it (the pass was recorded);
#   ICO_RD_BENCH_CAL unset: no calibration line, the CSV's cal_n 0 (off by default in the tool).
# Each run's picture after the bench the bytes of the one before it.  No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DFIXTURE=<a name> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_expand(${FIXTURE} "${OUT}/fixtures" dump)
set(args --present 640x480)

# run <tag> <cal word or "">: the text in ${tag}_flat, the baseline's passes and draws, its CSV row
function(run tag cal)
  set(envs ICO_RD_BENCH_ROWS=no_row_has_this_name)
  if(NOT cal STREQUAL "")
    list(APPEND envs ICO_RD_BENCH_CAL=${cal})
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env --unset=ICO_RD_BENCH_CAL ${envs}
                          "${TOOL}" "${dump}" "${OUT}/${tag}.png" ${args} --bench 1
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    set(skip TRUE PARENT_SCOPE)
    return()
  endif()
  file(WRITE "${OUT}/${tag}.txt" "${out}\n--- stderr ---\n${err}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${tag}: the bench's run exited ${rc} (${OUT}/${tag}.txt)")
  endif()
  string(REPLACE ";" "," flat "${out}\n${err}")
  if(NOT flat MATCHES "bench: done, every variant ran: 1 of 1")
    message(FATAL_ERROR "${tag}: not \"every variant ran: 1 of 1\" (${OUT}/${tag}.txt)")
  endif()
  if(NOT flat MATCHES "bench: the picture after the bench: the same bytes as before it" AND
     NOT flat MATCHES "bench: the frame's picture differs from one baseline replay to the next")
    message(FATAL_ERROR "${tag}: the picture after the bench is not the one before it")
  endif()
  if(NOT flat MATCHES "bench: frame 1 \\| baseline \\| ([0-9]+) passes, ([0-9]+) draws")
    message(FATAL_ERROR "${tag}: no baseline line (${OUT}/${tag}.txt)")
  endif()
  set(${tag}_passes ${CMAKE_MATCH_1} PARENT_SCOPE)
  set(${tag}_draws ${CMAKE_MATCH_2} PARENT_SCOPE)
  if(NOT flat MATCHES "bench csv: ([^\n]*\"baseline\"[^\n]*)")
    message(FATAL_ERROR "${tag}: no baseline CSV row (${OUT}/${tag}.txt)")
  endif()
  # the last six columns: cal_ms, cal_q1_ms, cal_q3_ms, cal_n, gpu_mhz, gpu_busy
  string(REGEX MATCH "([^,]+),([^,]+),([^,]+),([^,]+),([^,]+),([^,]+)$" tail "${CMAKE_MATCH_1}")
  set(${tag}_cal_ms ${CMAKE_MATCH_1} PARENT_SCOPE)
  set(${tag}_cal_n ${CMAKE_MATCH_4} PARENT_SCOPE)
  set(${tag}_flat "${flat}" PARENT_SCOPE)
endfunction()

set(skip FALSE)
run(on 1)
if(skip)
  return()
endif()
run(off "")
set(failures 0)
foreach(want "bench: calibration: every replay of the bench ends its walk"
             "GPU clock files from inside the app: ")
  string(FIND "${on_flat}" "${want}" at)
  if(at LESS 0)
    message(SEND_ERROR "on: no \"${want}\" line (${OUT}/on.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(NOT on_flat MATCHES "bench: frame 1 \\| baseline \\|[^\n]*\\| calibration [0-9.]+ ms \\([^)]*n [1-9]")
  message(SEND_ERROR "on: the baseline's line has no calibration time (${OUT}/on.txt)")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT on_cal_n GREATER 0 OR NOT on_cal_ms GREATER 0)
  message(SEND_ERROR "on: the CSV's cal_n ${on_cal_n}, cal_ms ${on_cal_ms}: no calibration timed")
  math(EXPR failures "${failures} + 1")
endif()
if(off_flat MATCHES "bench: calibration:" OR NOT off_cal_n EQUAL 0)
  message(SEND_ERROR "off: the calibration drew without ICO_RD_BENCH_CAL=1 (cal_n ${off_cal_n})")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR wantPasses "${off_passes} + 1")
if(NOT on_passes EQUAL wantPasses OR NOT on_draws GREATER off_draws)
  message(SEND_ERROR "the calibration's pass: ${on_passes} passes and ${on_draws} draws on, "
                     "${off_passes} and ${off_draws} off (one pass and its draws more expected)")
  math(EXPR failures "${failures} + 1")
endif()
message(STATUS "calibration ${on_cal_ms} ms (n ${on_cal_n}); passes ${off_passes} -> ${on_passes}, "
               "draws ${off_draws} -> ${on_draws}")
if(failures GREATER 0)
  message(FATAL_ERROR "${failures} failures")
endif()
