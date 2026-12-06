# rd_fog_one_ab and rd_fog_one_sabotage: the fog in one pass (port/render/rd_fog_one.c,
# rd_fog_one.h; rd_fog_path.c's tile-based order) on every fixture of the list
# (port/render/test/fixtures/lists/fog_one.txt: committed frames with no art,
# docs/port/TESTING_FIXTURES.md), rd_replay_tool --game-selftests --pass-dump --stats at the
# Pixel 4 XL's setting (its Enhanced at its window, 3040x1440, full height, under the tile
# fakes without the local read: ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1, as
# rd_mblur_spec_ab's p4xl) with ICO_RD_VU_PREPASS=0 and ICO_RD_FOG_EARLY=0 in every arm: fog early
# (rd_fog_early.c, on by default since v0.12.1, and the fog's depth read in place, rd_fog_ro.c,
# which rides it) draws the fog inside SCENE's open pass, where the fill has no pass of its own:
# doFog hands rd__fog_fill_take fe != RD_FE_NONE as another path (rd_replay.c), so with it on the
# fill's self-test frame finds its fog on that path and says "not applicable" and no fog takes the
# fill.  The arms below are the fog's own pass, the fill's subject.
# rd_fog_one_ab, three arms a fixture:
#   0  ICO_RD_FOG_TILER=0 ICO_RD_FOG_FILL=0: the tile-based order with the copy first (before;
#      the word gives that order on any device: lavapipe under these fakes has no tile row,
#      RhiLimits.tiler false, and its own order is in place first)
#   1  no ICO_RD_FOG_TILER, no ICO_RD_FOG_FILL (an inherited one taken out): the build's
#      default, the depth read in place first and the crack fill off
#   2  ICO_RD_FOG_FILL=bench: and the crack fill in the fog's own pass, drawn as the rc bench's
#      row draws it (behind its self-test's case without a draw after the fog: the case with one
#      refuses the form on every device, rd_fog_one.c, so ICO_RD_FOG_FILL=1 would draw nothing)
# and asserts:
#   - arm 0's fog self-test took the copy ("fog: depth path copy (self-test: copy ok"), arm 1's
#     and arm 2's the in-place read ("fog: depth path inplace (self-test: inplace ok"), and the
#     stats line's depth path the same (the path ran);
#   - arm 1 every PNG of --pass-dump the same bytes as arm 0's (the same set of targets), the same
#     draws, at most as many passes;
#   - arm 2's "stats: fog fill on (self-test passed" or "(self-test failed with a draw after the
#     fog" (its first case passed, the second refused it) with every fog seen drawn with the fill
#     in its pass (at least one a fixture: the path ran), arms 0 and 1 "off" with none;
#   - the fill off by default: arm 1's log says it is off by the build's default ("fog fill: the
#     crack fill as the first draw of the fog's own pass ...: off (a release's default: off" or
#     a release candidate's), and its stats line "off" with none drawn (above);
#   - arm 2 against arm 1 and the gate (rd_fog_one.h RD_FOG_FILL_GATE_*, read from the header;
#     tools/png_dirs_diff.py --gate), at most as many passes.  The gate is not loosened, and it is
#     held per fixture by the list line's outside:p4xl:LEVELS:WIDE:FAILING word
#     (rd_fixture_list_props.cmake rd_fixture_gate_outside): a fixture without one must hold the
#     gate; a fixture with one is where the form is outside it, the reason the fill is off by
#     default (on fx-phone-4657 a crack the fill coloured before lists 4-6 that a later draw
#     blends over, rd_fog_one.h), and must stay outside it within the recorded bound (the
#     largest channel difference, the most wide pixels in an image, the images failing, as
#     measured and cited in the list): worse fails, and within the gate fails too, telling the
#     author to take the word off (the fixture then holds) and to reconsider the default.  A
#     self-test that passed where the picture is outside the gate is an error of its own (its
#     case with a draw after the fog must refuse there);
# rd_fog_one_sabotage (-DSABOTAGE=1), three arms a fixture:
#   0  ICO_RD_FOG_TILER=0 ICO_RD_FOG_FILL=0 (the copy)
#   1  ICO_RD_FOG_SABOTAGE=inplace ICO_RD_FOG_FILL=0: the in-place reads give 0, so the fog's
#      self-test must refuse it ("fog: depth path copy (self-test: inplace fail") and the
#      picture is arm 0's byte for byte
#   2  ICO_RD_FOG_FILL=sabotage: fog_crack_ps's shift left out in its own self-test, which
#      must refuse ("stats: fog fill off (self-test failed at texel", none drawn so) and the
#      picture is arm 0's byte for byte (the in-place read, the fill in its own pass)
# PRESENT is the tool's second replay in a fresh context, which runs --game-selftests again
# (rd_replay_tool.c), so its fog takes the path and the fill the first context's self-tests took.
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures' folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
# -DHEADER=<rd_fog_one.h> -DPYTHON=<python3> -DDIFF=<tools/png_dirs_diff.py> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
rd_fixture_list("${LIST}" names)
list(LENGTH names ndumps)

# the gate's numbers from the header (one place for them)
file(READ "${HEADER}" header)
set(gate "")
foreach(word LEVELS WIDE_PPM WIDE_MIN ANY_PPM SHOWN_WIDE)
  if(NOT header MATCHES "#define RD_FOG_FILL_GATE_${word} ([0-9]+)u")
    message(FATAL_ERROR "RD_FOG_FILL_GATE_${word} not in ${HEADER}")
  endif()
  list(APPEND gate "${CMAKE_MATCH_1}")
endforeach()

set(common ICO_RD_VU_PREPASS=0 ICO_RD_FOG_EARLY=0 ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(args --game-selftests --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
if(SABOTAGE)
  set(arm0 ICO_RD_FOG_TILER=0 ICO_RD_FOG_FILL=0)
  set(arm1 ICO_RD_FOG_SABOTAGE=inplace ICO_RD_FOG_FILL=0)
  set(arm2 ICO_RD_FOG_FILL=sabotage)
  set(path0 copy)
  set(path1 copy)
  set(path2 inplace)
  set(selfRe0 "copy ok")
  set(selfRe1 "inplace fail [0-9]+, copy ok")
  set(selfRe2 "inplace ok")
else()
  set(arm0 ICO_RD_FOG_TILER=0 ICO_RD_FOG_FILL=0)
  # the build's default: no word (an inherited one taken out)
  set(arm1 --unset=ICO_RD_FOG_TILER --unset=ICO_RD_FOG_FILL)
  set(arm2 ICO_RD_FOG_FILL=bench)
  set(path0 copy)
  set(path1 inplace)
  set(path2 inplace)
  set(selfRe0 "copy ok")
  set(selfRe1 "inplace ok")
  set(selfRe2 "inplace ok")
endif()

# (the output's semicolons read as commas: the list separator replaced)
set(fillRe "stats: fog fill (on|off) \\(self-test ([^)]*)\\): ([0-9]+) fogs with the crack fill in their pass of ([0-9]+)[;,][^\n]*fog depth path ([a-z]+)")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(taken 0)

foreach(index IN LISTS names)
  rd_fixture_expand(${index} "${OUT}/fixtures" dump)
  set(skipped FALSE)
  foreach(arm 0 1 2)
    set(dir "${OUT}/${index}-${arm}")
    file(REMOVE_RECURSE "${dir}")
    file(MAKE_DIRECTORY "${dir}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${arm${arm}} ${common}
                            "${TOOL}" "${dump}" - --pass-dump "${dir}" --stats ${args}
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(rc EQUAL 77)
      message(STATUS "SKIP: no device: ${err}")
      return()
    endif()
    string(REPLACE ";" "," flat "${out}")
    if(NOT rc EQUAL 0 OR NOT flat MATCHES "${fillRe}")
      message(SEND_ERROR "${index} arm ${arm}: exit ${rc}, no fog fill line:\n${out}\n${err}")
      math(EXPR failures "${failures} + 1")
      set(skipped TRUE)
      break()
    endif()
    string(REGEX MATCH "${fillRe}" m "${flat}")
    set(word_${arm} "${CMAKE_MATCH_1}")
    set(err_${arm} "${err}")
    set(test_${arm} "${CMAKE_MATCH_2}")
    set(taken_${arm} "${CMAKE_MATCH_3}")
    set(seen_${arm} "${CMAKE_MATCH_4}")
    set(statPath_${arm} "${CMAKE_MATCH_5}")
    set(draws_${arm} -1)
    set(passes_${arm} -1)
    if(flat MATCHES "${drawsRe}")
      set(draws_${arm} "${CMAKE_MATCH_1}")
      set(passes_${arm} "${CMAKE_MATCH_2}")
    endif()
    # the fog's self-test took the path the arm asks for (the path ran)
    if(NOT err MATCHES "fog: depth path ${path${arm}} \\(self-test: ${selfRe${arm}}" OR
       NOT statPath_${arm} STREQUAL "${path${arm}}")
      message(SEND_ERROR "${index} arm ${arm} (${arm${arm}}): not the fog's depth path ${path${arm}} with \"${selfRe${arm}}\" (stats: ${statPath_${arm}}):\n${err}")
      math(EXPR failures "${failures} + 1")
    endif()
    if(seen_${arm} LESS 1)
      message(SEND_ERROR "${index} arm ${arm}: no fog seen (the fixture fogs SCENE in list 4)")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  if(skipped)
    continue()
  endif()
  set(tag "${index}")
  # the fog fill's words and counts
  foreach(arm 0 1)
    if(NOT word_${arm} STREQUAL "off" OR NOT taken_${arm} EQUAL 0)
      message(SEND_ERROR "${tag}: arm ${arm} (${arm${arm}}) says fog fill ${word_${arm}} with ${taken_${arm}} (want off, 0)")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  # the fill off by default (rd_fog_one.c stateNote; a release candidate's runs its self-test
  # for the bench's priced row)
  if(NOT SABOTAGE AND NOT err_1 MATCHES "fog fill: the crack fill as the first draw of the fog's own pass [^\n]*: off \\((a release's default: off|a release candidate's default: off, its self-test run for the bench's priced row)")
    message(SEND_ERROR "${tag}: arm 1 (${arm1}) does not say the fill is off by the build's default:\n${err_1}")
    math(EXPR failures "${failures} + 1")
  endif()
  if(SABOTAGE)
    if(NOT word_2 STREQUAL "off" OR NOT taken_2 EQUAL 0 OR NOT test_2 MATCHES "^failed at texel")
      message(SEND_ERROR "${tag}: arm 2 (${arm2}) says fog fill ${word_2} (self-test ${test_2}) with ${taken_2} (want off, failed at texel, 0)")
      math(EXPR failures "${failures} + 1")
    endif()
  else()
    if(NOT word_2 STREQUAL "on" OR NOT test_2 MATCHES "^(passed|failed with a draw after the fog)" OR
       taken_2 LESS 1 OR NOT taken_2 EQUAL seen_2)
      message(SEND_ERROR "${tag}: arm 2 (${arm2}) says fog fill ${word_2} (self-test ${test_2}) with ${taken_2} of ${seen_2} fogs (want on, passed or failed with a draw after the fog only, every one)")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR taken "${taken} + ${taken_2}")
  endif()
  # the targets: arm 1 (and under the sabotage arm 2) against arm 0 byte for byte; arm 2
  # against arm 1 within the gate
  set(exactArms 1)
  if(SABOTAGE)
    set(exactArms 1 2)
  endif()
  set(d0 "${OUT}/${index}-0")
  file(GLOB pngs0 RELATIVE "${d0}" "${d0}/*.png")
  list(SORT pngs0)
  list(LENGTH pngs0 np)
  foreach(arm IN LISTS exactArms)
    set(da "${OUT}/${index}-${arm}")
    file(GLOB pngsA RELATIVE "${da}" "${da}/*.png")
    list(SORT pngsA)
    if(np EQUAL 0 OR NOT "${pngs0}" STREQUAL "${pngsA}")
      message(SEND_ERROR "${tag}: arm ${arm}'s targets differ from arm 0's or none: ${pngsA} against ${pngs0}")
      math(EXPR failures "${failures} + 1")
    endif()
    foreach(png IN LISTS pngs0)
      if(NOT EXISTS "${da}/${png}")
        continue()
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${d0}/${png}" "${da}/${png}"
                      RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${tag}: ${png} differs (${arm0} against ${arm${arm}})")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
    if(NOT draws_0 EQUAL draws_${arm} OR passes_${arm} GREATER passes_0 OR draws_0 LESS 0)
      message(SEND_ERROR "${tag}: draws ${draws_0}/${draws_${arm}}, passes ${passes_0}/${passes_${arm}} (arm 0/arm ${arm}: the same draws, at most as many passes)")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  if(NOT SABOTAGE)
    execute_process(COMMAND "${PYTHON}" -I "${DIFF}" --gate ${gate} "${OUT}/${index}-1"
                            "${OUT}/${index}-2"
                    RESULT_VARIABLE drc OUTPUT_VARIABLE diff ERROR_VARIABLE derr)
    string(REGEX MATCH "png_dirs_diff: gate [^\n]*" diffLine "${diff}")
    rd_fixture_gate_outside(${index} p4xl "${drc}" "${diff}" gstate gerr)
    message(STATUS "${tag}: the fill in the fog's pass against its own pass: ${gstate}: ${diffLine}")
    if(NOT gerr STREQUAL "")
      message(SEND_ERROR "${tag}: ${gerr} (the gate ${gate}, the fill in the fog's pass against its own pass; self-test ${test_2}):\n${diff}${derr}")
      math(EXPR failures "${failures} + 1")
    elseif(gstate STREQUAL "outside")
      message(STATUS "${tag}: outside the gate within its recorded bound, the reason the fill is off by default")
    endif()
    if(NOT drc EQUAL 0 AND test_2 MATCHES "^passed")
      message(SEND_ERROR "${tag}: the fill's self-test passed where the picture is outside the gate (its case with a draw after the fog must refuse there)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(passes_2 GREATER passes_1)
      message(SEND_ERROR "${tag}: passes ${passes_1}/${passes_2} (arm 1/arm 2: at most as many)")
      math(EXPR failures "${failures} + 1")
    endif()
  endif()
  message(STATUS "${tag}: ${np} targets; passes ${passes_0}/${passes_1}/${passes_2}, draws ${draws_0}/${draws_1}/${draws_2}; fog fill ${taken_2} of ${seen_2}")
endforeach()
if(NOT SABOTAGE AND taken EQUAL 0)
  message(SEND_ERROR "no fog drew the fill in its pass over the list")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_fog_one_ab: ${failures} failures over ${ndumps} fixtures")
endif()
