# rd_floor_ab: the rc bench's floor rows, a top-down account of a picture
# (port/render/rd_floor.h; docs/port/ANDROID_DIAGNOSTICS_BENCH.md "The floor") on the fixtures of
# -DLIST (port/render/test/fixtures/lists/floor.txt) at the Pixel 4 XL's setting without the
# local read (ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1; Enhanced 3040x1440 Full height)
# with the pass area on (ICO_RD_PASS_AREA=on, the tile-based classes' default, so its row is
# offered) and the floor's rows alone (ICO_RD_BENCH_ROWS=floor, the remote's bench-run floor),
# rd_replay_tool DUMP OUT.png --bench 1 --bench-candidates DIR.  Each run must
#   exit 0 and say "bench: done, every variant ran: N of N" (bench_variants: the path ran),
#   offer the rows its list line names (A B C D E: rows whose names begin "floor A: ", ...),
#   for each floor row hold its "rd: floor: NAME: " line (the row took effect: the path ran),
#   floor A's line with its actions passed over above 0, floor D's with its draws left out at
#   the RHI above 0, the rows of lists 1 and 2 with their draws left out above 0 or their form
#   on their own lists ("list 1's state", "lists 1-2's state"), each extra pass's "one pass more
#   on SCENE",
#   draw fewer passes in floor E than in the baseline (no pass of the lists begun),
#   give each extra pass's picture the baseline's (their picture check: "differing 0"),
#   print the floor's account ("bench: frame 1 | floor: the account of a picture", a line of
#   the picture and one of the passes),
#   and give the picture after the bench the bytes of the one before it (or say that the frame's
#   picture differs from one baseline replay to the next).
# Short form (the merge check's two minutes; docs/port/TESTING.md "The fixture A/B tests' short
# forms"): fx-deja alone (its rows are fx-shadow-wide's and A10, the softening's: every floor row
# offered and taking effect), at 1520x720 (half the Pixel 4 XL's each way: the rows, their
# actions and passes are the same at any size; the bench's replays cost a quarter) with
# ICO_RD_CHECKS_ONLY=none (no floor row is a start-up check's unit; the baseline and the rows draw
# with the other units off alike); described, not run: fx-shadow-wide (31 rows) and 3040x1440.
# Every batch of a kept command is drawn (ICO_RD_CULL_BATCH=0): the fixture's generated positions
# put all the meshes of lists 1 and 2 past a clip plane, where rd_batch_cull.h leaves them out and
# their rows would have no draw to take away.
# No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
set(names fx-deja) # the short form
set(envs ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_RD_PASS_AREA=on
         ICO_RD_BENCH_ROWS=floor ICO_RD_CHECKS_ONLY=none ICO_RD_CULL_BATCH=0)
set(args --enhanced --resolution 1520x720 --full-height --present 1520x720) # the short form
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
    message(FATAL_ERROR "${name}: the bench's run exited ${rc} (${OUT}/d${i}.txt):\n${out}")
  endif()
  # semicolons in the output would split a CMake list: the text flattened first
  string(REPLACE ";" "," flat "${out}")
  string(REPLACE ";" "," flatErr "${err}")
  if(NOT flat MATCHES "bench: done, every variant ran: ([0-9]+) of ([0-9]+)")
    message(FATAL_ERROR "${name}: no \"every variant ran\" line (${OUT}/d${i}.txt)")
  endif()
  if(NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_2)
    message(FATAL_ERROR "${name}: ${CMAKE_MATCH_1} of ${CMAKE_MATCH_2} variants ran")
  endif()
  rd_fixture_require(${name} "${flat}" bench_variants)
  if(NOT flat MATCHES "bench: the picture after the bench: the same bytes as before it" AND
     NOT flat MATCHES "bench: the frame's picture differs from one baseline replay to the next")
    message(SEND_ERROR "${name}: the picture after the bench is not the one before it "
                       "(${OUT}/d${i}.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  # the account, at the frame's end
  foreach(want "bench: frame 1 | floor: the account of a picture of "
               "bench: frame 1 | floor | the picture: " "bench: frame 1 | floor | the passes: ")
    string(FIND "${flat}" "${want}" atWant)
    if(atWant LESS 0)
      message(SEND_ERROR "${name}: no \"${want}\" line (${OUT}/d${i}.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  # the rows: each a line "bench: frame 1 | NAME | P passes, ..." (a name holds no "|")
  string(REGEX MATCHALL "bench: frame 1 \\| floor[^|\n]*\\| [0-9]+ passes[^\n]*" lines "${flat}")
  set(rows 0)
  set(letters "")
  foreach(line IN LISTS lines)
    string(REGEX REPLACE "^bench: frame 1 \\| ([^|\n]*) \\| .*$" "\\1" row "${line}")
    math(EXPR rows "${rows} + 1")
    if(row MATCHES "^floor ([A-E]): ")
      list(APPEND letters ${CMAKE_MATCH_1})
    endif()
    string(FIND "${flatErr}" "rd: floor: ${row}: " atSaid)
    if(atSaid LESS 0)
      message(SEND_ERROR "${name}: \"${row}\" took no effect (no \"rd: floor: ${row}: \" line, "
                         "${OUT}/d${i}.txt)")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    string(SUBSTRING "${flatErr}" ${atSaid} 400 said)
    if(row MATCHES "^floor A: " AND NOT said MATCHES ": [1-9][0-9]* actions passed over")
      message(SEND_ERROR "${name}: floor A passed nothing over (${OUT}/d${i}.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(row MATCHES "^floor D: " AND NOT said MATCHES ": [1-9][0-9]* draws left out at the RHI")
      message(SEND_ERROR "${name}: floor D left no draw out (${OUT}/d${i}.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
    # lists 1 and 2's rows: list 1's or list 2's draws left out, or the form on those lists
    if(row MATCHES "^floor A less list [12]'s draws" AND
       NOT said MATCHES ": [1-9][0-9]* draws left out at the RHI")
      message(SEND_ERROR "${name}: \"${row}\" left no draw out (${OUT}/d${i}.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
    # (two ifs: ${CMAKE_MATCH_1} in the same if() is expanded before its MATCHES runs, so it
    # named the match before, and these rows, past the bench's cap until ROWS chose them, never
    # reached the check)
    if(row MATCHES "^floor A, lists? ([12]|1-2) ")
      set(_lists "${CMAKE_MATCH_1}")
      if(NOT said MATCHES ": lists? ${_lists}'s state ")
        message(SEND_ERROR "${name}: \"${row}\" forced no state on its lists (${OUT}/d${i}.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(row MATCHES "one pass more")
      if(NOT said MATCHES ": one pass more on SCENE ")
        message(SEND_ERROR "${name}: \"${row}\" drew no pass more (${OUT}/d${i}.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
      # exact: the picture check's verdict on it
      string(FIND "${flat}" "bench: frame 1 | ${row} | " atVerdict REVERSE)
      set(verdict "")
      if(atVerdict GREATER_EQUAL 0)
        string(SUBSTRING "${flat}" ${atVerdict} 600 verdict)
      endif()
      if(NOT verdict MATCHES "differing 0")
        message(SEND_ERROR "${name}: \"${row}\" changed the picture (${OUT}/d${i}.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(row MATCHES "SCENE's passes over their draws' boxes" AND
       said MATCHES ": ([0-9]+) mesh boxes given")
      message(STATUS "${name}: the area row gave ${CMAKE_MATCH_1} mesh boxes")
    endif()
  endforeach()
  foreach(letter A B C D E)
    rd_fixture_list_word(${name} ${letter} want)
    list(FIND letters ${letter} have)
    if(want AND have LESS 0)
      message(SEND_ERROR "${name}: no row floor ${letter} offered (${OUT}/d${i}.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  # E begins no pass of the lists: fewer passes than the baseline
  if(flat MATCHES "bench: frame 1 \\| baseline \\| ([0-9]+) passes")
    set(basePasses ${CMAKE_MATCH_1})
    if(flat MATCHES "bench: frame 1 \\| floor E: [^|\n]*\\| ([0-9]+) passes")
      if(NOT CMAKE_MATCH_1 LESS basePasses)
        message(SEND_ERROR "${name}: floor E drew ${CMAKE_MATCH_1} passes against the "
                           "baseline's ${basePasses} (${OUT}/d${i}.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
  endif()
  message(STATUS "${name}: ${rows} floor rows offered and ran (${letters})")
  math(EXPR i "${i} + 1")
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_floor_ab: no fixture in ${LIST}")
endif()
if(failures GREATER 0 OR RDFX_FAILURES GREATER 0)
  message(FATAL_ERROR "rd_floor_ab: ${failures} failures, ${RDFX_FAILURES} fixtures' "
                      "declared properties did not hold")
endif()
