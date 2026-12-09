# rd_bench_pic_ab: the phone's bench (the release's candidates, rd_bench.h
# rd_bench_candidates) and its picture check (port/platform/bench_pic.h) over
# a dump through rd_replay_tool --bench 1 --bench-candidates DIR on lavapipe,
# with the tests' fake (ICO_RD_BENCH_FAKE=1: a variant marked exact that
# knocks a list out at every second application).  Each run must exit 0 and
#   say "bench: done; every variant ran: N of N" (the path ran),
#   hold the check's line "the picture check: R rounds",
#   when the baseline reproduces its own picture ("the baseline against
#   itself: compared N, differing 0"), hold "differing 0" on every exact
#   candidate's line but the fake's (the candidates are exact here: the
#   threads, the scopes, the clear cut, the stamps, the occlusion test),
#   hold the fake's line with K of N differing, 0 < K < N (an intermittent
#   difference counted, not missed), its box, and its "first difference
#   saved: written:" line naming two PNG files that exist.
# The dumps: DUMP (optional, a by-hand run's: the registration passes none,
# port/render/rd_bench.cmake) at the tool's own setting with a 640x480
# present, and the fixtures LIST names
# (port/render/test/fixtures/lists/bench_pic.txt; a listed fixture that is
# absent or does not expand to its pinned SHA-256 FAILS) at the PowerVR
# phone's setting with the clear skip on (ICO_RD_CLEAR_SKIP=1), where the
# clear cut's candidate line must be there too, and the crack fill's early
# leave off (exact: differing 0 as every exact candidate) with the fill's
# priced reach-0 row beside it (the fixture has the fog).  No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DDUMP=<rddump> -DFIXTURE_TOOL=<rd_fixture_tool>
# -DFIXTURES=<the fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake>
# -DLIST=<a fixture list> -DOUT=<a folder the test may write>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
set(dumps "")
if(DUMP AND EXISTS "${DUMP}")
  list(APPEND dumps "${DUMP}")
endif()
rd_fixture_list("${LIST}" fxNames)
foreach(name IN LISTS fxNames)
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  list(APPEND dumps "${d}")
endforeach()
list(LENGTH dumps ndumps)
if(ndumps EQUAL 0)
  message(STATUS "SKIP: no dump is here")
  return()
endif()

set(fake "a fake exact variant (the tests' ICO_RD_BENCH_FAKE)")
# (a prefix: the clear cut's rows, the run's default turned either way, and
# the pair forced on and off where its self-test passed, rd_bench.c)
set(cut "AURA_WORK's clear ")
set(early "the crack fill's early leave off (every tap of its runs read)")
# (a prefix: the lines' semicolons read as commas, the list separator replaced)
set(taps "the crack fill's taps off (its pass and copy alone")
set(first TRUE)
math(EXPR last "${ndumps} - 1")
foreach(i RANGE ${last})
  list(GET dumps ${i} dump)
  set(pics "${OUT}/pics${i}")
  file(MAKE_DIRECTORY "${pics}")
  if(dump STREQUAL "${DUMP}")
    set(envs ICO_RD_BENCH_FAKE=1 ICO_RD_BENCH_PIC_ROUNDS=2 ICO_RD_BENCH_WHY_FACTORS=3)
    set(args --present 640x480)
  else()
    set(envs ICO_RD_BENCH_FAKE=1 ICO_RD_BENCH_PIC_ROUNDS=2 ICO_RD_BENCH_WHY_FACTORS=3
             ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_CLEAR_SKIP=1)
    # the short form (docs/port/TESTING.md "The fixture A/B tests' short forms"): the phone's
    # path at half its size each way (1182x540: the same 102 candidates offered and the same
    # 56 exact, each replay a quarter of the pixels) and the picture check's two rounds
    # (ICO_RD_BENCH_PIC_ROUNDS=2, rd_bench_run.c) in place of four: every exact candidate's
    # picture twice against the baseline's, the fake's difference at every second application
    # still seen (0 < K < N); the why's condition step over three factors
    # (ICO_RD_BENCH_WHY_FACTORS=3: the fake differs whatever else changes, its verdict "no
    # factor" the same; each factor 12 replays, 53 of them were 636); described, not run:
    # 2364x1080, rounds three and four, the why's other factors (rd_why_ab runs its steps)
    set(args --enhanced --resolution 1182x540 --full-height --full-pixel --present 1182x540)
  endif()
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
    message(FATAL_ERROR "${dump}: the bench's run exited ${rc} (${OUT}/d${i}.txt):\n${out}")
  endif()
  if(NOT out MATCHES "bench: done; every variant ran: ([0-9]+) of ([0-9]+)")
    message(FATAL_ERROR "${dump}: no \"every variant ran\" line (${OUT}/d${i}.txt)")
  endif()
  if(NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_2)
    message(FATAL_ERROR "${dump}: ${CMAKE_MATCH_1} of ${CMAKE_MATCH_2} variants ran")
  endif()
  set(ran ${CMAKE_MATCH_2})
  # what the frame was offered, and what no variant holds, said (rd_bench_run.c)
  if(NOT out MATCHES "bench: frame 1 \\| the variants: ([0-9]+) offered, the baseline and ([0-9]+) rows \\(the bench holds ([0-9]+)\\)[;,] ([0-9]+) left out")
    message(FATAL_ERROR "${dump}: no \"the variants:\" line (${OUT}/d${i}.txt)")
  endif()
  if(NOT CMAKE_MATCH_1 EQUAL ran OR NOT CMAKE_MATCH_4 EQUAL 0)
    message(FATAL_ERROR "${dump}: ${CMAKE_MATCH_1} offered against ${ran} run, ${CMAKE_MATCH_4} left out (${OUT}/d${i}.txt)")
  endif()
  if(NOT out MATCHES "bench: frame 1: the picture check: ([0-9]+) rounds")
    message(FATAL_ERROR "${dump}: the picture check did not run (${OUT}/d${i}.txt)")
  endif()
  # the lines one by one (a line is the text up to its end of line)
  string(REPLACE ";" "," flat "${out}")
  string(REPLACE "\n" ";" lines "${flat}")
  set(selfSame FALSE)
  set(fakeSeen FALSE)
  set(cutSeen FALSE)
  set(earlySeen FALSE)
  set(tapsSeen FALSE)
  set(saved "")
  foreach(l IN LISTS lines)
    if(l MATCHES "^bench: frame 1 \\| baseline \\| the baseline against itself: compared ([0-9]+), differing 0")
      set(selfSame TRUE)
    endif()
  endforeach()
  foreach(l IN LISTS lines)
    if(NOT l MATCHES "^bench: frame 1 \\| ")
      continue()
    endif()
    string(FIND "${l}" "${fake}" atFake)
    string(FIND "${l}" "${cut}" atCut)
    string(FIND "${l}" "${early}" atEarly)
    string(FIND "${l}" "${taps}" atTaps)
    if(atTaps GREATER_EQUAL 0)
      set(tapsSeen TRUE) # priced: timed, its picture not held to the baseline's
    endif()
    if(l MATCHES "\\| candidate: " AND l MATCHES "\\| pictures compared ([0-9]+), differing ([0-9]+)")
      set(nc ${CMAKE_MATCH_1})
      set(nd ${CMAKE_MATCH_2})
      if(atFake GREATER_EQUAL 0)
        set(fakeSeen TRUE)
        if(nd LESS 1 OR NOT nd LESS nc)
          message(FATAL_ERROR "${dump}: the fake differs in ${nd} of ${nc}: an intermittent "
                              "difference must be counted, 0 < K < N (${OUT}/d${i}.txt)")
        endif()
        if(NOT l MATCHES "first at repeat [0-9]+, box [0-9]+,[0-9]+-[0-9]+,[0-9]+, [1-9][0-9]* pixels")
          message(FATAL_ERROR "${dump}: the fake's difference not boxed: ${l}")
        endif()
      elseif(selfSame AND NOT nd EQUAL 0)
        # the report: every line of the run about that candidate (its
        # picture against the baseline's by the gate, the saved pair, the
        # conditions tried), and the unit's own lines for the two that
        # replace a pass
        set(about "")
        if(l MATCHES "^bench: frame 1 \\| ([^|]+) \\| candidate: ")
          string(STRIP "${CMAKE_MATCH_1}" who)
          foreach(m IN LISTS lines)
            string(FIND "${m}" "| ${who} |" atWho)
            if(atWho GREATER_EQUAL 0 OR m MATCHES "reduce window|reduction into the window|present from SCENE|first difference saved")
              string(SUBSTRING "${m}" 0 900 m900)
              string(APPEND about "\n  ${m900}")
            endif()
          endforeach()
        endif()
        message(FATAL_ERROR "${dump}: an exact candidate's picture differs from the "
                            "baseline's: ${l} (${OUT}/d${i}.txt)${about}")
      endif()
      if(atCut GREATER_EQUAL 0)
        set(cutSeen TRUE)
      endif()
      if(atEarly GREATER_EQUAL 0)
        set(earlySeen TRUE)
      endif()
    endif()
    if(atFake GREATER_EQUAL 0 AND l MATCHES "the first difference saved: written: ([^ ]+) and ([^ ]+), the frame")
      set(saved "${CMAKE_MATCH_1};${CMAKE_MATCH_2}")
    endif()
  endforeach()
  # the why's condition step ran on the fake: it differs whatever else changes
  set(whySeen FALSE)
  foreach(l IN LISTS lines)
    string(FIND "${l}" "${fake} | why (which condition" atWhy)
    if(atWhy GREATER_EQUAL 0)
      set(whySeen TRUE)
      if(NOT l MATCHES "no factor takes the differences to 0" AND
         NOT l MATCHES "no other factor on this frame to change")
        message(FATAL_ERROR "${dump}: the fake's condition named a factor: ${l}")
      endif()
    endif()
  endforeach()
  if(NOT whySeen)
    message(FATAL_ERROR "${dump}: no why line for the fake (${OUT}/d${i}.txt)")
  endif()
  if(NOT fakeSeen)
    message(FATAL_ERROR "${dump}: no line for the fake (${OUT}/d${i}.txt)")
  endif()
  if(NOT saved)
    message(FATAL_ERROR "${dump}: the fake's first difference was not saved (${OUT}/d${i}.txt)")
  endif()
  foreach(f IN LISTS saved)
    if(NOT EXISTS "${f}")
      message(FATAL_ERROR "${dump}: the saved picture ${f} is not there")
    endif()
  endforeach()
  if(NOT dump STREQUAL "${DUMP}" AND NOT cutSeen)
    message(FATAL_ERROR "${dump}: no line for the clear cut's candidate (${OUT}/d${i}.txt)")
  endif()
  if(NOT dump STREQUAL "${DUMP}" AND (NOT earlySeen OR NOT tapsSeen))
    message(FATAL_ERROR "${dump}: no line for the crack fill's early leave off (${earlySeen}) "
                        "or its taps off (${tapsSeen}) (${OUT}/d${i}.txt)")
  endif()
  message(STATUS "${dump}: the picture check ran; the fake caught, boxed and saved; the "
                 "baseline reproduces itself: ${selfSame}")
endforeach()
