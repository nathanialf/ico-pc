# rd_mblur_spec_ab: the motion blur drawn by its own entry (port/render/rd_mblur_spec.c,
# fx_mblur_ps: fx_sprite_ps without the above-1x kernel, the fades fold, DATE and the alpha test)
# and the swap's pass without its colour load (rd_replay.c blurSwapTarget) against fx_sprite_ps
# with the load, byte for byte, on every fixture of the list (port/render/test/fixtures/lists/
# mblur_spec.txt: committed frames with no art, docs/port/TESTING_FIXTURES.md), rd_replay_tool
# --pass-dump --stats, arm 0 ICO_RD_MBLUR_SPEC=0 ICO_RD_SWAP_LOAD=1 against arm 1
# ICO_RD_MBLUR_SPEC=1 (ICO_RD_MBLUR_SPEC=sabotage with -DSABOTAGE=1), at:
#   p4xl    the Pixel 4 XL's Enhanced at its window (3040x1440, full height) under the tile
#           class's fakes (ICO_VK_FAKE_LIMITS=moltenvk) without the local read
#           (ICO_VK_FAKE_NO_DST=1): the Adreno 640's driver has none ("local read no", "fx local
#           read off" in its log), so its motion blur reads SCENE's snapshot through
#           doBlurSpriteDraw, the path fx_mblur_ps takes.  With lavapipe's local read the tile
#           class turns the profile's fxDstLocal on and rd_fx_plan.c draws the motion blur in the
#           open pass by fx_local_ps (its local form), which never reaches the entry;
#   orig    Original 4:3 at 1x, half height;
#   desk2x  Enhanced 2x at 4:3, full height;
#   nodual  the Pixel 4 XL's setting with no dual-source blending (ICO_VK_FAKE_NO_DUAL=1).
# orig and desk2x keep lavapipe's desktop class, whose SCENE and DISPLAY have the RGBA8_UINT
# view: arm 0 draws the motion blur by fx_sprite_u_ps there, arm 1 by fx_mblur_ps through the
# UNORM views (rd_replay.c doBlurSpriteDraw: the twin not taken where the entry is on), so the
# same bytes across the two views are asserted too.  With -DSABOTAGE=1 (rd_mblur_spec_sabotage)
# the Pixel 4 XL's setting alone.
# Per fixture and setting it asserts:
#   - every PNG of --pass-dump the same bytes in both arms (the same set of targets);
#   - the same draws and passes ("stats: N draws, M passes");
#   - arm 0's "stats: mblur spec off" with 0 motion blurs by fx_mblur_ps;
#   - arm 1's "mblur spec on (self-test passed" with every motion blur seen drawn by it;
#   - sabotage: arm 1 "off" with its self-test failed and 0 motion blurs by it;
#   - the path ran: at the Pixel 4 XL's setting arm 1 shows the motion blurs the fixture
#     declares (mblur_spec_seen) and, without the sabotage, the ones by fx_mblur_ps
#     (mblur_spec_taken); a fixture no setting ran fails;
# and over the list, at least one motion blur seen at every setting and, without the sabotage,
# drawn by fx_mblur_ps.
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures'
# folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
# [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
rd_fixture_list("${LIST}" names)
list(LENGTH names ndumps)

set(args_p4xl --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
set(args_orig --aspect 4:3)
set(args_desk2x --enhanced --resolution 2x --aspect 1.3333 --full-height --present 1280x960)
set(args_nodual ${args_p4xl})
set(env_p4xl ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(env_orig "")
set(env_desk2x "")
set(env_nodual ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1)
if(SABOTAGE)
  set(settings p4xl)
else()
  set(settings p4xl orig desk2x nodual)
endif()
set(needSeen ${settings})
# the motion blur's straight-line entry (rd_fx_straight.c, on in a release candidate) held off in
# both arms: it takes only fx_mblur_ps's draws, so on arm 1 alone it would split the motion blur
# into its inside and the rects beside it (up to four draws more); its own A/B is
# rd_fx_straight_ab
set(held ICO_RD_FX_STRAIGHT=0)
set(arm0 ICO_RD_MBLUR_SPEC=0 ICO_RD_SWAP_LOAD=1)
if(SABOTAGE)
  set(arm1 ICO_RD_MBLUR_SPEC=sabotage)
else()
  set(arm1 ICO_RD_MBLUR_SPEC=1)
endif()

# (the output's semicolons read as commas: the list separator replaced)
set(specRe "stats: mblur spec (on|off) \\(self-test ([^)]*)\\): ([0-9]+) motion blurs by fx_mblur_ps of ([0-9]+)[;,]")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
foreach(s IN LISTS settings)
  set(seen_${s} 0)
  set(taken_${s} 0)
endforeach()

foreach(index IN LISTS names)
  rd_fixture_expand(${index} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${index})
  set(checked FALSE)
  foreach(s IN LISTS settings)
    set(skipped FALSE)
    foreach(arm 0 1)
      set(env ${env_${s}} ${held} ${arm${arm}})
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
        message(SEND_ERROR "${index} ${s} arm ${arm}: exit ${rc}, no mblur spec line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${specRe}" m "${flat}")
      set(word_${arm} "${CMAKE_MATCH_1}")
      set(test_${arm} "${CMAKE_MATCH_2}")
      set(taken_${arm} "${CMAKE_MATCH_3}")
      set(seen_${arm} "${CMAKE_MATCH_4}")
      set(out_${arm} "${out}")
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
    # the path ran: the motion blurs the fixture declares, and the ones by fx_mblur_ps
    if(s STREQUAL "p4xl")
      if(SABOTAGE)
        rd_fixture_require(${index} "${out_1}" mblur_spec_seen)
      else()
        rd_fixture_require(${index} "${out_1}" mblur_spec_seen mblur_spec_taken)
      endif()
    endif()
    set(checked TRUE)
    # the words and the counts
    if(NOT word_0 STREQUAL "off" OR NOT taken_0 EQUAL 0)
      message(SEND_ERROR "${tag}: arm 0 (${arm0}) says ${word_0} with ${taken_0} motion blurs by fx_mblur_ps")
      math(EXPR failures "${failures} + 1")
    endif()
    if(SABOTAGE)
      if(NOT word_1 STREQUAL "off" OR NOT taken_1 EQUAL 0)
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} with ${taken_1} motion blurs by fx_mblur_ps (want off, 0)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(SABOTAGE AND NOT test_1 MATCHES "^failed at texel")
        message(SEND_ERROR "${tag}: the sabotaged self-test says \"${test_1}\" (want failed at texel)")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      if(NOT word_1 STREQUAL "on" OR NOT test_1 MATCHES "^passed" OR NOT taken_1 EQUAL seen_1)
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) with ${taken_1} of ${seen_1} motion blurs by fx_mblur_ps (want on, passed, every one)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(NOT seen_0 EQUAL seen_1 OR NOT draws_0 EQUAL draws_1 OR NOT passes_0 EQUAL passes_1 OR draws_0 LESS 0)
      message(SEND_ERROR "${tag}: motion blurs seen ${seen_0}/${seen_1}, draws ${draws_0}/${draws_1}, passes ${passes_0}/${passes_1} (arm 0/arm 1: want equal)")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR seen_${s} "${seen_${s}} + ${seen_1}")
    math(EXPR taken_${s} "${taken_${s}} + ${taken_1}")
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
    message(STATUS "${tag}: ${np} targets, ${seen_1} motion blurs seen, ${taken_1} by fx_mblur_ps")
  endforeach()
  if(NOT checked)
    message(SEND_ERROR "${index}: no setting ran it (each drawn narrower than its aspect)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
foreach(s IN LISTS needSeen)
  message(STATUS "rd_mblur_spec_ab ${s}: ${taken_${s}} of ${seen_${s}} motion blurs by fx_mblur_ps over ${ndumps} fixtures")
  if(seen_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no motion blur seen over the list")
    math(EXPR failures "${failures} + 1")
  endif()
  if(NOT SABOTAGE AND taken_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no motion blur drawn by fx_mblur_ps over the list")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_mblur_spec_ab: ${failures} failures over ${ndumps} fixtures")
endif()
