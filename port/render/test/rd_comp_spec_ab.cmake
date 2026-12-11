# rd_comp_spec_ab: the shadow composites and levels drawn by their own entry
# (port/render/rd_comp_spec.c: sprite_comp_ps, sprite_ps's path for them alone)
# against sprite_ps, byte for byte, on the first fixture the list names (LIST2's at phone and
# p4xl alone)
# (port/render/test/fixtures/lists/comp_spec.txt: fixture names of the repository,
# docs/port/TESTING_FIXTURES.md; a listed fixture that is absent or does not expand to
# its pinned SHA-256 FAILS), expanded into OUT, then
# rd_replay_tool --pass-dump --stats, arm 0 ICO_RD_COMP_SPEC=0 against arm 1
# ICO_RD_COMP_SPEC=1 (ICO_RD_COMP_SPEC=sabotage with -DSABOTAGE=1), at:
#   phone   the PowerVR phone's Resolution Auto (Enhanced 2364x1080, Full height, Full
#           pixel, presented at 2364x1080) under ICO_VK_FAKE_LIMITS=moltenvk with
#           ICO_RD_LATE_PASS=1 (the phone's shape: DATE through the stencil bit, so the
#           composites' DrawCB has no DATE flag);
#   desk    lavapipe's own class, Enhanced 2x at 16:9 (the plain desktop): described, not run;
#   mali    the Mali reporter's class (docs/port/TESTING.md's mali profile: Arm's vendor,
#           Vulkan 1.1 without dynamic state, no destination read, no dual-source
#           blending: the two-pass blend's both passes by sprite_comp_ps_nodual against
#           sprite_ps_nodual) at 1x, presented at 1612x720;
#   msaa    Enhanced 2x under MSAA 4x (the MSAA epoch's draws keep sprite_ps);
#   p4xl    the Pixel 4 XL's Enhanced at its window (3040x1440, full height) under the tile
#           class without the local read (ICO_VK_FAKE_NO_DST=1, as the Adreno 640's driver):
#           DATE by the R8 snapshot, so the shadow composites' DrawCB has DF_DATE and both
#           entries test it in the shader;
#   p4xlnd  the same without dual-source blending (ICO_VK_FAKE_NO_DUAL=1: the two-pass
#           blend's passes by sprite_comp_ps_nodual, DATE by the snapshot in both).
# With -DSABOTAGE=1 (rd_comp_spec_sabotage) the phone's, the Mali's and the p4xl settings
# (the self-test's two arms through the two-pass blend at the Mali's, its DATE band by the
# snapshot at p4xl).  With -DBACKEND=opengles (rd_comp_spec_gles) the phone's setting on
# OpenGL ES 3.2 (llvmpipe) alone, the list's first fixture, the entry the OpenGL library's
# default there (port/render/rd_gl_lean.h): its asserts the phone's (the path ran there).
# A fixture a setting cannot show ("cannot show") is skipped there.
# Per fixture and setting it asserts:
#   - every PNG of --pass-dump the same bytes in both arms (the same set of targets);
#   - the same draws and passes ("stats: N draws, M passes") and the same traffic text;
#   - the same draws of the two forms seen in both arms; arm 0 "stats: comp spec off"
#     with 0 by sprite_comp_ps;
#   - arm 1 at phone, desk and mali "comp spec on (self-test passed" with at most the draws
#     seen by sprite_comp_ps (a draw of the forms with another flag keeps sprite_ps: a UI
#     sprite of the composite's key under DECAL, DATE by the snapshot on the desktop
#     class), at least one at phone on a fixture whose run shows volume draws (its
#     three levels pass the gate: MODULATE with TCC from an RGBA32 target at scale 1, no
#     blend, no depth);
#   - arm 1 at msaa at most seen;
#   - sabotage: arm 1 "off" with its self-test failed and 0 by sprite_comp_ps;
#   - the split line ("stats: comp spec split: D under DATE by the snapshot, J in another
#     command's run"): arm 0 0 and 0; at p4xl and p4xlnd D at least 1 on every fixture whose
#     run shows a DATE snapshot (its composites under DATE by the snapshot by sprite_comp_ps),
#     and over the list D at least 1 there and J at least 1 at p4xl (LIST2's fixtures:
#     fx-vu-3112's list 11 sprites join a run whose owner takes the entry);
#   - the path ran (rd_fixture_require on arm 1 at phone; under the sabotage too): the
#     fixture's declared shadow_volume_draws and comp_spec_seen (draws of the two
#     forms) and, not under the sabotage, its declared comp_spec_taken (draws by
#     sprite_comp_ps) and comp_spec_joined (J of the split line); a list line's own
#     words (rd_fixture_list_props.cmake) join the fixture's declarations, so
#     LIST2's fixtures, made for other families, declare what this test measures
#     there; a fixture whose properties the phone's setting did not check FAILS;
# and over the list, at least one draw by sprite_comp_ps at phone, desk and mali.
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures
# folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<a fixture list>
# [-DLIST2=<a second list, replayed after the first>] -DOUT=<a folder> [-DSABOTAGE=1]
# [-DBACKEND=opengles]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
set(dumps "")
rd_fixture_list("${LIST}" names)
if(LIST2)
  rd_fixture_list("${LIST2}" names2)
  list(APPEND names ${names2})
endif()
# the sabotage twin on the list's first fixture alone: the mutation is the unit's own start-up
# check's, refused the same on every frame (the A/B holds the list)
# the A/B on the list's first fixture (a character's shadow at 21:9: volume draws, DATE by the
# snapshot at p4xl) at every setting and LIST2's at the phone's and p4xl (its join); the list's
# other frames are rd_date_one_ab's, rd_shadow_rects_ab's and rd_sprite_straight_ab's
if(SABOTAGE)
  list(GET names 0 names)
else()
  list(GET names 0 first)
  set(names ${first} ${names2})
endif()
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  rd_fixture_list_props(${name}) # a list line's own properties (lists/comp_spec_join.txt)
  list(APPEND dumps "${d}")
  set(name_${d} "${name}")
endforeach()
list(LENGTH dumps ndumps)

set(args_phone --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
set(args_desk --enhanced --aspect 16:9 --resolution 2x)
set(args_mali --resolution 1x --present 1612x720)
set(args_msaa --enhanced --resolution 2x --aa msaa4 --present 1280x720)
set(env_phone ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_LATE_PASS=1)
set(env_desk "")
set(env_mali ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_API=1.1
             ICO_VK_FAKE_NO_DUAL=1 ICO_VK_FAKE_NO_VERTEX_STORES=1 ICO_VK_FAKE_NO_DST=1
             ICO_VK_FAKE_NO_DYNAMIC=1)
set(env_msaa "")
set(args_p4xl --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
set(args_p4xlnd ${args_p4xl})
set(env_p4xl ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(env_p4xlnd ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1)
set(args_gles ${args_phone})
set(env_gles ICO_RHI_BACKEND=opengles ICO_GL_EXPECT_CONTEXT=es3.2 ICO_RD_LATE_PASS=1)
# the setting whose arm 1 shows the path ran (the fixture's declared quantities)
set(ranAt phone)
if("${BACKEND}" STREQUAL "opengles")
  set(settings gles)
  set(needTaken gles)
  set(ranAt gles)
  set(ranQuantities shadow_volume_draws comp_spec_seen comp_spec_taken)
  set(arm1 ICO_RD_COMP_SPEC=1)
elseif(SABOTAGE)
  set(settings phone mali p4xl)
  set(needTaken "")
  set(ranQuantities shadow_volume_draws comp_spec_seen)
  set(arm1 ICO_RD_COMP_SPEC=sabotage)
else()
  # desk (lavapipe's own class at 2x 16:9) not run: no DATE flag and dual-source blending, the
  # unit's path at phone; the scale above 1x is msaa's and p4xl's
  set(settings phone mali msaa p4xl p4xlnd)
  set(needTaken phone mali p4xl p4xlnd)
  set(ranQuantities shadow_volume_draws comp_spec_seen comp_spec_taken comp_spec_joined)
  set(arm1 ICO_RD_COMP_SPEC=1)
endif()
set(arm0 ICO_RD_COMP_SPEC=0)

# (the output's semicolons read as commas: the list separator replaced)
set(specRe "stats: comp spec (on|off) \\(self-test ([^)]*)\\): ([0-9]+) composites and levels by sprite_comp_ps of ([0-9]+)[;,]")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(splitRe "stats: comp spec split: ([0-9]+) under DATE by the snapshot, ([0-9]+) in another command's run")
set(trafficRe "stats: traffic: (colour [0-9.]+ MB loaded [0-9.]+ MB stored, depth and stencil [0-9.]+/[0-9.]+ MB loaded/stored, [0-9.]+ MB cleared)")
foreach(s IN LISTS settings)
  set(seen_${s} 0)
  set(taken_${s} 0)
  set(dated_${s} 0)
  set(joined_${s} 0)
endforeach()
set(compared 0)

set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  foreach(s IN LISTS settings)
    if(index GREATER 1 AND NOT s STREQUAL "phone" AND NOT s STREQUAL "p4xl")
      continue()
    endif()
    set(skipped FALSE)
    foreach(arm 0 1)
      # no start-up check of the table: the unit's own is the tool's (ICO_RD_COMP_SPEC asks)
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
        message(STATUS "${dump} ${s}: skipped (the setting cannot show it)")
        set(skipped TRUE)
        break()
      endif()
      set(out_${arm} "${out}")
      string(REPLACE ";" "," flat "${out}")
      if(NOT rc EQUAL 0 OR NOT flat MATCHES "${specRe}")
        message(SEND_ERROR "${dump} ${s} arm ${arm}: exit ${rc}, no comp spec line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${specRe}" m "${flat}")
      set(word_${arm} "${CMAKE_MATCH_1}")
      set(test_${arm} "${CMAKE_MATCH_2}")
      set(taken_${arm} "${CMAKE_MATCH_3}")
      set(seen_${arm} "${CMAKE_MATCH_4}")
      set(draws_${arm} -1)
      set(passes_${arm} -1)
      if(flat MATCHES "${drawsRe}")
        set(draws_${arm} "${CMAKE_MATCH_1}")
        set(passes_${arm} "${CMAKE_MATCH_2}")
      endif()
      set(traffic_${arm} "")
      if(flat MATCHES "${trafficRe}")
        set(traffic_${arm} "${CMAKE_MATCH_1}")
      endif()
      if(NOT flat MATCHES "${splitRe}")
        message(SEND_ERROR "${dump} ${s} arm ${arm}: no comp spec split line:\n${out}")
        math(EXPR failures "${failures} + 1")
        set(dated_${arm} -1)
        set(joined_${arm} -1)
      else()
        set(dated_${arm} "${CMAKE_MATCH_1}")
        set(joined_${arm} "${CMAKE_MATCH_2}")
      endif()
    endforeach()
    if(skipped)
      continue()
    endif()
    set(tag "${dump} ${s}")
    if(NOT word_0 STREQUAL "off" OR NOT taken_0 EQUAL 0 OR NOT dated_0 EQUAL 0 OR NOT joined_0 EQUAL 0)
      message(SEND_ERROR "${tag}: arm 0 (${arm0}) says ${word_0} with ${taken_0} draws by sprite_comp_ps (${dated_0} under DATE by the snapshot, ${joined_0} in another command's run)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT SABOTAGE AND (s STREQUAL "p4xl" OR s STREQUAL "p4xlnd"))
      # DATE by the snapshot: the composites under it taken where the run took a snapshot
      rd_fixture_quantity(date_snapshots "${out_1}" snaps)
      if("${snaps}" GREATER 0 AND dated_1 LESS 1)
        message(SEND_ERROR "${tag}: ${snaps} DATE snapshots and no draw under DATE by the snapshot by sprite_comp_ps (the shadow composites take the entry there)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(SABOTAGE)
      if(NOT word_1 STREQUAL "off" OR NOT taken_1 EQUAL 0 OR NOT test_1 MATCHES "^failed at texel")
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) with ${taken_1} draws by sprite_comp_ps (want off, failed at texel, 0)")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(s STREQUAL "msaa")
      if(taken_1 GREATER seen_1)
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) ${taken_1} of ${seen_1} draws by sprite_comp_ps")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      if(NOT word_1 STREQUAL "on" OR NOT test_1 MATCHES "^passed" OR taken_1 GREATER seen_1)
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) with ${taken_1} of ${seen_1} draws by sprite_comp_ps (want on, passed, at most every one)")
        math(EXPR failures "${failures} + 1")
      endif()
      rd_fixture_quantity(shadow_volume_draws "${out_1}" volumeDraws)
      if(s STREQUAL ranAt AND "${volumeDraws}" GREATER 0 AND taken_1 EQUAL 0)
        message(SEND_ERROR "${tag}: ${volumeDraws} volume draws and no draw by sprite_comp_ps at the phone's setting (its levels pass the gate)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    # the path ran: the fixture's volume draws, the two forms' draws, the entry taken
    if(s STREQUAL ranAt)
      rd_fixture_require(${name_${dump}} "${out_1}" ${ranQuantities})
      set(required_${dump} TRUE)
    endif()
    if(NOT seen_0 EQUAL seen_1 OR NOT draws_0 EQUAL draws_1 OR NOT passes_0 EQUAL passes_1 OR draws_0 LESS 0)
      message(SEND_ERROR "${tag}: draws of the forms seen ${seen_0}/${seen_1}, draws ${draws_0}/${draws_1}, passes ${passes_0}/${passes_1} (arm 0/arm 1: want equal)")
      math(EXPR failures "${failures} + 1")
    endif()
    if("${traffic_0}" STREQUAL "" OR NOT "${traffic_0}" STREQUAL "${traffic_1}")
      message(SEND_ERROR "${tag}: traffic \"${traffic_0}\" against \"${traffic_1}\" (want equal)")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR seen_${s} "${seen_${s}} + ${seen_1}")
    math(EXPR taken_${s} "${taken_${s}} + ${taken_1}")
    if(dated_1 GREATER 0)
      math(EXPR dated_${s} "${dated_${s}} + ${dated_1}")
    endif()
    if(joined_1 GREATER 0)
      math(EXPR joined_${s} "${joined_${s}} + ${joined_1}")
    endif()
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
      else()
        math(EXPR compared "${compared} + 1")
      endif()
    endforeach()
    # the arms' folders hold 2364x1080 PNGs: kept only where something failed
    if(failures EQUAL 0)
      file(REMOVE_RECURSE "${d0}" "${d1}")
    endif()
    message(STATUS "${tag}: ${np} targets, ${seen_1} composite and level draws seen, ${taken_1} by sprite_comp_ps (${dated_1} under DATE by the snapshot, ${joined_1} in another command's run)")
  endforeach()
endforeach()
foreach(s IN LISTS settings)
  message(STATUS "rd_comp_spec_ab ${s}: ${taken_${s}} of ${seen_${s}} composite and level draws by sprite_comp_ps over ${ndumps} fixtures")
endforeach()
foreach(s IN LISTS needTaken)
  if(taken_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no draw by sprite_comp_ps over the list (the shadow fixtures draw levels)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(NOT SABOTAGE AND NOT "${BACKEND}" STREQUAL "opengles")
  foreach(s p4xl p4xlnd)
    message(STATUS "rd_comp_spec_ab ${s}: ${dated_${s}} under DATE by the snapshot, ${joined_${s}} in another command's run")
    if(dated_${s} LESS 1)
      message(SEND_ERROR "${s}: no composite under DATE by the snapshot by sprite_comp_ps over the list")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  if(joined_p4xl LESS 1)
    message(SEND_ERROR "p4xl: no draw of the forms in another command's run over the list (LIST2's fixtures: fx-vu-3112's list 11 sprites)")
    math(EXPR failures "${failures} + 1")
  endif()
endif()
foreach(dump IN LISTS dumps)
  if(NOT required_${dump})
    message(SEND_ERROR "${name_${dump}}: its properties were never checked (the phone's setting could not show it): a fixture this test cannot measure is no test")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(compared EQUAL 0)
  message(SEND_ERROR "rd_comp_spec_ab: no target compared over ${ndumps} fixtures")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_comp_spec_ab: ${failures} failures over ${ndumps} fixtures")
endif()
message(STATUS "rd_comp_spec_ab: ${compared} targets the same bytes over ${ndumps} fixtures")
