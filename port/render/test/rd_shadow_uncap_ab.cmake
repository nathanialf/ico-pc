# rd_shadow_uncap_ab: the shadow levels at the scene's scale above the cap of 3 (rd_shadowres.h
# RD_SR_LEVEL_CAP; port/render/rd_shadowres.c rd__shadow_fine_uncapped), the rc bench's priced
# candidate (rd_bench.h RD_BENCH_S_SHADOW_UNCAP) and the tests' ICO_RD_SHADOW_FINE=uncap, never a
# default, on the fixtures of -DLIST (port/render/test/fixtures/lists/shadow_uncap.txt) at:
#   phone  the PowerVR phone's setting (ICO_VK_FAKE_LIMITS=moltenvk, 2364x1080 Full height and
#          Full pixel: 4.10 x 2.41 texels a GS pixel, levels at 5 x 3);
#   p4xl   the Pixel 4 XL's (ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1, Enhanced
#          3040x1440 Full height: 5.28 x 3.21 on a 576-wide frame, levels at 7 x 5).
# Each fixture and setting, rd_replay_tool DUMP - --pass-dump DIR --stats:
#   1. the default: the cap in force: "0 shadows at the scene's scale", one refused for the
#      scale, the log's "above the cap of 3" line (the release's shadow, unchanged);
#   2. ICO_RD_SHADOW_FINE=uncap: "1 shadows at the scene's scale", none at the PS2's size, the
#      log's "at the scene's scale above the cap of 3" line naming the levels' scale (above 3 on
#      an axis; the setting's expectation, 5x3 and 7x5, printed beside it) and the size line
#      naming the same, more passes than 1, and SCENE.png not the default's bytes (the picture
#      changes: priced);
#   3. the levels themselves against the CPU reference (rd_replay_tool --fine-check with the
#      cap lifted, the tent in one pass and the step from the stencil, as rd_shadow_fine_ab's
#      check 3b): "fine check: 3 levels, 0 step texels outside the rule, 0 tent texels not the
#      reference's: ok" (the picture's check: the scaled levels are the reference's at this
#      scale too);
#   4. (phone, the first fixture) the rc bench's candidates (--bench 1 --bench-candidates):
#      every variant ran and the row "the shadow levels at the scene's scale above the cap of 3"
#      is among them (offered where the frame's count is above the cap).
# The path ran: rd_fixture_require on run 2 (shadow_levels, shadow_level_texels).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
set(env_phone ICO_VK_FAKE_LIMITS=moltenvk)
set(args_phone --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
set(levels_phone 5x3)
set(env_p4xl ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(args_p4xl --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
set(levels_p4xl 7x5)
set(settings phone p4xl)
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(fineRe "stats: shadow levels: ([0-9]+) shadows at the scene's scale, ([0-9]+) passes, ([0-9]+) at the PS2's size")
set(capRe "shadow levels: the PS2's sizes: the scene at [0-9.]+x[0-9.]+ texels a GS pixel, above the cap of 3")
set(uncapRe "shadow levels: at the scene's scale above the cap of 3: the scene at [0-9.]+x[0-9.]+ texels a GS pixel, levels at ([0-9]+x[0-9]+)")
set(sizeRe "shadow levels: at the scene's scale: SHADOW0 [0-9]+x[0-9]+, SHADOW1 [0-9]+x[0-9]+, SHADOW2 [0-9]+x[0-9]+ \\(([0-9.]+)x([0-9.]+) texels a GS pixel\\)")
set(fineOkRe "fine check: 3 levels, 0 step texels outside the rule, 0 tent texels not the reference's: ok")
set(row "the shadow levels at the scene's scale above the cap of 3")
set(failures 0)
set(first TRUE)
set(benched FALSE)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${name})
  foreach(s IN LISTS settings)
    set(tag "${name}-${s}")
    foreach(arm capped uncapped)
      set(sw "")
      if(arm STREQUAL "uncapped")
        set(sw ICO_RD_SHADOW_FINE=uncap)
      endif()
      file(MAKE_DIRECTORY "${OUT}/${tag}/${arm}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${s}} ${sw}
                              "${TOOL}" "${dump}" - --pass-dump "${OUT}/${tag}/${arm}" --stats
                              ${args_${s}}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(first AND rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      set(first FALSE)
      string(REPLACE ";" "," flat "${out}")
      string(REPLACE ";" "," eflat "${err}")
      if(NOT rc EQUAL 0 OR NOT flat MATCHES "${drawsRe}" OR NOT flat MATCHES "${fineRe}")
        message(SEND_ERROR "${tag} ${arm}: exit ${rc}, or no draws or shadow levels line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(ok_${arm} FALSE)
        continue()
      endif()
      set(ok_${arm} TRUE)
      string(REGEX MATCH "${drawsRe}" m "${flat}")
      set(passes_${arm} "${CMAKE_MATCH_2}")
      string(REGEX MATCH "${fineRe}" m "${flat}")
      set(chains_${arm} "${CMAKE_MATCH_1}")
      set(refused_${arm} "${CMAKE_MATCH_3}")
      set(out_${arm} "${out}")
      set(err_${arm} "${eflat}")
    endforeach()
    if(NOT ok_capped OR NOT ok_uncapped)
      continue()
    endif()
    # 1. the default: the cap
    if(NOT chains_capped EQUAL 0 OR NOT refused_capped EQUAL 1 OR NOT err_capped MATCHES "${capRe}")
      message(SEND_ERROR "${tag}: the default drew ${chains_capped} shadows at the scene's scale "
                         "and refused ${refused_capped} (want 0 and 1, the cap's line)")
      math(EXPR failures "${failures} + 1")
    endif()
    # 2. the cap lifted
    rd_fixture_require(${name} "${out_uncapped}" shadow_levels shadow_level_texels)
    set(lv "")
    if(err_uncapped MATCHES "${uncapRe}")
      set(lv "${CMAKE_MATCH_1}")
    endif()
    set(sz "")
    if(err_uncapped MATCHES "${sizeRe}")
      set(sz "${CMAKE_MATCH_1}x${CMAKE_MATCH_2}")
    endif()
    message(STATUS "${tag}: capped ${passes_capped} passes; uncapped ${passes_uncapped} passes, "
                   "${chains_uncapped} shadows at the scene's scale, levels ${lv} (size line ${sz})")
    # the levels' scale above the cap on an axis (the setting's expectation printed, the
    # size line and the cap's line agreeing are what is held)
    set(above FALSE)
    if(lv MATCHES "^([0-9]+)x([0-9]+)$" AND (CMAKE_MATCH_1 GREATER 3 OR CMAKE_MATCH_2 GREATER 3))
      set(above TRUE)
    endif()
    if(NOT lv STREQUAL "${levels_${s}}")
      message(STATUS "${tag}: levels at ${lv}, the expectation from the setting ${levels_${s}}")
    endif()
    if(NOT chains_uncapped EQUAL 1 OR NOT refused_uncapped EQUAL 0 OR NOT above OR
       NOT sz STREQUAL "${lv}" OR NOT passes_uncapped GREATER passes_capped)
      message(SEND_ERROR "${tag}: the cap lifted drew ${chains_uncapped} shadows at the scene's "
                         "scale (1), refused ${refused_uncapped} (0), levels '${lv}' (above 3 "
                         "on an axis) and size line '${sz}' (the same), ${passes_uncapped} passes "
                         "against ${passes_capped} (more)")
      math(EXPR failures "${failures} + 1")
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files
                            "${OUT}/${tag}/capped/SCENE.png" "${OUT}/${tag}/uncapped/SCENE.png"
                    RESULT_VARIABLE same)
    if(same EQUAL 0 OR NOT EXISTS "${OUT}/${tag}/uncapped/SCENE.png")
      message(SEND_ERROR "${tag}: SCENE.png the same bytes with the cap lifted (or not written)")
      math(EXPR failures "${failures} + 1")
    endif()
    # 3. the levels against the CPU reference
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${s}} ICO_RD_SHADOW_FINE=uncap
                            ICO_RD_SHADOW_COUNT_FORM=stencil ICO_RD_SHADOW_FINE_TENT=1
                            "${TOOL}" "${dump}" "${OUT}/${tag}-finecheck.png" --fine-check
                            ${args_${s}}
                    RESULT_VARIABLE frc OUTPUT_VARIABLE fout ERROR_VARIABLE ferr)
    string(REPLACE ";" "," fflat "${fout}")
    string(REGEX MATCHALL "fine check: [^\n]*" flines "${fflat}")
    foreach(fl IN LISTS flines)
      message(STATUS "${tag}: ${fl}")
    endforeach()
    if(NOT frc EQUAL 0 OR NOT fflat MATCHES "${fineOkRe}")
      message(SEND_ERROR "${tag}: the levels above the cap are not the CPU reference's (exit "
                         "${frc}):\n${fout}\n${ferr}")
      math(EXPR failures "${failures} + 1")
    endif()
    # 4. the bench's row (once)
    if(s STREQUAL "phone" AND NOT benched)
      set(benched TRUE)
      file(MAKE_DIRECTORY "${OUT}/bench")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${s}}
                              "${TOOL}" "${dump}" "${OUT}/${tag}-bench.png" ${args_${s}} --bench 1
                              --bench-candidates "${OUT}/bench"
                      RESULT_VARIABLE brc OUTPUT_VARIABLE bout ERROR_VARIABLE berr)
      file(WRITE "${OUT}/${tag}-bench.txt" "${bout}\n--- stderr ---\n${berr}")
      string(FIND "${bout}" "${row}" at)
      if(NOT brc EQUAL 0 OR NOT bout MATCHES "bench: done; every variant ran: ([0-9]+) of ([0-9]+)")
        message(SEND_ERROR "${tag}: the bench's run exited ${brc} or did not finish (${OUT}/${tag}-bench.txt)")
        math(EXPR failures "${failures} + 1")
      elseif(NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_2 OR at LESS 0)
        message(SEND_ERROR "${tag}: ${CMAKE_MATCH_1} of ${CMAKE_MATCH_2} variants ran, the row "
                           "'${row}' found at ${at} (${OUT}/${tag}-bench.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
  endforeach()
endforeach()
if(NOT benched)
  message(SEND_ERROR "the bench's row was not run (no fixture at the phone's setting)")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_shadow_uncap_ab: ${failures} failures")
endif()
