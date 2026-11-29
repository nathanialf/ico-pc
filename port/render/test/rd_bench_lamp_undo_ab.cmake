# rd_bench_lamp_undo_ab: the lamp frames' undoings among the phone's
# candidates (port/render/rd_bench_pipes.h, rd_bench_undo.c; rd_bench.h
# RD_BENCH_S_PIPES_FRESH, PIPES_CACHED, PIPES_LAMPS4, ARENA_OLD, HELD_TWICE)
# through rd_replay_tool --bench 1 --bench-candidates on lavapipe, over the
# fixtures LIST names (port/render/test/fixtures/lists/bench_lamp_undo.txt;
# a listed fixture that is absent or does not expand to its pinned SHA-256
# FAILS) at the PowerVR phone's setting (Enhanced, --resolution 2364x1080
# --full-height --full-pixel --present 2364x1080) with the lamps' 4-sample
# pass on (ICO_RD_LAMPS=pad+owed+wholepad+lowresms: lavapipe's own class,
# as rd_lamps_lowres_ab's ms settings) and the held bytes the tests'
# ICO_RD_BENCH_HELD_MB=8.  Each run must:
#   exit 0 and say "bench: done; every variant ran: N of N";
#   say "bench: the picture after the bench: the same bytes as before it"
#   (every undoing put back: the pipelines, the meshes' places, the bytes);
#   hold "the baseline against itself: compared N, differing 0" (the
#   frame reproduces its own picture, so exactness can be held);
#   offer all five, each candidate line "pictures compared N, differing 0"
#   with N at least 1 (exact: the same bytes as the baseline);
#   and each one's own line say it changed what it says (the path ran):
#     the pipelines made again without the cache: at least one made, every
#       one without it, none failed, at least as many binds turned;
#     through the cache: at least one made, every one through it;
#     the lamps' 4-sample ones: at least one made and at most the lamps'
#       keys, every one without the cache, some binds outside those keys;
#     the old arena's places: at least one mesh, its places known, every
#       one put back ("not 0");
#     the held bytes: 8192 KB written of 8192 KB asked.
# No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool>
# -DFIXTURES=<the fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake>
# -DLIST=<a fixture list> -DOUT=<a folder the test may write>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
set(dumps "")
rd_fixture_list("${LIST}" fxNames)
foreach(name IN LISTS fxNames)
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  list(APPEND dumps "${d}")
endforeach()
list(LENGTH dumps ndumps)
if(ndumps EQUAL 0)
  message(FATAL_ERROR "rd_bench_lamp_undo_ab: the list names no fixture (${LIST})")
endif()

set(fresh "the frame's pipelines made again without the driver's cache")
set(cached "the frame's pipelines made again through the driver's cache")
set(lamps4 "the lamps' 4-sample pipelines made at first use (not at start-up, without the driver's cache)")
set(arena "the frame's meshes where the old arena placed them (written in place)")
set(held "the live check's held bytes held once more")
set(undos fresh cached lamps4 arena held)

# the line of out that begins with prefix, into var ("" none); a line's
# ';' reads as ',' (a CMake list's separator), so the patterns below take either
function(lineOf out prefix var)
  set(found "")
  string(REPLACE ";" "," flat "${out}")
  string(REPLACE "\n" ";" lines "${flat}")
  string(LENGTH "${prefix}" np)
  foreach(l IN LISTS lines)
    string(LENGTH "${l}" nl)
    if(nl LESS np)
      continue()
    endif()
    string(SUBSTRING "${l}" 0 ${np} head)
    if(head STREQUAL prefix)
      set(found "${l}")
      break()
    endif()
  endforeach()
  set(${var} "${found}" PARENT_SCOPE)
endfunction()

set(first TRUE)
math(EXPR last "${ndumps} - 1")
foreach(i RANGE ${last})
  list(GET dumps ${i} dump)
  set(pics "${OUT}/pics${i}")
  file(MAKE_DIRECTORY "${pics}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_RD_LAMPS=pad+owed+wholepad+lowresms
                          ICO_RD_BENCH_HELD_MB=8
                          "${TOOL}" "${dump}" "${OUT}/d${i}.png" --enhanced --resolution 2364x1080
                          --full-height --full-pixel --present 2364x1080 --bench 1
                          --bench-candidates "${pics}"
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(first AND rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  set(first FALSE)
  file(WRITE "${OUT}/d${i}.txt" "${out}\n--- stderr ---\n${err}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${dump}: the bench's run exited ${rc} (${OUT}/d${i}.txt):\n${out}")
  endif()
  if(NOT out MATCHES "bench: done; every variant ran: ([0-9]+) of ([0-9]+)")
    message(FATAL_ERROR "${dump}: no \"every variant ran\" line (${OUT}/d${i}.txt)")
  endif()
  if(NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_2)
    message(FATAL_ERROR "${dump}: ${CMAKE_MATCH_1} of ${CMAKE_MATCH_2} variants ran")
  endif()
  if(NOT out MATCHES "bench: the picture after the bench: the same bytes as before it")
    message(FATAL_ERROR "${dump}: the picture after the bench is not the one before it, or the "
                        "frame's own picture moves (${OUT}/d${i}.txt)")
  endif()
  if(NOT out MATCHES "bench: frame 1 \\| baseline \\| the baseline against itself: compared [1-9][0-9]*, differing 0")
    message(FATAL_ERROR "${dump}: the baseline does not reproduce its own picture: the undoings' "
                        "exactness cannot be held (${OUT}/d${i}.txt)")
  endif()
  # each undoing offered, exact, and its own line
  foreach(u IN LISTS undos)
    set(nm "${${u}}")
    lineOf("${out}" "bench: frame 1 | ${nm} | candidate: " verdict)
    if(verdict STREQUAL "")
      message(FATAL_ERROR "${dump}: no candidate line for \"${nm}\" (${OUT}/d${i}.txt)")
    endif()
    if(NOT verdict MATCHES "\\| pictures compared ([0-9]+), differing ([0-9]+)")
      message(FATAL_ERROR "${dump}: \"${nm}\" was not held to the baseline's picture: ${verdict}")
    endif()
    if(CMAKE_MATCH_1 LESS 1 OR NOT CMAKE_MATCH_2 EQUAL 0)
      message(FATAL_ERROR "${dump}: \"${nm}\" is not the baseline's picture: ${verdict}")
    endif()
    set(own "")
    string(REPLACE ";" "," flat "${out}")
    string(REPLACE "\n" ";" lines "${flat}")
    foreach(l IN LISTS lines)
      string(FIND "${l}" "bench: frame 1 | ${nm} | " at)
      if(at EQUAL 0 AND NOT l MATCHES "\\| candidate: " AND NOT l MATCHES "\\| why \\(" AND
         NOT l MATCHES "passes, [0-9]+ draws")
        set(own "${l}")
      endif()
    endforeach()
    if(own STREQUAL "")
      message(FATAL_ERROR "${dump}: no line of what \"${nm}\" did (${OUT}/d${i}.txt)")
    endif()
    set(own_${u} "${own}")
  endforeach()
  # the pipelines made again without the cache
  if(NOT own_fresh MATCHES "made again: ([0-9]+) pipelines \\(without the driver's cache asked: ([0-9]+) made through it, ([0-9]+) without it[;,] ([0-9]+) failed")
    message(FATAL_ERROR "${dump}: the fresh pipelines' line: ${own_fresh}")
  endif()
  if(CMAKE_MATCH_1 LESS 1 OR NOT CMAKE_MATCH_2 EQUAL 0 OR NOT CMAKE_MATCH_3 EQUAL CMAKE_MATCH_1 OR
     NOT CMAKE_MATCH_4 EQUAL 0)
    message(FATAL_ERROR "${dump}: no pipeline made again without the cache, or one through it or "
                        "failed: ${own_fresh}")
  endif()
  set(made ${CMAKE_MATCH_1})
  if(NOT own_fresh MATCHES "binds ([0-9]+): ([0-9]+) to a pipeline made again")
    message(FATAL_ERROR "${dump}: the fresh pipelines' binds: ${own_fresh}")
  endif()
  if(CMAKE_MATCH_2 LESS made)
    message(FATAL_ERROR "${dump}: fewer binds turned than pipelines made: ${own_fresh}")
  endif()
  # through the cache
  if(NOT own_cached MATCHES "made again: ([0-9]+) pipelines \\(through the driver's cache asked: ([0-9]+) made through it, ([0-9]+) without it[;,] ([0-9]+) failed")
    message(FATAL_ERROR "${dump}: the cached pipelines' line: ${own_cached}")
  endif()
  if(CMAKE_MATCH_1 LESS 1 OR NOT CMAKE_MATCH_2 EQUAL CMAKE_MATCH_1 OR NOT CMAKE_MATCH_3 EQUAL 0 OR
     NOT CMAKE_MATCH_4 EQUAL 0)
    message(FATAL_ERROR "${dump}: no pipeline made again through the cache: ${own_cached}")
  endif()
  # the lamps' 4-sample ones
  if(NOT own_lamps4 MATCHES "made again: ([0-9]+) pipelines \\(without the driver's cache asked: ([0-9]+) made through it, ([0-9]+) without it[;,] ([0-9]+) failed")
    message(FATAL_ERROR "${dump}: the lamps' pipelines' line: ${own_lamps4}")
  endif()
  set(lmade ${CMAKE_MATCH_1})
  # no fixture of the repository binds a lamp mesh in the 4-sample pass (fx-lamps-novolume's
  # plan is dark, fx-opening-sun's 4-sample pass binds its depth fill and sprite only): the
  # count is not held above 0 here; the phone's own line states it
  if(NOT CMAKE_MATCH_3 EQUAL lmade OR NOT CMAKE_MATCH_4 EQUAL 0)
    message(FATAL_ERROR "${dump}: a lamps' 4-sample pipeline failed or went through the cache: ${own_lamps4}")
  endif()
  if(lmade LESS 1)
    message(STATUS "${dump}: no lamp mesh bound in a 4-sample pass on this frame: the variant made 0 pipelines (not proven on the host)")
  endif()
  if(NOT own_lamps4 MATCHES ", ([0-9]+) outside the lamps' ([0-9]+) keys\\)")
    message(FATAL_ERROR "${dump}: the lamps' keys not counted: ${own_lamps4}")
  endif()
  if(CMAKE_MATCH_1 LESS 1 OR CMAKE_MATCH_2 LESS lmade)
    message(FATAL_ERROR "${dump}: more lamps' pipelines than their keys, or every bind a lamp's: "
                        "${own_lamps4}")
  endif()
  # the old arena's places
  if(NOT own_arena MATCHES "placed by the old arena's rule: ([0-9]+) meshes")
    message(FATAL_ERROR "${dump}: the old arena's line: ${own_arena}")
  endif()
  set(meshes ${CMAKE_MATCH_1})
  if(meshes LESS 1 OR own_arena MATCHES "not known yet")
    message(FATAL_ERROR "${dump}: no mesh placed by the old rule: ${own_arena}")
  endif()
  if(NOT own_arena MATCHES "put back where they were after it ([0-9]+), not 0[;,]")
    message(FATAL_ERROR "${dump}: a mesh not put back where it was: ${own_arena}")
  endif()
  if(NOT CMAKE_MATCH_1 EQUAL meshes)
    message(FATAL_ERROR "${dump}: ${CMAKE_MATCH_1} of ${meshes} meshes put back: ${own_arena}")
  endif()
  # the held bytes
  if(NOT own_held MATCHES "held once more: 8192 KB written of 8192 KB asked")
    message(FATAL_ERROR "${dump}: the held bytes' line: ${own_held}")
  endif()
  message(STATUS "${dump}: the five undoings offered, exact, each did what it says, every one put "
                 "back (${made} pipelines made again, ${lmade} of the lamps', ${meshes} meshes)")
endforeach()
