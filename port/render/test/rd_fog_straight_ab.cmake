# rd_fog_straight_ab: the fog drawn by its own entry fog_straight_ps (port/render/rd_fog_straight.c,
# port/shaders/fog_straight.hlsl) against fog_lut_ps, byte for byte, on every fixture of the list
# (port/render/test/fixtures/lists/fog_straight.txt), rd_replay_tool --pass-dump --stats, arm 0
# ICO_RD_FOG_STRAIGHT=0 against arm 1 ICO_RD_FOG_STRAIGHT=1 (=sabotage with -DSABOTAGE=1; the tool
# runs the entry's self-test only where the word is set), --repeat 2 in both arms (the stats from the
# second replay: the run's first fogged replay takes the fog's probe, drawn as at 1x, the table read
# at its entries (rd_fog_path.c rd__fog_exact), which the entry's gate refuses; and arm 1's
# self-test replays come before the frame's, so a first replay would count the targets' first
# clears in arm 0 alone), at:
#   p4xl    the Pixel 4 XL's Enhanced window (3040x1440, full height) under the tile class's fakes
#           without the local read (ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1, as on the phone);
#   desk3x  Enhanced 3x at 4:3, full height (lavapipe's desktop class);
#   nodual  the Pixel 4 XL's setting without dual-source blending (p4xl's fakes and
#           ICO_VK_FAKE_NO_DUAL=1: the fog in place, its colour and alpha passes,
#           fog_lut_ps_nodual against fog_straight_ps_nodual);
#   ndlocal the same without dual-source blending but with the local read (lavapipe's, no
#           ICO_VK_FAKE_NO_DST), the first fixture alone: the tile class's fog takes its depth
#           path local (fog_lut_local_ps_nodual), which has no form of the entry, so its
#           self-test says "not run: the fog's depth path is local" before making or drawing
#           anything, none drawn by it, no fog_lut_ps key seen, the fog drawn by the local read;
#   mali    the same setting on the Mali reporter's class (docs/port/TESTING.md's mali fakes)
#           with the one-pass blend on in both arms (ICO_RD_ONEPASS=plain): the fog's pair in
#           one pass, its carry by fog_straight_ps_nodual.
# With -DSABOTAGE=1, p4xl and nodual (its alpha pass reads FBA, which the sabotage turns; the
# one-pass carry does not read it, so not mali).  Per fixture and setting: every PNG the same bytes; the same draws
# and passes; the same fogs seen; arm 0 off with none drawn by the entry; arm 1 on and passed with
# none more than seen (sabotage: off, failed at texel with the entry drawn in the self-test's
# second replay, so the check caught the entry's wrong bytes, and none drawn by it in play);
# where the self-test did not pass, none drawn by it.  Over the list, without the sabotage, at
# least one fog drawn by the entry at the Pixel 4 XL's setting and at nodual (the path ran), and
# ndlocal checked.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures' folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
rd_fixture_list("${LIST}" names)
# the list's first fixture alone (the merge check's time budget: every setting's path is the
# frame's fog command, one state on every committed fixture, so the other frames repeat it; they
# stay listed for a by-hand run with -DALL=1)
if(NOT ALL)
  list(GET names 0 names)
endif()
list(LENGTH names ndumps)

set(args_p4xl --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
set(args_desk3x --enhanced --resolution 3x --aspect 1.3333 --full-height --present 1920x1440)
set(args_nodual ${args_p4xl})
set(env_p4xl ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(env_desk3x "")
# (with the local read the fog's path is local: ndlocal below.  Before 1b8ae56d2 a device without
# dual-source blending was never offered the local read, so nodual drew in place without
# ICO_VK_FAKE_NO_DST; since then it takes the local path as the tile class does with the feature)
set(env_nodual ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1)
set(args_ndlocal ${args_p4xl})
set(env_ndlocal ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DUAL=1)
set(args_mali ${args_p4xl})
set(env_mali ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_API=1.1
             ICO_VK_FAKE_NO_DUAL=1 ICO_VK_FAKE_NO_VERTEX_STORES=1 ICO_VK_FAKE_NO_DST=1
             ICO_VK_FAKE_NO_DYNAMIC=1 ICO_RD_ONEPASS=plain)
set(opsRe "stats: one-pass screen draws: [0-9]+ of [0-9]+ screen draws' pairs and ([0-9]+) of ([0-9]+) fog pairs in one pass")
set(takenNd 0)
set(takenMali 0)
set(fogOneMali 0)
if(SABOTAGE)
  set(settings p4xl nodual)
  set(arm1 ICO_RD_FOG_STRAIGHT=sabotage)
else()
  set(settings p4xl desk3x nodual mali ndlocal)
  set(arm1 ICO_RD_FOG_STRAIGHT=1)
  # -DSETTINGS (names split by spaces): the settings this run replays, so the suite runs p4xl and
  # desk3x in rd_fog_straight_ab, nodual and ndlocal in rd_fog_straight_ab_nd and mali in
  # rd_fog_straight_ab_mali (each under two minutes on lavapipe, the merge check's budget); each
  # path-ran requirement below holds where its setting ran
  if(SETTINGS)
    string(REPLACE " " ";" settings "${SETTINGS}")
  endif()
endif()
foreach(s p4xl nodual mali ndlocal)
  list(FIND settings ${s} at)
  set(ran_${s} TRUE)
  if(at EQUAL -1)
    set(ran_${s} FALSE)
  endif()
endforeach()
set(ndlocalChecked FALSE)
set(arm0 ICO_RD_FOG_STRAIGHT=0)
# both arms run the fog straight's start-up check and the ones it runs inside or beside (the
# lamps', inside which the table's later checks run, and the one-pass blend's for mali's pairs)
# alone: every other unit's check skipped and its unit off in both arms alike
# (ICO_RD_CHECKS_ONLY, docs/port/TESTING.md)
set(only "ICO_RD_CHECKS_ONLY=lamps,one-pass blend,one-pass screen,fog straight")

# (the output's semicolons read as commas: the list separator replaced)
# (the self-test's words greedily within the line: one such line, its words name no bracket)
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(fstRe "stats: fog straight (on|off) \\(self-test ([^\n]*)\\): ([0-9]+) of ([0-9]+) fogs by fog_straight_ps")
set(takenP4xl 0)
set(localRe "fog local draws ([0-9]+) \\(fog path local\\)")
list(GET names 0 firstName)

foreach(index IN LISTS names)
  rd_fixture_expand(${index} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${index})
  set(checked FALSE)
  foreach(s IN LISTS settings)
    if(s STREQUAL "ndlocal" AND NOT index STREQUAL firstName)
      continue() # a device property, not a fixture's: one fixture
    endif()
    set(skipped FALSE)
    foreach(arm 0 1)
      set(dir "${OUT}/${index}-${s}-${arm}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${s}} ${arm${arm}} "${only}"
                              "${TOOL}" "${dump}" - --pass-dump "${dir}" --stats --repeat 2
                              ${args_${s}}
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
      file(WRITE "${dir}.txt" "${out}\n--- stderr ---\n${err}")
      if(NOT rc EQUAL 0)
        message(SEND_ERROR "${index} ${s} arm ${arm}: exit ${rc} (${dir}.txt)")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      if(NOT flat MATCHES "${fstRe}")
        message(SEND_ERROR "${index} ${s} arm ${arm}: no fog straight line (${dir}.txt)")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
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
      set(fogOne_${arm} 0)
      if(flat MATCHES "${opsRe}")
        set(fogOne_${arm} "${CMAKE_MATCH_1}")
      endif()
      set(log_${arm} "${out}${err}")
    endforeach()
    if(skipped)
      continue()
    endif()
    set(checked TRUE)
    set(tag "${index} ${s}")
    if(NOT draws_0 EQUAL draws_1 OR NOT passes_0 EQUAL passes_1 OR draws_0 LESS 0)
      message(SEND_ERROR "${tag}: draws ${draws_0}/${draws_1}, passes ${passes_0}/${passes_1} (arm 0/arm 1: want the same)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT seen_0 EQUAL seen_1)
      message(SEND_ERROR "${tag}: fogs seen ${seen_0}/${seen_1} (want the same)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT word_0 STREQUAL "off" OR NOT taken_0 EQUAL 0)
      message(SEND_ERROR "${tag}: arm 0 (${arm0}) says ${word_0} with ${taken_0} by the entry (want off, 0)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(s STREQUAL "ndlocal")
      # the local path: nothing of the entry there, said before anything is made or drawn
      set(localDraws 0)
      if(log_1 MATCHES "${localRe}")
        set(localDraws "${CMAKE_MATCH_1}")
      endif()
      if(NOT word_1 STREQUAL "off" OR NOT taken_1 EQUAL 0 OR NOT seen_1 EQUAL 0 OR
         NOT test_1 MATCHES "^not run: the fog's depth path is local" OR localDraws EQUAL 0)
        message(SEND_ERROR "${tag}: arm 1 says ${word_1} (self-test ${test_1}) with ${taken_1} of ${seen_1} by the entry, ${localDraws} fog local draws (want off, not run: the fog's depth path is local, 0 of 0, the fog by the local read)")
        math(EXPR failures "${failures} + 1")
      endif()
      string(FIND "${log_1}" "off, nothing of it on the fog's depth path" offLine)
      if(offLine LESS 0)
        message(SEND_ERROR "${tag}: no state line 'off, nothing of it on the fog's depth path' (${OUT}/${index}-${s}-1.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
      set(ndlocalChecked TRUE)
    elseif(SABOTAGE)
      # caught, not silenced: the self-test's second replay drew the entry (its words count the
      # draws) and its bytes differed
      set(sabDrawn 0)
      if(test_1 MATCHES "^failed at texel [0-9]+ of the band: [0-9A-F]+ for [0-9A-F]+, ([0-9]+) fog draws by fog_straight_ps")
        set(sabDrawn "${CMAKE_MATCH_1}")
      endif()
      if(NOT word_1 STREQUAL "off" OR NOT taken_1 EQUAL 0 OR sabDrawn EQUAL 0)
        message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (self-test ${test_1}) with ${taken_1} by the entry (want off, failed at texel with the entry drawn in the self-test, 0 in play)")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(test_1 MATCHES "^passed")
      if(NOT word_1 STREQUAL "on" OR taken_1 GREATER seen_1)
        message(SEND_ERROR "${tag}: arm 1 says ${word_1} (self-test ${test_1}) with ${taken_1} of ${seen_1} by the entry (want on, none more than seen)")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(NOT taken_1 EQUAL 0)
      message(SEND_ERROR "${tag}: self-test ${test_1}, yet ${taken_1} by the entry")
      math(EXPR failures "${failures} + 1")
    else()
      message(STATUS "${tag}: its self-test ${test_1}: none by the entry")
    endif()
    if(s STREQUAL "p4xl")
      math(EXPR takenP4xl "${takenP4xl} + ${taken_1}")
    elseif(s STREQUAL "nodual")
      math(EXPR takenNd "${takenNd} + ${taken_1}")
    elseif(s STREQUAL "mali")
      math(EXPR takenMali "${takenMali} + ${taken_1}")
      math(EXPR fogOneMali "${fogOneMali} + ${fogOne_1}")
    endif()
    if(NOT SABOTAGE AND (s STREQUAL "nodual" OR s STREQUAL "mali" OR s STREQUAL "ndlocal"))
      # the state line names the no-dual form (a release log of such a device)
      string(FIND "${log_1}" "no dual-source blending: fog_straight_ps_nodual in place of" ndLine)
      if(ndLine LESS 0)
        message(SEND_ERROR "${tag}: no state line naming fog_straight_ps_nodual (${OUT}/${index}-${s}-1.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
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
      endif()
    endforeach()
    message(STATUS "${tag}: ${np} targets; ${taken_1} of ${seen_1} fogs by fog_straight_ps")
  endforeach()
  if(NOT checked)
    message(SEND_ERROR "${index}: no setting ran it (each drawn narrower than its aspect)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
message(STATUS "rd_fog_straight_ab: ${takenP4xl} fogs by fog_straight_ps at the Pixel 4 XL's setting over ${ndumps} fixtures")
if(NOT SABOTAGE AND ran_p4xl AND takenP4xl EQUAL 0)
  message(SEND_ERROR "no fog drawn by fog_straight_ps at the Pixel 4 XL's setting over the list (the path did not run)")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT SABOTAGE AND ran_nodual AND takenNd EQUAL 0)
  message(SEND_ERROR "no fog pass drawn by fog_straight_ps_nodual without dual-source blending over the list (the path did not run)")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT SABOTAGE AND ran_ndlocal AND NOT ndlocalChecked)
  message(SEND_ERROR "ndlocal: not checked (${firstName} skipped there)")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT SABOTAGE AND ran_mali AND (takenMali EQUAL 0 OR fogOneMali EQUAL 0))
  message(SEND_ERROR "the mali setting: ${takenMali} fog passes by fog_straight_ps_nodual, ${fogOneMali} fog pairs in one pass over the list (want both above 0: the carry by the entry)")
  math(EXPR failures "${failures} + 1")
endif()
message(STATUS "rd_fog_straight_ab: without dual-source blending ${takenNd} fog passes by fog_straight_ps_nodual; the mali setting ${takenMali}, ${fogOneMali} fog pairs in one pass")
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_fog_straight_ab: ${failures} failures over ${ndumps} fixtures")
endif()
