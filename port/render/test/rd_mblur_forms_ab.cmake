# rd_mblur_forms_ab: the motion blur's forms by fx_mblur_forms_ps (port/render/rd_mblur_forms.c;
# docs/port/RENDER_PERF_2.md "The motion blur's forms") against fx_mblur_ps, on every fixture of the
# list (port/render/test/fixtures/lists/mblur_forms.txt: committed frames with the motion blur,
# docs/port/TESTING_FIXTURES.md), rd_replay_tool --pass-dump --stats, at:
#   p4xl    the Pixel 4 XL's Enhanced at its window (3040x1440, full height) under the tile
#           class's fakes without the local read (ICO_VK_FAKE_LIMITS=moltenvk
#           ICO_VK_FAKE_NO_DST=1: the motion blur through its swap and fx_mblur_ps, as there);
#   desk2x  Enhanced 2x at 4:3, full height (lavapipe's desktop class);
#   nodual  the Pixel 4 XL's setting with no dual-source blending (ICO_VK_FAKE_NO_DUAL=1).
# Arms (the tests' words, no config key): 0 every form off (ICO_RD_MBLUR_DIRECT=0
# ICO_RD_MBLUR_TWO=0 ICO_RD_MBLUR_ONE=0: fx_mblur_ps); 1 the direct taps alone; 2 the direct taps
# and the two hardware taps; 3 the direct taps and the one hardware tap.  Per fixture and setting:
#   - the same draws and passes in every arm, the same motion blurs seen;
#   - arm 0: no motion blur by fx_mblur_forms_ps;
#   - arm 1: the direct taps on, their self-test passed, every motion blur fx_mblur_ps took drawn
#     by fx_mblur_forms_ps (the path ran: at least one), every PNG arm 0's bytes;
#   - arm 2: where the two taps' self-test passed, at least one motion blur by them and every PNG
#     arm 0's bytes (their gate is the same bytes); where it failed (a device whose filter is not
#     within 1/32 of a level), none by them and the same bytes;
#   - arm 3: where the one tap's self-test passed, at least one motion blur by it and every PNG
#     within the gate (rd_mblur_forms.h RD_MBF_ONE_GATE_LEVELS levels, tools/png_dirs_diff.py
#     --gate); where it failed, none by it and the same bytes;
# and over the list at every setting at least one motion blur by the direct taps.
# With -DSABOTAGE=1 (rd_mblur_forms_sabotage), the Pixel 4 XL's setting, arms 1 to 3 with that
# form's word sabotage (ICO_RD_MBLUR_DIRECT=sabotage with the others 1; ICO_RD_MBLUR_TWO=sabotage;
# ICO_RD_MBLUR_ONE=sabotage): that form's self-test failed, no motion blur by it, every PNG arm
# 0's bytes.
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures' folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
# -DPYTHON=<python3> -DDIFF=<tools/png_dirs_diff.py> -DHEADER=<rd_mblur_forms.h> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
file(READ "${HEADER}" hdr)
if(NOT hdr MATCHES "#define RD_MBF_ONE_GATE_LEVELS ([0-9]+)u")
  message(FATAL_ERROR "no RD_MBF_ONE_GATE_LEVELS in ${HEADER}")
endif()
set(gate ${CMAKE_MATCH_1} 0 0 1000000)
rd_fixture_list("${LIST}" names)
list(LENGTH names ndumps)

set(args_p4xl --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
set(args_desk2x --enhanced --resolution 2x --aspect 1.3333 --full-height --present 1280x960)
set(args_nodual ${args_p4xl})
set(env_p4xl ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(env_desk2x "")
set(env_nodual ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1)
set(arm0 ICO_RD_MBLUR_DIRECT=0 ICO_RD_MBLUR_TWO=0 ICO_RD_MBLUR_ONE=0)
if(SABOTAGE)
  set(settings p4xl)
  set(arm1 ICO_RD_MBLUR_DIRECT=sabotage ICO_RD_MBLUR_TWO=1 ICO_RD_MBLUR_ONE=1)
  set(arm2 ICO_RD_MBLUR_DIRECT=1 ICO_RD_MBLUR_TWO=sabotage ICO_RD_MBLUR_ONE=0)
  set(arm3 ICO_RD_MBLUR_DIRECT=1 ICO_RD_MBLUR_TWO=0 ICO_RD_MBLUR_ONE=sabotage)
else()
  set(settings p4xl desk2x nodual)
  set(arm1 ICO_RD_MBLUR_DIRECT=1 ICO_RD_MBLUR_TWO=0 ICO_RD_MBLUR_ONE=0)
  set(arm2 ICO_RD_MBLUR_DIRECT=1 ICO_RD_MBLUR_TWO=1 ICO_RD_MBLUR_ONE=0)
  set(arm3 ICO_RD_MBLUR_DIRECT=1 ICO_RD_MBLUR_TWO=0 ICO_RD_MBLUR_ONE=1)
endif()

# (the output's semicolons read as commas; at most nine groups a pattern: CMake keeps
# CMAKE_MATCH_0..9)
set(formsRe "stats: mblur forms direct (on|off) \\(self-test ([^)]*)\\), two taps (on|off) \\(self-test ([^)]*)\\), one tap (on|off) \\(self-test ([^)]*)\\): ([0-9]+) motion blurs by fx_mblur_forms_ps of ([0-9]+)")
set(runRe "by fx_mblur_forms_ps of [0-9]+[;,] the run: ([0-9]+) of ([0-9]+), ([0-9]+) with two taps, ([0-9]+) with one")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
foreach(s IN LISTS settings)
  set(direct_${s} 0)
endforeach()

# every PNG of dir a the same bytes in dir b; ok FALSE where not
function(same_bytes a b tag ok)
  file(GLOB pa RELATIVE "${a}" "${a}/*.png")
  file(GLOB pb RELATIVE "${b}" "${b}/*.png")
  list(SORT pa)
  list(SORT pb)
  list(LENGTH pa np)
  set(r TRUE)
  if(np EQUAL 0 OR NOT "${pa}" STREQUAL "${pb}")
    message(SEND_ERROR "${tag}: the targets written differ or none: ${pa} against ${pb}")
    set(r FALSE)
  endif()
  foreach(png IN LISTS pa)
    if(EXISTS "${b}/${png}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${a}/${png}" "${b}/${png}"
                      RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${tag}: ${png} differs")
        set(r FALSE)
      endif()
    endif()
  endforeach()
  set(${ok} ${r} PARENT_SCOPE)
endfunction()

foreach(index IN LISTS names)
  rd_fixture_expand(${index} "${OUT}/fixtures" dump)
  set(checked FALSE)
  foreach(s IN LISTS settings)
    set(skipped FALSE)
    foreach(arm 0 1 2 3)
      set(dir "${OUT}/${index}-${s}-${arm}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${s}} ${arm${arm}}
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
      file(WRITE "${dir}.txt" "${out}\n--- stderr ---\n${err}")
      if(NOT rc EQUAL 0 OR NOT flat MATCHES "${formsRe}")
        message(SEND_ERROR "${index} ${s} arm ${arm}: exit ${rc}, no mblur forms line (${dir}.txt)")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${formsRe}" m "${flat}")
      set(dw_${arm} "${CMAKE_MATCH_1}")
      set(dt_${arm} "${CMAKE_MATCH_2}")
      set(tw_${arm} "${CMAKE_MATCH_3}")
      set(tt_${arm} "${CMAKE_MATCH_4}")
      set(ow_${arm} "${CMAKE_MATCH_5}")
      set(ot_${arm} "${CMAKE_MATCH_6}")
      set(drawn_${arm} "${CMAKE_MATCH_7}")
      set(seen_${arm} "${CMAKE_MATCH_8}")
      set(two_${arm} -1)
      set(one_${arm} -1)
      if(flat MATCHES "${runRe}")
        set(two_${arm} "${CMAKE_MATCH_3}")
        set(one_${arm} "${CMAKE_MATCH_4}")
      endif()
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
    set(checked TRUE)
    set(tag "${index} ${s}")
    set(d0 "${OUT}/${index}-${s}-0")
    foreach(arm 1 2 3)
      if(NOT draws_${arm} EQUAL draws_0 OR NOT passes_${arm} EQUAL passes_0 OR draws_0 LESS 0 OR
         NOT seen_${arm} EQUAL seen_0)
        message(SEND_ERROR "${tag} arm ${arm}: draws ${draws_${arm}}/${draws_0}, passes ${passes_${arm}}/${passes_0}, seen ${seen_${arm}}/${seen_0} (want arm 0's)")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
    if(NOT drawn_0 EQUAL 0)
      message(SEND_ERROR "${tag} arm 0: ${drawn_0} motion blurs by fx_mblur_forms_ps (want 0)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(SABOTAGE)
      # each form's sabotage: refused, nothing by it, the same bytes
      if(NOT dt_1 MATCHES "^failed at texel" OR NOT drawn_1 EQUAL 0 OR
         NOT tt_2 MATCHES "^failed at texel" OR NOT two_2 EQUAL 0 OR
         NOT ot_3 MATCHES "^failed at texel" OR NOT one_3 EQUAL 0)
        message(SEND_ERROR "${tag}: the sabotaged self-tests say direct \"${dt_1}\" (${drawn_1} drawn), two \"${tt_2}\" (${two_2}), one \"${ot_3}\" (${one_3}) (want failed, none)")
        math(EXPR failures "${failures} + 1")
      endif()
      foreach(arm 1 2 3)
        same_bytes("${d0}" "${OUT}/${index}-${s}-${arm}" "${tag} arm ${arm}" ok)
        if(NOT ok)
          math(EXPR failures "${failures} + 1")
        endif()
      endforeach()
      continue()
    endif()
    # arm 1: the direct taps, every motion blur fx_mblur_ps took
    if(NOT dw_1 STREQUAL "on" OR NOT dt_1 MATCHES "^passed" OR drawn_1 LESS 1 OR
       NOT drawn_1 EQUAL seen_1)
      message(SEND_ERROR "${tag} arm 1: direct ${dw_1} (self-test ${dt_1}), ${drawn_1} of ${seen_1} by fx_mblur_forms_ps (want on, passed, every one, at least one)")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR direct_${s} "${direct_${s}} + ${drawn_1}")
    same_bytes("${d0}" "${OUT}/${index}-${s}-1" "${tag} arm 1" ok)
    if(NOT ok)
      math(EXPR failures "${failures} + 1")
    endif()
    # arm 2: the two taps where their self-test passed, the same bytes either way
    if(tt_2 MATCHES "^passed")
      if(NOT tw_2 STREQUAL "on" OR two_2 LESS 1)
        message(SEND_ERROR "${tag} arm 2: two taps ${tw_2} (self-test ${tt_2}), ${two_2} by them (want on, at least one)")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(NOT two_2 EQUAL 0)
      message(SEND_ERROR "${tag} arm 2: two taps' self-test ${tt_2}, yet ${two_2} by them")
      math(EXPR failures "${failures} + 1")
    endif()
    same_bytes("${d0}" "${OUT}/${index}-${s}-2" "${tag} arm 2" ok)
    if(NOT ok)
      math(EXPR failures "${failures} + 1")
    endif()
    # arm 3: the one tap where its self-test passed, within the gate
    if(ot_3 MATCHES "^passed")
      if(NOT ow_3 STREQUAL "on" OR one_3 LESS 1)
        message(SEND_ERROR "${tag} arm 3: one tap ${ow_3} (self-test ${ot_3}), ${one_3} by it (want on, at least one)")
        math(EXPR failures "${failures} + 1")
      endif()
      execute_process(COMMAND "${PYTHON}" -I "${DIFF}" --gate ${gate} "${d0}"
                              "${OUT}/${index}-${s}-3"
                      RESULT_VARIABLE rc OUTPUT_VARIABLE diff ERROR_VARIABLE derr)
      if(NOT rc EQUAL 0)
        message(SEND_ERROR "${tag} arm 3: outside the gate (${gate}):\n${diff}${derr}")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      if(NOT one_3 EQUAL 0)
        message(SEND_ERROR "${tag} arm 3: one tap's self-test ${ot_3}, yet ${one_3} by it")
        math(EXPR failures "${failures} + 1")
      endif()
      same_bytes("${d0}" "${OUT}/${index}-${s}-3" "${tag} arm 3" ok)
      if(NOT ok)
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    message(STATUS "${tag}: ${seen_0} motion blurs; direct ${drawn_1}; two taps ${two_2} (self-test ${tt_2}); one tap ${one_3} (self-test ${ot_3})")
  endforeach()
  if(NOT checked)
    message(SEND_ERROR "${index}: no setting ran it")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(NOT SABOTAGE)
  foreach(s IN LISTS settings)
    if(direct_${s} EQUAL 0)
      message(SEND_ERROR "${s}: no motion blur by the direct taps over the list")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_mblur_forms_ab: ${failures} failures over ${ndumps} fixtures")
endif()
