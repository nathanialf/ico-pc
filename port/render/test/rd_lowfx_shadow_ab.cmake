# rd_lowfx_shadow_ab, rd_lowfx_shadow_sabotage: the low effects' shadow (port/render/rd_lowfx.c,
# rd_lowfx.h: the shadow levels at the PS2's sizes above 1x, held to a gate against the levels at
# the scene's scale) on the fixtures of -DLIST (port/render/test/fixtures/lists/lowfx_shadow.txt: a
# fixture's name, the --nop spec of its three shadow composites, the one setting it runs at, the
# words its path's run shows; a listed fixture that is absent FAILS), rd_replay_tool --pass-dump
# --stats at:
#   adreno  issue 123's tablet's path (ICO_VK_FAKE_PASS_ROW=qualcomm ICO_RD_VOLUME_FS=1
#           ICO_RD_COMP_SPEC=1), Custom 3x, Full height, Full pixel, presented 3048x2032 (the
#           levels at 3 x 3);
#   msaa    Enhanced 2x under MSAA 4x;
#   owner   the owner's Pixel (ICO_VK_FAKE_LIMITS=moltenvk) at its Resolution window, 2385x1080
#           over the 848-wide frame with Full height (2.8125 x 2.41: the levels at 3 x 3);
#   pixel   the owner's Pixel as a later build ran it: 2364x1080, Full height, Full pixel, the
#           anisotropic filter;
#   tall    848x896 with Full height over the 848-wide frame (1 x 2: the levels at 1 x 3).
# -DMODE=ab (rd_lowfx_shadow_ab), per fixture at its setting, each run --repeat 2 and its stats
# and PNGs the second replay's (the start-up check, where it runs after the tool's start because
# the setting's SCENE size is made then, lands its two replays' draws and passes in the next
# record: 48 passes and 240 to 250 draws more in every held run at msaa, owner, pixel and tall in
# the check of 2026-11-30, none at adreno, whose comp spec and volume self-tests replay after it):
#   1. the path held until its start-up check passes (ICO_RD_LOWFX_SHADOW=held) with lists 4-12
#      left out (SCENE right after list 3): --stats' "low effects: shadow levels at the PS2's
#      sizes on (ICO_RD_LOWFX_SHADOW=held, ...; start-up check passed: ...)", the fixture's
#      declared shadows drawn at the PS2's sizes by it (lowfx_shadows), none at the scene's scale;
#   2. every PNG of that run the bytes of the PS2's sizes' run (ICO_RD_SHADOW_FINE=0, the tests'
#      switch: the path is that form exactly), the same draws and passes;
#   3. the default (the levels at the scene's scale: one shadow, more passes than the path's);
#   4. the gate (port/render/test/lowfx_gate.py --shadow, the numbers read from -DHEADER,
#      rd_lowfx.h): the path's SCENE against the default's, the base the PS2's sizes' run with
#      the composites left out too, at the count's scale the default's size line names; its
#      line printed, its verdict asserted.
# -DMODE=sabotage (rd_lowfx_shadow_sabotage):
#   5. fx-adreno at adreno, the whole frame: ICO_RD_LOWFX_SHADOW=sabotage (the check's low arm's
#      volumes moved RD_LOWFX_SABOTAGE_SHIFT_GS GS pixels) refused: "start-up check failed: the
#      gate failed", some pixels moved, the path off for the run, 0 shadows by it, the log's
#      "off for the run" line, every PNG the default's bytes;
#   6. fx-gate at owner, the whole frame: a start after a lost one (ICO_LOSS_ROW=1) with
#      ICO_RD_LOWFX_SHADOW=held: "off (for this start: the loss ladder", 0 shadows by it, every
#      PNG the bytes of the same start without the word.
# No device: SKIP (77).
# -DTOOL -DFIXTURE_TOOL -DFIXTURES -DFIXTURE_HELPERS -DLIST -DPY -DGATE -DHEADER -DOUT -DMODE
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
cmake_policy(SET CMP0054 NEW)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
rd_fixture_list("${LIST}" names)

set(env_adreno ICO_VK_FAKE_PASS_ROW=qualcomm ICO_RD_VOLUME_FS=1 ICO_RD_COMP_SPEC=1)
set(args_adreno --enhanced --resolution 3x --full-height --full-pixel --present 3048x2032)
set(env_msaa "")
set(args_msaa --enhanced --resolution 2x --aa msaa4 --present 1280x720)
set(env_owner ICO_VK_FAKE_LIMITS=moltenvk)
set(args_owner --enhanced --resolution 2385x1080 --full-height --present 2385x1080)
set(env_pixel ICO_VK_FAKE_LIMITS=moltenvk)
set(args_pixel --enhanced --resolution 2364x1080 --full-height --full-pixel --filter anisotropic
               --present 2364x1080)
set(env_tall "")
set(args_tall --enhanced --resolution 848x896 --full-height --present 1280x720)

set(nopRest "4:0-1000000,5:0-1000000,6:0-1000000,7:0-1000000,8:0-1000000,9:0-1000000,10:0-1000000,11:0-1000000,12:0-1000000")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(fineRe "stats: shadow levels: ([0-9]+) shadows at the scene's scale")
set(lowRe "stats: low effects: shadow levels at the PS2's sizes ([a-z]+) \\(([^\n]*)\\): ([0-9]+) shadows above 1x drawn at the PS2's sizes this replay, the run: ([0-9]+), ([0-9.]+) Mpx")
set(sizeRe "from the count's ([0-9.]+)x([0-9.]+) texels a GS pixel")

# one run: -> ok_<n> draws_<n> passes_<n> chains_<n> lstate_<n> lwords_<n> lnow_<n> lmpx_<n>
# out_<n> err_<n> (the parent's scope)
function(lf_run n dump dir envs)
  set(args ${ARGN})
  file(REMOVE_RECURSE "${dir}")
  file(MAKE_DIRECTORY "${dir}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${envs}
                          "${TOOL}" "${dump}" - --pass-dump "${dir}" --stats ${args}
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  set(out_${n} "${out}" PARENT_SCOPE)
  set(err_${n} "${err}" PARENT_SCOPE)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    set(ok_${n} SKIP PARENT_SCOPE)
    return()
  endif()
  # (the output's semicolons read as commas: the list separator replaced)
  string(REPLACE ";" "," flat "${out}")
  if(NOT rc EQUAL 0 OR NOT flat MATCHES "${drawsRe}" OR NOT flat MATCHES "${fineRe}" OR
     NOT flat MATCHES "${lowRe}")
    message(SEND_ERROR "${dump} ${n}: exit ${rc}, or no draws, shadow levels or low effects "
                       "line:\n${out}\n${err}")
    set(ok_${n} FALSE PARENT_SCOPE)
    return()
  endif()
  string(REGEX MATCH "${drawsRe}" m "${flat}")
  set(draws_${n} "${CMAKE_MATCH_1}" PARENT_SCOPE)
  set(passes_${n} "${CMAKE_MATCH_2}" PARENT_SCOPE)
  string(REGEX MATCH "${fineRe}" m "${flat}")
  set(chains_${n} "${CMAKE_MATCH_1}" PARENT_SCOPE)
  string(REGEX MATCH "${lowRe}" m "${flat}")
  set(lstate_${n} "${CMAKE_MATCH_1}" PARENT_SCOPE)
  set(lwords_${n} "${CMAKE_MATCH_2}" PARENT_SCOPE)
  set(lnow_${n} "${CMAKE_MATCH_3}" PARENT_SCOPE)
  set(lmpx_${n} "${CMAKE_MATCH_5}" PARENT_SCOPE)
  set(ok_${n} TRUE PARENT_SCOPE)
endfunction()

# every PNG of dir a the same bytes in dir b, the same set
function(lf_same what a b)
  file(GLOB pa RELATIVE "${a}" "${a}/*.png")
  file(GLOB pb RELATIVE "${b}" "${b}/*.png")
  list(LENGTH pa na)
  list(LENGTH pb nb)
  if(na EQUAL 0 OR NOT na EQUAL nb)
    message(SEND_ERROR "${what}: ${na} targets written against ${nb}")
    set(lfFail TRUE PARENT_SCOPE)
    return()
  endif()
  foreach(png IN LISTS pa)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${a}/${png}" "${b}/${png}"
                    RESULT_VARIABLE differ)
    if(NOT differ EQUAL 0)
      message(SEND_ERROR "${what}: ${png} differs")
      set(lfFail TRUE PARENT_SCOPE)
    endif()
  endforeach()
endfunction()

set(ran 0)
set(skipped FALSE)
foreach(name IN LISTS names)
  string(REGEX REPLACE "[ \t]+" ";" fields "${RDFX_FIELDS_${name}}")
  list(LENGTH fields nf)
  if(nf LESS 2)
    message(SEND_ERROR "${name}: the list names no --nop spec or setting for it")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  list(GET fields 0 comp)
  list(GET fields 1 s)
  if(NOT DEFINED args_${s})
    message(SEND_ERROR "${name}: no setting '${s}' in the script")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  if(MODE STREQUAL "sabotage" AND NOT (name STREQUAL "fx-adreno" OR name STREQUAL "fx-gate"))
    continue()
  endif()
  rd_fixture_list_props(${name})
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  set(base "${OUT}/${name}-${s}")
  set(lfFail FALSE)
  if(MODE STREQUAL "sabotage")
    if(name STREQUAL "fx-adreno")
      # 5. the check's low arm drawn wrong: refused
      lf_run(sab "${dump}" "${base}-sabotage" "${env_${s}};ICO_RD_LOWFX_SHADOW=sabotage"
             ${args_${s}})
      lf_run(def "${dump}" "${base}-default" "${env_${s}}" ${args_${s}})
      if(ok_sab STREQUAL "SKIP" OR ok_def STREQUAL "SKIP")
        set(skipped TRUE)
        break()
      endif()
      if(NOT ok_sab OR NOT ok_def)
        math(EXPR failures "${failures} + 1")
        continue()
      endif()
      lf_same("${name} ${s}: the sabotaged start against the default" "${base}-sabotage"
              "${base}-default")
      message(STATUS "${name} ${s} sabotage: ${lstate_sab} (${lwords_sab}); ${lnow_sab} "
                     "shadows by the path")
      if(NOT lstate_sab STREQUAL "off" OR NOT lwords_sab MATCHES "start-up check failed: the gate failed" OR
         NOT lwords_sab MATCHES " [1-9][0-9]* moved beyond the reach" OR NOT lnow_sab EQUAL 0 OR
         NOT chains_sab EQUAL 1)
        message(SEND_ERROR "${name} ${s}: the sabotage was not refused: ${lstate_sab} "
                           "(${lwords_sab}), ${lnow_sab} shadows by the path, ${chains_sab} at "
                           "the scene's scale")
        set(lfFail TRUE)
      endif()
      if(NOT err_sab MATCHES "low effects: the shadow levels at the PS2's sizes: off for the run \\(start-up check failed")
        message(SEND_ERROR "${name} ${s}: no refusal line in the log:\n${err_sab}")
        set(lfFail TRUE)
      endif()
    else()
      # 6. the loss ladder's start: off, the same bytes as that start without the word
      lf_run(lost "${dump}" "${base}-lost" "${env_${s}};ICO_LOSS_ROW=1;ICO_RD_LOWFX_SHADOW=held"
             ${args_${s}})
      lf_run(lostd "${dump}" "${base}-lost-default" "${env_${s}};ICO_LOSS_ROW=1" ${args_${s}})
      if(ok_lost STREQUAL "SKIP" OR ok_lostd STREQUAL "SKIP")
        set(skipped TRUE)
        break()
      endif()
      if(NOT ok_lost OR NOT ok_lostd)
        math(EXPR failures "${failures} + 1")
        continue()
      endif()
      lf_same("${name} ${s}: the loss ladder's start with the word against without"
              "${base}-lost" "${base}-lost-default")
      message(STATUS "${name} ${s} loss ladder: ${lstate_lost} (${lwords_lost}); ${lnow_lost} "
                     "shadows by the path")
      if(NOT lstate_lost STREQUAL "off" OR NOT lwords_lost MATCHES "for this start: the loss ladder" OR
         NOT lnow_lost EQUAL 0)
        message(SEND_ERROR "${name} ${s}: the loss ladder's start did not keep the path off: "
                           "${lstate_lost} (${lwords_lost}), ${lnow_lost} shadows by it")
        set(lfFail TRUE)
      endif()
    endif()
  else()
    # 1-4
    lf_run(low "${dump}" "${base}-low" "${env_${s}};ICO_RD_LOWFX_SHADOW=held" ${args_${s}}
           --nop "${nopRest}" --repeat 2)
    lf_run(ps2 "${dump}" "${base}-ps2" "${env_${s}};ICO_RD_SHADOW_FINE=0" ${args_${s}}
           --nop "${nopRest}" --repeat 2)
    lf_run(fine "${dump}" "${base}-fine" "${env_${s}}" ${args_${s}} --nop "${nopRest}"
           --repeat 2)
    lf_run(bare "${dump}" "${base}-bare" "${env_${s}};ICO_RD_SHADOW_FINE=0" ${args_${s}}
           --nop "${nopRest},${comp}" --repeat 2)
    if(ok_low STREQUAL "SKIP" OR ok_ps2 STREQUAL "SKIP" OR ok_fine STREQUAL "SKIP" OR
       ok_bare STREQUAL "SKIP")
      set(skipped TRUE)
      break()
    endif()
    if(NOT ok_low OR NOT ok_ps2 OR NOT ok_fine OR NOT ok_bare)
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    # 1. the check passed and the path ran
    if(NOT lstate_low STREQUAL "on" OR NOT lwords_low MATCHES "start-up check passed: the gate held" OR
       NOT chains_low EQUAL 0)
      message(SEND_ERROR "${name} ${s}: the path is not on after its check: ${lstate_low} "
                         "(${lwords_low}), ${chains_low} shadows at the scene's scale")
      set(lfFail TRUE)
    endif()
    rd_fixture_require(${name} "${out_low}" lowfx_shadows)
    # 2. the PS2's sizes exactly
    lf_same("${name} ${s}: the path against the PS2's sizes" "${base}-low" "${base}-ps2")
    if(NOT draws_low EQUAL draws_ps2 OR NOT passes_low EQUAL passes_ps2)
      message(SEND_ERROR "${name} ${s}: ${draws_low} draws and ${passes_low} passes against the "
                         "PS2's sizes' ${draws_ps2} and ${passes_ps2}")
      set(lfFail TRUE)
    endif()
    # 3. the default: the levels at the scene's scale, more passes
    if(NOT chains_fine EQUAL 1 OR NOT passes_fine GREATER passes_low)
      message(SEND_ERROR "${name} ${s}: the default drew ${chains_fine} shadows at the scene's "
                         "scale (1) in ${passes_fine} passes against the path's ${passes_low}")
      set(lfFail TRUE)
    endif()
    message(STATUS "${name} ${s}: the levels at the scene's scale ${passes_fine} passes, "
                   "${draws_fine} draws; at the PS2's sizes by the path ${passes_low} passes, "
                   "${draws_low} draws (${lmpx_low} Mpx of the levels' passes not drawn over "
                   "its two replays)")
    # 4. the gate at the count's scale
    string(REGEX MATCH "${sizeRe}" m "${err_fine}")
    if(m STREQUAL "")
      message(SEND_ERROR "${name} ${s}: no size line in the default's log:\n${err_fine}")
      set(lfFail TRUE)
    else()
      execute_process(COMMAND "${PY}" -I "${GATE}" --shadow "${HEADER}" "${CMAKE_MATCH_1}"
                              "${CMAKE_MATCH_2}" "${base}-fine/SCENE.png" "${base}-low/SCENE.png"
                              "${base}-bare/SCENE.png"
                      RESULT_VARIABLE grc OUTPUT_VARIABLE gout ERROR_VARIABLE gerr)
      string(STRIP "${gout}" gout)
      message(STATUS "${name} ${s}: ${gout}${gerr}")
      if(NOT grc EQUAL 0)
        message(SEND_ERROR "${name} ${s}: outside the low effects' gate (exit ${grc}): "
                           "${gout}${gerr}")
        set(lfFail TRUE)
      endif()
    endif()
  endif()
  math(EXPR ran "${ran} + 1")
  if(lfFail)
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()

if(skipped)
  message(STATUS "SKIP: no device")
  return()
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(MODE STREQUAL "sabotage")
  set(want 2)
else()
  list(LENGTH names want)
endif()
if(NOT ran EQUAL want)
  message(SEND_ERROR "rd_lowfx_shadow_${MODE}: ${ran} fixtures ran of ${want}")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_lowfx_shadow_${MODE}: ${failures} failures")
endif()
message(STATUS "rd_lowfx_shadow_${MODE}: ${ran} fixtures")
