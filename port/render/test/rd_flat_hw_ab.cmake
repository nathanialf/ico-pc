# rd_flat_hw_ab: untextured screen draws (the pause menu's dim) drawn by their own entry
# (port/render/rd_flat_hw.c, sprite_flat_ps: sprite_ps's untextured path alone) against sprite_ps,
# byte for byte, on every fixture of the list (port/render/test/fixtures/lists/flat_hw.txt: paused
# frames with no art, docs/port/TESTING_FIXTURES.md), rd_replay_tool --pass-dump --stats, arm 0
# ICO_RD_FLAT_HW=0 against arm 1 ICO_RD_FLAT_HW=1 (ICO_RD_FLAT_HW=sabotage with -DSABOTAGE=1),
# at:
#   p4xl    the Pixel 4 XL's Enhanced at its window (3040x1440, full height) under the tile
#           class's fakes (ICO_VK_FAKE_LIMITS=moltenvk);
#   orig    Original 4:3 at 1x, half height;
#   desk2x  Enhanced 2x at 4:3, full height, lavapipe's own class;
#   nodual  the Pixel 4 XL's setting with no dual-source blending (ICO_VK_FAKE_NO_DUAL=1: the
#           _nodual entry through the two-pass blend's passes, the dim a colour pass and an alpha
#           pass, each a draw seen and taken);
#   nofold  the Pixel 4 XL's setting with the fades fold off (ICO_RD_FADES_FOLD=0: list 11's last
#           sprites drawn, the letterbox's bars among them, unblended at FIX 0x80 or LERP FIX
#           below it, each with its Z write: the flat entry's second form, flat_hw_ext; the tail's
#           dead depth off, ICO_RD_TAIL_DEPTH=0, as a release draws it).
# With -DSABOTAGE=1 (rd_flat_hw_sabotage) the Pixel 4 XL's setting and nodual: the self-test
# itself catches the sabotage (FBA on its twin arm's first band: every stored alpha differs in the
# readback), so arm 1 is off for the run with "failed at texel" and the replay's targets are arm
# 0's bytes.
# Per fixture and setting it asserts:
#   - every PNG of --pass-dump the same bytes in both arms (the same set of targets);
#   - the same draws and passes ("stats: N draws, M passes");
#   - arm 0's "stats: flat hw off" with 0 untextured screen draws by sprite_flat_ps;
#   - arm 1's "flat hw on (self-test passed" with at least one untextured draw by it and none more
#     than seen (a draw of another key's form stays on sprite_ps and is counted as seen);
#   - sabotage: arm 1 "off" with its self-test failed and 0 draws by it;
#   - the path ran: at the Pixel 4 XL's setting arm 1 shows the untextured draws the fixture
#     declares (flat_hw_seen) and, without the sabotage, the ones by sprite_flat_ps
#     (flat_hw_taken); at nofold the second form's (flat_hw_ext); a fixture no setting ran fails;
# and over the list, at least one untextured draw seen at every setting and, without the
# sabotage, drawn by sprite_flat_ps, and at nofold at least one of the second form.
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
set(env_p4xl ICO_VK_FAKE_LIMITS=moltenvk)
set(env_orig "")
set(env_desk2x "")
set(env_nodual ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DUAL=1)
set(args_nofold ${args_p4xl})
# (the tail's dead depth off: an rc build's default would turn the bars' Z write off as dead,
# rd_tail_depth.c, so the key would be the first form; a release keeps the write)
set(env_nofold ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_FADES_FOLD=0 ICO_RD_TAIL_DEPTH=0)
if(SABOTAGE)
  set(settings p4xl nodual)
else()
  set(settings p4xl orig desk2x nodual nofold)
endif()
set(needSeen ${settings})
set(arm0 ICO_RD_FLAT_HW=0)
if(SABOTAGE)
  set(arm1 ICO_RD_FLAT_HW=sabotage)
else()
  set(arm1 ICO_RD_FLAT_HW=1)
endif()

# (the output's semicolons read as commas: the list separator replaced)
# (the self-test's words greedily within the line: a failure's words name a case, no bracket)
set(specRe "stats: flat hw (on|off) \\(self-test ([^\n]*)\\): ([0-9]+) untextured screen draws by sprite_flat_ps of ([0-9]+), ([0-9]+) of them with a Z write or a part mask[;,]")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
foreach(s IN LISTS settings)
  set(seen_${s} 0)
  set(taken_${s} 0)
  set(ext_${s} 0)
endforeach()

foreach(index IN LISTS names)
  rd_fixture_expand(${index} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${index})
  set(checked FALSE)
  foreach(s IN LISTS settings)
    set(skipped FALSE)
    foreach(arm 0 1)
      set(env ${env_${s}} ${arm${arm}})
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
        message(SEND_ERROR "${index} ${s} arm ${arm}: exit ${rc}, no flat hw line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${specRe}" m "${flat}")
      set(word_${arm} "${CMAKE_MATCH_1}")
      set(test_${arm} "${CMAKE_MATCH_2}")
      set(taken_${arm} "${CMAKE_MATCH_3}")
      set(seen_${arm} "${CMAKE_MATCH_4}")
      set(ext_${arm} "${CMAKE_MATCH_5}")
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
    # the path ran: the untextured draws the fixture declares, and the ones by sprite_flat_ps
    if(s STREQUAL "p4xl")
      if(SABOTAGE)
        rd_fixture_require(${index} "${out_1}" flat_hw_seen)
      else()
        rd_fixture_require(${index} "${out_1}" flat_hw_seen flat_hw_taken)
      endif()
    endif()
    if(s STREQUAL "nofold")
      # (flat_hw_seen beside it: every fixture declares one of the two)
      rd_fixture_require(${index} "${out_1}" flat_hw_seen flat_hw_ext)
    endif()
    set(checked TRUE)
    # the words and the counts
    if(NOT ext_0 EQUAL 0 OR ext_1 GREATER taken_1)
      message(SEND_ERROR "${tag}: second-form draws ${ext_0}/${ext_1} (arm 0 none, arm 1 at most its ${taken_1})")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT word_0 STREQUAL "off" OR NOT taken_0 EQUAL 0)
      message(SEND_ERROR "${tag}: arm 0 (${arm0}) says ${word_0} with ${taken_0} untextured screen draws by sprite_flat_ps")
      math(EXPR failures "${failures} + 1")
    endif()
    if(SABOTAGE)
      if(NOT word_1 STREQUAL "off" OR NOT taken_1 EQUAL 0)
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} with ${taken_1} untextured screen draws by sprite_flat_ps (want off, 0)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(SABOTAGE AND NOT test_1 MATCHES "^failed at texel")
        message(SEND_ERROR "${tag}: the sabotaged self-test says \"${test_1}\" (want failed at texel)")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      if(NOT word_1 STREQUAL "on" OR NOT test_1 MATCHES "^passed" OR taken_1 GREATER seen_1 OR taken_1 LESS 1)
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) with ${taken_1} of ${seen_1} untextured screen draws by sprite_flat_ps (want on, passed, at least one)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(NOT seen_0 EQUAL seen_1 OR NOT draws_0 EQUAL draws_1 OR NOT passes_0 EQUAL passes_1 OR draws_0 LESS 0)
      message(SEND_ERROR "${tag}: untextured draws seen ${seen_0}/${seen_1}, draws ${draws_0}/${draws_1}, passes ${passes_0}/${passes_1} (arm 0/arm 1: want equal)")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR seen_${s} "${seen_${s}} + ${seen_1}")
    math(EXPR taken_${s} "${taken_${s}} + ${taken_1}")
    math(EXPR ext_${s} "${ext_${s}} + ${ext_1}")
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
    message(STATUS "${tag}: ${np} targets, ${seen_1} untextured draws seen, ${taken_1} by sprite_flat_ps")
  endforeach()
  if(NOT checked)
    message(SEND_ERROR "${index}: no setting ran it (each drawn narrower than its aspect)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
foreach(s IN LISTS needSeen)
  message(STATUS "rd_flat_hw_ab ${s}: ${taken_${s}} of ${seen_${s}} untextured screen draws by sprite_flat_ps over ${ndumps} fixtures")
  if(seen_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no untextured screen draw seen over the list")
    math(EXPR failures "${failures} + 1")
  endif()
  if(NOT SABOTAGE AND taken_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no untextured screen draw drawn by sprite_flat_ps over the list")
    math(EXPR failures "${failures} + 1")
  endif()
  if(s STREQUAL "nofold" AND ext_${s} EQUAL 0)
    message(SEND_ERROR "nofold: no draw of the second form (a Z write or a part mask) over the list")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_flat_hw_ab: ${failures} failures over ${ndumps} fixtures")
endif()
