# rd_const_spec_ab: the constant fold's alpha alone drawn by its own entry (port/render/
# rd_const_spec.c, fx_const_ps: fx_sprite_ps's coverage test and colour alone) against
# fx_sprite_ps, byte for byte, on every fixture of the list (port/render/test/fixtures/lists/
# const_spec.txt: committed frames with no art, docs/port/TESTING_FIXTURES.md), rd_replay_tool
# --pass-dump --stats with ICO_RD_VU_PREPASS=0, arm 0 ICO_RD_CONST_SPEC=0 against arm 1
# ICO_RD_CONST_SPEC=1 (ICO_RD_CONST_SPEC=sabotage with -DSABOTAGE=1), at:
#   mali    the Mali-G52's setting (TESTING.md's mali profile: Original at 1x, half height,
#           presented at 1612x720; the reporter's), the aura's paste split by the band's
#           snapshot in both arms (ICO_RD_AURA_PASTE=band, ICO_RD_UINT_VIEW=0: lavapipe keeps
#           the desktop class under the vendor fake, rd_aura_paste_ab.cmake's note), so its
#           rows proven alpha 0 are the alpha alone;
#   phone   the PowerVR phone's Resolution Auto (ICO_VK_FAKE_LIMITS=moltenvk: the split by the
#           local read).
# Per fixture and setting it asserts:
#   - every PNG of --pass-dump the same bytes in both arms (the same set of targets): the
#     alpha the sprite writes reaches SCENE's dump at the paste, and the feedback read and
#     the reduction read it after;
#   - the same draws and passes ("stats: N draws, M passes");
#   - arm 0's "stats: const spec off" with 0 sprites by fx_const_ps;
#   - arm 1's "const spec on (self-test passed" with every alpha alone seen drawn by it (one
#     the gate refuses fails here: the constant fold's are all of the form);
#   - sabotage: arm 1 "off" with its self-test failed at a texel and 0 by it (the mutation
#     caught: the sabotage changes the alpha the self-test's draw stores, which the colour
#     mask writes and the readback holds);
#   - the path ran: at the setting its list line names (the word mali, else phone) arm 1
#     shows the fixture's declared const_spec_seen and, without the sabotage,
#     const_spec_taken; a fixture no setting ran fails;
# and over the list, at least one alpha alone seen at every setting and, without the
# sabotage, drawn by fx_const_ps.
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

set(common ICO_RD_VU_PREPASS=0)
set(args_mali --resolution 1x --present 1612x720)
set(env_mali ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_API=1.1
             ICO_VK_FAKE_NO_DUAL=1 ICO_VK_FAKE_NO_VERTEX_STORES=1 ICO_VK_FAKE_NO_DST=1
             ICO_VK_FAKE_NO_DYNAMIC=1 ICO_RD_UINT_VIEW=0 ICO_RD_AURA_PASTE=band)
set(args_phone --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
set(env_phone ICO_VK_FAKE_LIMITS=moltenvk)
set(settings mali phone)
# the glow's straight-line entries (rd_glow_straight.c, on in a release candidate) held off in
# both arms: they take only the spec entries' draws (fx_paste_ps, fx_mask_ps, fx_const_ps), so on
# arm 1 alone they would split a sprite into its inside and the rects beside it (more draws); their
# own A/B is rd_glow_straight_ab
set(held ICO_RD_GLOW_STRAIGHT=0)
set(arm0 ICO_RD_CONST_SPEC=0)
if(SABOTAGE)
  set(arm1 ICO_RD_CONST_SPEC=sabotage)
else()
  set(arm1 ICO_RD_CONST_SPEC=1)
endif()

# (the output's semicolons read as commas: the list separator replaced)
set(specRe "stats: const spec (on|off) \\(self-test ([^)]*)\\): ([0-9]+) alpha-alone sprites by fx_const_ps of ([0-9]+)[;,]")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
foreach(s IN LISTS settings)
  set(seen_${s} 0)
  set(taken_${s} 0)
endforeach()

foreach(index IN LISTS names)
  rd_fixture_expand(${index} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${index})
  rd_fixture_list_word(${index} mali atMali)
  if(atMali)
    set(need mali)
  else()
    set(need phone)
  endif()
  set(checked FALSE)
  foreach(s IN LISTS settings)
    set(skipped FALSE)
    foreach(arm 0 1)
      set(env ${common} ${env_${s}} ${held} ${arm${arm}})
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
        message(SEND_ERROR "${index} ${s} arm ${arm}: exit ${rc}, no const spec line:\n${out}\n${err}")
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
    # the path ran: the alpha-alone sprites the fixture declares, and the ones by fx_const_ps
    if(s STREQUAL need)
      if(SABOTAGE)
        rd_fixture_require(${index} "${out_1}" const_spec_seen)
      else()
        rd_fixture_require(${index} "${out_1}" const_spec_seen const_spec_taken)
      endif()
      set(checked TRUE)
    endif()
    # the words and the counts
    if(NOT word_0 STREQUAL "off" OR NOT taken_0 EQUAL 0)
      message(SEND_ERROR "${tag}: arm 0 (${arm0}) says ${word_0} with ${taken_0} sprites by fx_const_ps")
      math(EXPR failures "${failures} + 1")
    endif()
    if(SABOTAGE)
      if(NOT word_1 STREQUAL "off" OR NOT taken_1 EQUAL 0)
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} with ${taken_1} sprites by fx_const_ps (want off, 0)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(NOT test_1 MATCHES "^failed at texel")
        message(SEND_ERROR "${tag}: the sabotaged self-test says \"${test_1}\" (want failed at texel)")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      if(NOT word_1 STREQUAL "on" OR NOT test_1 MATCHES "^passed" OR NOT taken_1 EQUAL seen_1)
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) with ${taken_1} of ${seen_1} alpha-alone sprites by fx_const_ps (want on, passed, every one)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(NOT seen_0 EQUAL seen_1 OR NOT draws_0 EQUAL draws_1 OR NOT passes_0 EQUAL passes_1 OR draws_0 LESS 0)
      message(SEND_ERROR "${tag}: alpha-alone sprites seen ${seen_0}/${seen_1}, draws ${draws_0}/${draws_1}, passes ${passes_0}/${passes_1} (arm 0/arm 1: want equal)")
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
    message(STATUS "${tag}: ${np} targets, ${seen_1} alpha-alone sprites seen, ${taken_1} by fx_const_ps")
  endforeach()
  if(NOT checked)
    message(SEND_ERROR "${index}: its setting (${need}) did not run it (drawn narrower than its aspect)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
foreach(s IN LISTS settings)
  message(STATUS "rd_const_spec_ab ${s}: ${taken_${s}} of ${seen_${s}} alpha-alone sprites by fx_const_ps over ${ndumps} fixtures")
  if(seen_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no alpha alone seen over the list (the aura's paste split)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(NOT SABOTAGE AND taken_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no alpha alone drawn by fx_const_ps over the list")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_const_spec_ab: ${failures} failures over ${ndumps} fixtures")
endif()
