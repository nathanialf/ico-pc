# rd_post_cost_ab: the rc bench's splits of the motion blur's and the softening's cost
# (port/render/rd_post_cost.h; docs/port/RENDER_PERF.md "The bench's splits of the motion blur and
# the softening") on the fixtures of -DLIST (port/render/test/fixtures/lists/post_cost.txt) at the
# Pixel 4 XL's setting without the local read (ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1:
# the motion blur takes its swap there; Enhanced 3040x1440 Full height), rd_replay_tool DUMP
# OUT.png --bench 1 --bench-candidates DIR.  Each run must
#   exit 0 and say "bench: done; every variant ran: N of N" (bench_variants: the path ran),
#   hold a line for every row below (the row offered on this frame; the two rows without
#   DISPLAY's or the snapshot's read are drawn in fx_mblur_forms_ps, so its self-test must pass:
#   port/render/rd_mblur_forms.c),
#   hold the log's "post cost: WHAT" line for every row of a mode (the row changed a draw: the
#   path ran; rd_post_cost.c kText; the softening's one-tap row among them: its decimation into
#   AA0 is above 1x there), and a line for each of the softening's knock-out rows,
#   where the baseline reproduces its own picture, hold "differing 0" on the exact rows (the
#   copy for the swap, the swap's pass loaded: the same bytes),
#   and give the picture after the bench the bytes of the one before it (or say that the frame's
#   picture differs from one baseline replay to the next).
# No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
# the motion blur's three gathers' entry off (rd_mblur_gather.c): the rows below by their names
# without it (rd_mblur_gather_ab holds the gathers)
# the motion blur's and the softening's rows alone (ICO_RD_BENCH_ROWS, the remote's bench-run
# ROWS: every row below holds one of the two words), the baseline always run
set(envs ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_RD_MBLUR_GATHER=0
    ICO_RD_BENCH_ROWS=motion_blur+softening)
set(args --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
# the rows of a mode: its name in the bench (rd_bench.c) @ the words its mode logs
# (rd_post_cost.c kText); exact rows in exactRows
set(modeRows
  "the motion blur's draw not drawn, its swap kept (priced: the picture changes)@the motion blur's swap taken, its draw not drawn"
  "the motion blur by a copy of SCENE into its snapshot (not the swap)@the motion blur by a copy of SCENE into its snapshot, drawn into SCENE (not the swap)"
  "the motion blur's pass after its swap loaded (not DONT_CARE)@the motion blur's pass after its swap begun loaded (not DONT_CARE)"
  "the motion blur without DISPLAY's read: its four loads left out (priced: the picture changes)@the motion blur in fx_mblur_forms_ps with DISPLAY's four loads left out (RGBAQ for Cs), its swap and the snapshot's load as drawn"
  "the motion blur off: no swap, no draw (priced: the picture changes)@the motion blur not drawn: no swap, no draw"
  "the motion blur reading DISPLAY nearest, 1 load not 4 (priced: the picture changes)@the motion blur reading DISPLAY at the nearest texel (one load, not four)"
  "the motion blur without SCENE's read: the snapshot's load left out (priced: the picture changes)@the motion blur in fx_mblur_forms_ps with the snapshot's load left out (Cd 0), its swap and DISPLAY's loads as drawn"
  "the softening's AA0 read of SCENE by one bilinear tap (priced: the picture changes)@the softening's read of SCENE into AA0 by one bilinear tap (not the above-1x box)")
set(exactRows
  "the motion blur by a copy of SCENE into its snapshot (not the swap)"
  "the motion blur's pass after its swap loaded (not DONT_CARE)")
# the rows without a mode (the commands knocked out by class, rd_bench.h RD_BENCH_C_SOFT_*):
# their line alone.  The AA1 pass's row is offered where the frame draws AA1 (not required)
set(knockRows
  "the softening not drawn (priced: the picture changes)"
  "the softening's AA0 decimation not drawn (priced: the picture changes)"
  "the softening's composites onto SCENE not drawn (priced: the picture changes)")
set(failures 0)
set(first TRUE)
set(i 0)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${name})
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
  if(NOT rc EQUAL 0)
    # with the renderer's shadow lines from stderr (rd_aura_cost_ab.cmake says why)
    string(REPLACE ";" "," errFlat "${err}")
    string(REGEX MATCHALL "rd: shadow (count|levels)[^\n]*" shadowSaid "${errFlat}")
    string(REPLACE ";" "\n" shadowSaid "${shadowSaid}")
    message(FATAL_ERROR "${name}: the bench's run exited ${rc} (${OUT}/d${i}.txt):\n${out}\n"
                        "--- its shadow lines (stderr) ---\n${shadowSaid}")
  endif()
  if(NOT out MATCHES "bench: done; every variant ran: ([0-9]+) of ([0-9]+)")
    message(FATAL_ERROR "${name}: no \"every variant ran\" line (${OUT}/d${i}.txt)")
  endif()
  if(NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_2)
    message(FATAL_ERROR "${name}: ${CMAKE_MATCH_1} of ${CMAKE_MATCH_2} variants ran")
  endif()
  string(REPLACE ";" "," flat "${out}")
  rd_fixture_require(${name} "${flat}" bench_variants)
  if(NOT out MATCHES "bench: the picture after the bench: the same bytes as before it" AND
     NOT out MATCHES "bench: the frame's picture differs from one baseline replay to the next")
    message(SEND_ERROR "${name}: the picture after the bench is not the one before it "
                       "(${OUT}/d${i}.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  string(REPLACE "\n" ";" lines "${flat}")
  set(selfSame FALSE)
  foreach(l IN LISTS lines)
    if(l MATCHES "^bench: frame 1 \\| baseline \\| the baseline against itself: compared ([0-9]+), differing 0")
      set(selfSame TRUE)
    endif()
  endforeach()
  # every row's line, and every mode's own log line
  set(want "")
  foreach(pair IN LISTS modeRows)
    string(FIND "${pair}" "@" at)
    string(SUBSTRING "${pair}" 0 ${at} row)
    math(EXPR from "${at} + 1")
    string(SUBSTRING "${pair}" ${from} -1 said)
    list(APPEND want "${row}")
    string(FIND "${err}" "post cost: ${said} (the rc bench's row" atSaid)
    if(atSaid LESS 0)
      message(SEND_ERROR "${name}: the row \"${row}\" changed no draw (no \"post cost: ${said}\" "
                         "line; ${OUT}/d${i}.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  list(APPEND want ${knockRows})
  foreach(row IN LISTS want)
    string(FIND "${out}" "bench: frame 1 | ${row} | " atRow)
    if(atRow LESS 0)
      message(SEND_ERROR "${name}: no line for \"${row}\" (${OUT}/d${i}.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  # the exact rows: the baseline's bytes where the baseline reproduces its own
  foreach(row IN LISTS exactRows)
    foreach(l IN LISTS lines)
      string(FIND "${l}" "bench: frame 1 | ${row} | " atRow)
      if(atRow EQUAL 0 AND l MATCHES "\\| pictures compared ([0-9]+), differing ([0-9]+)")
        message(STATUS "${name}: ${row}: compared ${CMAKE_MATCH_1}, differing ${CMAKE_MATCH_2}")
        if(selfSame AND NOT CMAKE_MATCH_2 EQUAL 0)
          message(SEND_ERROR "${name}: the exact row \"${row}\" differs from the baseline: ${l}")
          math(EXPR failures "${failures} + 1")
        endif()
      endif()
    endforeach()
  endforeach()
  string(FIND "${out}" "bench: frame 1 | the softening's AA1 pass not drawn" atAa1)
  if(atAa1 LESS 0)
    message(STATUS "${name}: no AA1 pass on this frame (its row not offered)")
  endif()
  message(STATUS "${name}: every row of the cost split offered and ran")
  math(EXPR i "${i} + 1")
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_post_cost_ab: no fixture in ${LIST}")
endif()
if(failures GREATER 0 OR RDFX_FAILURES GREATER 0)
  message(FATAL_ERROR "rd_post_cost_ab: ${failures} failures, ${RDFX_FAILURES} fixtures' declared "
                      "properties did not hold")
endif()
