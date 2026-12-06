# rd_fog_early_ab: the fog drawn inside SCENE's open pass from a copy of the depth taken where
# SCENE's pass is ended anyway (port/render/rd_fog_early.c) against its own pass, byte for byte,
# on the first fixture of the list (port/render/test/fixtures/lists/fog_early.txt: committed frames
# with no art, docs/port/TESTING_FIXTURES.md), rd_replay_tool --pass-dump --stats, arm 0
# ICO_RD_FOG_EARLY=0 against arm 1 ICO_RD_FOG_EARLY=1 (ICO_RD_FOG_EARLY=sabotage with
# -DSABOTAGE=1), --repeat 2 in both arms (the stats' replay the second: see the passes below),
# at:
#   p4xl    the Pixel 4 XL's Enhanced at its window (3040x1440, full height) under the tile
#           class's fakes without the local read (ICO_VK_FAKE_LIMITS=moltenvk
#           ICO_VK_FAKE_NO_DST=1, the phone's "local read no"): the fog reads the depth in
#           place (lavapipe has no tile row, so the desktop order; the phone's tile-based
#           order reads it in place first too, rd_fog_path.c platformOrder), the held form
#           copying it at the pass's begin all the same;
#   orig    (described, not run) Original 4:3 at 1x, half height, the same fakes (the Mali's class at 1x);
#   desk2x  Enhanced 2x at 4:3, full height, lavapipe's own class with the depth copied
#           (ICO_RD_DEPTH_COPY=1: the desktop's in-place read would keep the fog's pass);
#   nodual  the Pixel 4 XL's setting without dual-source blending (ICO_VK_FAKE_NO_DUAL=1: the
#           fog's LERP as the two-pass blend's pair, both passes with SCENE's depth bound).
# With -DSABOTAGE=1 (rd_fog_early_sabotage) the Pixel 4 XL's setting and nodual: the self-test
# takes its copy before its own frame's depth is drawn, so its readbacks differ and it refuses;
# arm 1 is off for the run with "failed at texel" and the replay is arm 0's.
# Per fixture and setting it asserts:
#   - every PNG of --pass-dump the same bytes in both arms (the same set of targets);
#   - the same draws ("stats: N draws, M passes");
#   - arm 0 "fog early off" with no fog in SCENE's pass;
#   - arm 1 "fog early on (self-test passed" with every fog in SCENE's pass (none as before),
#     and fewer passes than arm 0: at least one a fog held (its own pass) and at most two (and
#     the pass begun again after it where a draw on SCENE's depth followed), at most one a fog
#     drawn here (that pass begun again, saved only where such a draw follows the fog before
#     SCENE's pass ends anyway).  The passes are the second replay's: the run's first fogged
#     replay takes the fog's probe and its first edge read (rd_fog_path.c), each of which ends
#     the pass after the fog to read back, so there arm 1's pass after the fog is begun again
#     as arm 0's is (held 1 fewer, here 0: what the set3 check saw on every fixture);
#   - sabotage: arm 1 "off" with its self-test failed at a texel, no fog in the pass, the same
#     passes;
#   - the path ran: at the Pixel 4 XL's setting arm 1 shows what the fixture declares
#     (fog_early_seen, fog_early_inpass, fog_early_held); a fixture no setting ran fails;
# and over the list, at every setting, at least one fog seen and, without the sabotage, at least
# one drawn held.
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures'
# folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
# [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
rd_fixture_list("${LIST}" names)
# the sabotage twin on the list's first fixture alone: the mutation is the unit's own start-up
# check's, refused the same on every frame (the A/B holds the list)
if(SABOTAGE)
  list(GET names 0 names)
else()
  # the A/B on the list's first fixture (fogs held; the fog's arithmetic is per pixel, the list's
  # other frames are described there)
  list(SUBLIST names 0 1 names)
endif()
list(GET names 0 firstName)
list(LENGTH names ndumps)

# --repeat 2: the probe and the first edge read in the first replay, the stats from the second
set(args_p4xl --enhanced --resolution 3040x1440 --full-height --present 3040x1440 --repeat 2)
set(args_orig --aspect 4:3 --repeat 2)
set(args_desk2x --enhanced --resolution 2x --aspect 1.3333 --full-height --present 1280x960
                --repeat 2)
set(args_nodual ${args_p4xl})
set(env_p4xl ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(env_orig ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(env_desk2x ICO_RD_DEPTH_COPY=1)
set(env_nodual ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1)
if(SABOTAGE)
  set(settings p4xl nodual)
else()
  # orig (Original 4:3 at 1x under the same fakes) not run: the copy and the fog's pass do not
  # depend on the scale; p4xl holds the tile class, desk2x the depth copy, nodual the pair
  set(settings p4xl desk2x nodual)
endif()
# the fog's depth from a copy in both arms (ICO_RD_FOG_RO=0): the read in place has its own test
# (rd_fog_ro_ab.cmake)
set(arm0 ICO_RD_FOG_EARLY=0 ICO_RD_FOG_RO=0)
if(SABOTAGE)
  set(arm1 ICO_RD_FOG_EARLY=sabotage ICO_RD_FOG_RO=0)
else()
  set(arm1 ICO_RD_FOG_EARLY=1 ICO_RD_FOG_RO=0)
endif()

# (the output's semicolons read as commas: the list separator replaced; the self-test's words
# taken greedily within the line, as a failure's words hold a bracket of their own: "(240 differ)")
set(specRe "stats: fog early (on|off) \\(self-test ([^\n]*)\\): ([0-9]+) of ([0-9]+) fogs in SCENE's pass \\(([0-9]+) held, ([0-9]+) with the depth bound after its copy\\), ([0-9]+) as before")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
foreach(s IN LISTS settings)
  set(seen_${s} 0)
  set(held_${s} 0)
endforeach()

foreach(index IN LISTS names)
  rd_fixture_expand(${index} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${index})
  set(checked FALSE)
  foreach(s IN LISTS settings)
    if(NOT s STREQUAL "p4xl" AND NOT index STREQUAL firstName)
      continue()
    endif()
    set(skipped FALSE)
    foreach(arm 0 1)
      # no start-up check of the table: the unit's own is the tool's (ICO_RD_FOG_EARLY asks)
      set(env ${env_${s}} ${arm${arm}} ICO_RD_CHECKS_ONLY=none)
      set(dir "${OUT}/${index}-${s}-${arm}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env}
                              "${TOOL}" "${dump}" - --pass-dump "${dir}" --stats ${args_${s}}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      if(NOT rc EQUAL 0 AND arm EQUAL 0 AND "${err}" MATCHES "cannot show")
        message(STATUS "${index} ${s}: skipped (drawn narrower than the setting's aspect)")
        set(skipped TRUE)
        break()
      endif()
      string(REPLACE ";" "," flat "${out}")
      if(NOT rc EQUAL 0 OR NOT flat MATCHES "${specRe}")
        message(SEND_ERROR "${index} ${s} arm ${arm}: exit ${rc}, no fog early line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${specRe}" m "${flat}")
      set(word_${arm} "${CMAKE_MATCH_1}")
      set(test_${arm} "${CMAKE_MATCH_2}")
      set(inpass_${arm} "${CMAKE_MATCH_3}")
      set(fogs_${arm} "${CMAKE_MATCH_4}")
      set(held_${arm} "${CMAKE_MATCH_5}")
      set(here_${arm} "${CMAKE_MATCH_6}")
      set(kept_${arm} "${CMAKE_MATCH_7}")
      set(out_${arm} "${out}")
      set(flat_${arm} "${flat}")
      set(draws_${arm} -1)
      set(passes_${arm} -1)
      if(flat MATCHES "${drawsRe}")
        set(draws_${arm} "${CMAKE_MATCH_1}")
        set(passes_${arm} "${CMAKE_MATCH_2}")
      endif()
    endforeach()
    if(skipped)
      continue()
    endif()
    set(tag "${index} ${s}")
    # the path ran: what the fixture declares
    if(s STREQUAL "p4xl")
      if(SABOTAGE)
        rd_fixture_require(${index} "${out_1}" fog_early_seen)
      else()
        rd_fixture_require(${index} "${out_1}" fog_early_seen fog_early_inpass fog_early_held)
      endif()
    endif()
    set(checked TRUE)
    if(NOT word_0 STREQUAL "off" OR NOT inpass_0 EQUAL 0)
      message(SEND_ERROR "${tag}: arm 0 (${arm0}) says ${word_0} with ${inpass_0} fogs in SCENE's pass")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT fogs_0 EQUAL fogs_1 OR NOT draws_0 EQUAL draws_1 OR draws_0 LESS 0)
      message(SEND_ERROR "${tag}: fogs ${fogs_0}/${fogs_1}, draws ${draws_0}/${draws_1} (arm 0/arm 1: want equal)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(SABOTAGE)
      if(NOT word_1 STREQUAL "off" OR NOT inpass_1 EQUAL 0 OR NOT test_1 MATCHES "^failed at texel")
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) with ${inpass_1} fogs in SCENE's pass (want off, failed at texel, 0)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(NOT passes_0 EQUAL passes_1)
        message(SEND_ERROR "${tag}: passes ${passes_0}/${passes_1} with the path refused (want equal)")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      # a fog kept as before only where the fog reads the depth in place (FOGONE's tile-based
      # order, rd_fog_one.h) and no pass on SCENE's depth began after its last write
      set(inplace FALSE)
      if(flat_1 MATCHES "as before, the last: the fog reads the depth in place")
        set(inplace TRUE)
      endif()
      if(NOT word_1 STREQUAL "on" OR NOT test_1 MATCHES "^passed" OR (NOT kept_1 EQUAL 0 AND NOT inplace))
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) with ${kept_1} of ${fogs_1} fogs as before (want on, passed, none but in place)")
        math(EXPR failures "${failures} + 1")
      endif()
      # the passes not drawn in the second replay (no probe, no edge read): a held fog its own
      # pass and the pass begun again after it where a draw on SCENE's depth followed, a fog
      # drawn here that pass alone
      math(EXPR least "${held_1}")
      math(EXPR most "${held_1} * 2 + ${here_1}")
      math(EXPR fewer "${passes_0} - ${passes_1}")
      if(inpass_1 GREATER 0 AND (fewer LESS least OR fewer GREATER most))
        message(SEND_ERROR "${tag}: passes ${passes_0} against ${passes_1} (${fewer} fewer) for ${held_1} held and ${here_1} here (want ${least} to ${most} fewer)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    math(EXPR seen_${s} "${seen_${s}} + ${fogs_1}")
    math(EXPR held_${s} "${held_${s}} + ${held_1}")
    # every target byte for byte
    set(d0 "${OUT}/${index}-${s}-0")
    set(d1 "${OUT}/${index}-${s}-1")
    file(GLOB pngs0 RELATIVE "${d0}" "${d0}/*.png")
    file(GLOB pngs1 RELATIVE "${d1}" "${d1}/*.png")
    list(SORT pngs0)
    list(SORT pngs1)
    list(LENGTH pngs0 np)
    if(np EQUAL 0 OR NOT "${pngs0}" STREQUAL "${pngs1}")
      message(SEND_ERROR "${tag}: the targets written differ or none: ${pngs0} against ${pngs1}")
      math(EXPR failures "${failures} + 1")
    endif()
    foreach(png IN LISTS pngs0)
      if(NOT EXISTS "${d1}/${png}")
        continue()
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${d0}/${png}" "${d1}/${png}"
                      RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${tag}: ${png} differs (${arm0} against ${arm1})")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
    message(STATUS "${tag}: ${np} targets, ${fogs_1} fogs, ${held_1} held, ${here_1} here, passes ${passes_0} -> ${passes_1}")
  endforeach()
  if(NOT checked)
    message(SEND_ERROR "${index}: no setting ran it (each drawn narrower than its aspect)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
foreach(s IN LISTS settings)
  message(STATUS "rd_fog_early_ab ${s}: ${held_${s}} of ${seen_${s}} fogs held in SCENE's pass over ${ndumps} fixtures")
  if(seen_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no fog seen over the list")
    math(EXPR failures "${failures} + 1")
  endif()
  if(NOT SABOTAGE AND held_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no fog held in SCENE's pass over the list")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_fog_early_ab: ${failures} failures over ${ndumps} fixtures")
endif()
