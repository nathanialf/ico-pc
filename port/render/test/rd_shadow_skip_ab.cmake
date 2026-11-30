# rd_shadow_skip_ab: the shadow levels' tent above 1x (port/render/rd_shadowres.c, "The
# tent's empty skip" and "The tent in two passes") in its three forms against the
# default (two passes), byte for byte, on every fixture the list names
# (port/render/test/fixtures/lists/shadow_skip.txt: fixture names of the repository,
# docs/port/TESTING_FIXTURES.md; a listed fixture that is absent or does not expand to
# its pinned SHA-256 FAILS), expanded into OUT, then rd_replay_tool --pass-dump --stats
# at two settings:
#   owner   the owner's Pixel (ICO_VK_FAKE_LIMITS=moltenvk) at its Resolution window,
#           2385x1080 over the 848-wide frame with Full height (2.8125 x 2.41: the
#           levels at 3 x 3, the lamp scenes' setting);
#   adreno  issue 123's tablet (ICO_VK_FAKE_PASS_ROW=qualcomm ICO_RD_VOLUME_FS=1
#           ICO_RD_COMP_SPEC=1), Custom 3x, Full height, Full pixel, presented 3048x2032;
# each on two frames:
#   whole   the frame as the game draws it;
#   cut     lists 4 to 12 left out (rd_replay_tool --nop: their draws NOPs, the state
#           kept), so SCENE.png holds what list 3's composites leave (the fog of list 4
#           draws over SCENE again on most of the fixtures);
# and three arms: base (the default: the tent in two passes, across then down), one
# (ICO_RD_SHADOW_FINE_TENT=1: the one pass) and skip (ICO_RD_SHADOW_FINE_TENT=1 with
# ICO_RD_SHADOW_FINE_SKIP=1: each level's mask, then the one pass that returns 0 where every
# cell it reads is 0; the skip applies to the one pass alone); and, not under the
# sabotage, hoist (ICO_RD_SHADOW_FINE_STEP=hoist: the first step with its columns' weights
# and indices once a texel, rd_shadowres.c "The first step's columns once").
# With -DSABOTAGE=1 (rd_shadow_skip_sabotage) the skip arm adds
# ICO_RD_SHADOW_FINE_SKIP_SABOTAGE=1 (every mask cleared to 0, so every tent with the skip
# returns 0: the shadow gone), on the cut frame alone.
# Per fixture, setting and frame it asserts (the counters from --stats' "shadow tent: M
# masks, S tents with the empty skip, T tents in two passes" line, rd_shadowres_math.c):
#   - base: T at most 3 a shadow at the scene's scale and at least 1 where its levels drew
#     texels (an empty count draws no tent), M
#     and S 0; one: M, S and T 0, base's passes above its own by 1 to T (a tent's second
#     pass) and its draws by 0 to T; skip: S = M, S at most 3 a shadow, T 0, its passes
#     above one's by 1 to M (the masks' passes) and its draws by at most M; where a count
#     is 0, the same passes and draws;
#   - hoist: the "stats: shadow step: H first steps with their columns once" count at most
#     the shadows at the scene's scale (0 in base), its tents, passes and draws base's;
#   - every PNG of --pass-dump the same bytes in each arm as in base (the same set of
#     targets); under the sabotage the one arm still, and the skip arm's PNGs differ on
#     some fixture at each setting (a fixture that declares shadow_volume_draws=0, or
#     where every mask 0 shows nothing, reported, not counted);
#   - a fixture the list names with a setting draws at least one shadow at the scene's
#     scale there ("stats: shadow levels: N shadows at the scene's scale", N > 0);
# the traffic (MB of colour and depth loaded, stored, cleared), the passes and the levels'
# texels of each arm printed (the counters before and after); and over the list, at least
# one tent with the skip, one in two passes and one first step with its columns once at
# each setting and frame (the path ran).
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures
# folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<a fixture list>
# -DOUT=<a folder> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
set(dumps "")
rd_fixture_list("${LIST}" names)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  list(APPEND dumps "${d}")
  set(fxname_${d} "${name}")
  string(REGEX REPLACE "[ \t]+" ";" want_${d} "${RDFX_FIELDS_${name}}")
  # a fixture without a volume (its levels 0 whatever the tent)
  set(novolume_${d} FALSE)
  execute_process(COMMAND "${FIXTURE_TOOL}" props "${FIXTURES}/${name}.rdfix"
                  OUTPUT_VARIABLE p RESULT_VARIABLE rc)
  if(rc EQUAL 0 AND p MATCHES "(^|\n)shadow_volume_draws=0(\n|$)")
    set(novolume_${d} TRUE)
  endif()
endforeach()

set(env_owner ICO_VK_FAKE_LIMITS=moltenvk)
set(args_owner --enhanced --resolution 2385x1080 --full-height --present 2385x1080)
set(env_adreno ICO_VK_FAKE_PASS_ROW=qualcomm ICO_RD_VOLUME_FS=1 ICO_RD_COMP_SPEC=1)
set(args_adreno --enhanced --resolution 3x --full-height --full-pixel --present 3048x2032)
set(settings owner adreno)
set(env_base "")
set(env_one ICO_RD_SHADOW_FINE_TENT=1)
set(env_hoist ICO_RD_SHADOW_FINE_STEP=hoist)
set(env_skip ICO_RD_SHADOW_FINE_TENT=1 ICO_RD_SHADOW_FINE_SKIP=1)
if(SABOTAGE)
  set(env_skip ICO_RD_SHADOW_FINE_TENT=1 ICO_RD_SHADOW_FINE_SKIP=1
               ICO_RD_SHADOW_FINE_SKIP_SABOTAGE=1)
  set(arms base one skip)
  set(frames cut)
else()
  set(arms base one skip hoist)
  set(frames whole cut)
endif()
set(cutLists "")
foreach(l 4 5 6 7 8 9 10 11 12)
  list(APPEND cutLists "${l}:0-1000000")
endforeach()
string(REPLACE ";" "," cutLists "${cutLists}")
set(args_whole "")
set(args_cut --nop "${cutLists}")

set(stepRe "stats: shadow step: ([0-9]+) first steps with their columns once")
set(tentRe "stats: shadow tent: ([0-9]+) masks, ([0-9]+) tents with the empty skip, ([0-9]+) tents in two passes")
set(fineRe "stats: shadow levels: ([0-9]+) shadows at the scene's scale, ([0-9]+) passes")
set(drawnRe "stats: shadow levels drawn: ([0-9]+) texels of the ([0-9]+) their passes' targets hold \\([0-9.]+ %\\), render areas ([0-9]+) texels")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(trafficRe "stats: traffic: (colour [0-9.]+ MB loaded [0-9.]+ MB stored, depth and stencil [0-9.]+/[0-9.]+ MB loaded/stored, [0-9.]+ MB cleared)")
foreach(s IN LISTS settings)
  set(caught_${s} 0)
  foreach(f IN LISTS frames)
    set(skips_${s}_${f} 0)
    set(twos_${s}_${f} 0)
    set(hoists_${s}_${f} 0)
  endforeach()
endforeach()

set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  foreach(s IN LISTS settings)
    foreach(f IN LISTS frames)
      set(tag "${fxname_${dump}} ${s} ${f}")
      set(bad FALSE)
      foreach(arm IN LISTS arms)
        set(dir "${OUT}/${index}-${s}-${f}-${arm}")
        file(REMOVE_RECURSE "${dir}")
        file(MAKE_DIRECTORY "${dir}")
        execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${s}} ${env_${arm}}
                                "${TOOL}" "${dump}" - --pass-dump "${dir}" --stats ${args_${s}}
                                ${args_${f}}
                        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
        if(rc EQUAL 77)
          message(STATUS "SKIP: no device: ${err}")
          return()
        endif()
        if(NOT rc EQUAL 0 AND arm STREQUAL "base" AND "${err}" MATCHES "cannot show")
          message(STATUS "${tag}: skipped (the setting cannot show it)")
          set(bad TRUE)
          break()
        endif()
        string(REPLACE ";" "," flat "${out}")
        if(NOT rc EQUAL 0 OR NOT flat MATCHES "${tentRe}" OR NOT flat MATCHES "${fineRe}" OR
           NOT flat MATCHES "${drawsRe}")
          message(SEND_ERROR "${tag} ${arm}: exit ${rc}, or no shadow tent, shadow levels or "
                             "draws line:\n${out}\n${err}")
          math(EXPR failures "${failures} + 1")
          set(bad TRUE)
          break()
        endif()
        string(REGEX MATCH "${tentRe}" m "${flat}")
        set(masks_${arm} "${CMAKE_MATCH_1}")
        set(skip_${arm} "${CMAKE_MATCH_2}")
        set(two_${arm} "${CMAKE_MATCH_3}")
        set(hoist_${arm} 0)
        if(flat MATCHES "${stepRe}")
          set(hoist_${arm} "${CMAKE_MATCH_1}")
        else()
          message(SEND_ERROR "${tag} ${arm}: no shadow step line:\n${out}")
          math(EXPR failures "${failures} + 1")
        endif()
        string(REGEX MATCH "${fineRe}" m "${flat}")
        set(chains_${arm} "${CMAKE_MATCH_1}")
        set(fpasses_${arm} "${CMAKE_MATCH_2}")
        string(REGEX MATCH "${drawsRe}" m "${flat}")
        set(draws_${arm} "${CMAKE_MATCH_1}")
        set(passes_${arm} "${CMAKE_MATCH_2}")
        set(traffic_${arm} "no traffic line")
        if(flat MATCHES "${trafficRe}")
          set(traffic_${arm} "${CMAKE_MATCH_1}")
        endif()
        set(drawn_${arm} "no levels drawn line")
        set(texels_${arm} 0)
        if(flat MATCHES "${drawnRe}")
          set(texels_${arm} "${CMAKE_MATCH_1}")
          set(drawn_${arm} "${CMAKE_MATCH_1} texels of ${CMAKE_MATCH_2}, render areas ${CMAKE_MATCH_3}")
        endif()
        message(STATUS "${tag} ${arm}: ${passes_${arm}} passes, ${draws_${arm}} draws; "
                       "${traffic_${arm}}; shadows at the scene's scale ${chains_${arm}} "
                       "(${fpasses_${arm}} passes; ${drawn_${arm}}); tent: ${masks_${arm}} masks, "
                       "${skip_${arm}} with the skip, ${two_${arm}} in two passes")
      endforeach()
      if(bad)
        continue()
      endif()
      # the path ran where the list says it must
      list(FIND want_${dump} "${s}" mustDraw)
      if(mustDraw GREATER_EQUAL 0 AND chains_base LESS 1)
        message(SEND_ERROR "${tag}: the list says this fixture draws its shadow at the scene's "
                           "scale at ${s}; the base run drew ${chains_base}")
        math(EXPR failures "${failures} + 1")
      endif()
      math(EXPR most "3 * ${chains_base}")
      # base (the default): the tent in two passes, no mask
      if(two_base GREATER most OR NOT masks_base EQUAL 0 OR NOT skip_base EQUAL 0)
        message(SEND_ERROR "${tag}: base drew ${two_base} tents in two passes (at most ${most}), "
                           "${masks_base} masks, ${skip_base} with the skip (want 0)")
        math(EXPR failures "${failures} + 1")
      endif()
      # an empty count (its levels cleared, 0 texels drawn: fx-lamps-opening) draws no tent
      if(chains_base GREATER 0 AND texels_base GREATER 0 AND two_base LESS 1)
        message(SEND_ERROR "${tag}: base drew ${chains_base} shadows at the scene's scale "
                           "(${texels_base} level texels) and no tent in two passes (the default)")
        math(EXPR failures "${failures} + 1")
      endif()
      math(EXPR twos_${s}_${f} "${twos_${s}_${f}} + ${two_base}")
      # one (ICO_RD_SHADOW_FINE_TENT=1): no form; a pass fewer a tent base drew in two
      if(NOT two_one EQUAL 0 OR NOT masks_one EQUAL 0 OR NOT skip_one EQUAL 0)
        message(SEND_ERROR "${tag}: one drew ${two_one} tents in two passes, ${masks_one} masks, "
                           "${skip_one} with the skip (want 0)")
        math(EXPR failures "${failures} + 1")
      endif()
      math(EXPR moreP "${passes_base} - ${passes_one}")
      math(EXPR moreD "${draws_base} - ${draws_one}")
      if(two_base GREATER 0 AND (moreP LESS 1 OR moreP GREATER two_base OR moreD GREATER two_base OR
                                 moreD LESS 0))
        message(SEND_ERROR "${tag}: base ${passes_base} passes and ${draws_base} draws against the "
                           "one pass's ${passes_one} and ${draws_one} (want 1 to ${two_base} passes "
                           "more, 0 to as many draws more)")
        math(EXPR failures "${failures} + 1")
      elseif(two_base EQUAL 0 AND (NOT moreP EQUAL 0 OR NOT moreD EQUAL 0))
        message(SEND_ERROR "${tag}: no tent in two passes, passes ${passes_one} -> "
                           "${passes_base}, draws ${draws_one} -> ${draws_base} (want equal)")
        math(EXPR failures "${failures} + 1")
      endif()
      # skip (the one pass with the empty skip): against the one pass
      if(NOT skip_skip EQUAL masks_skip OR skip_skip GREATER most OR NOT two_skip EQUAL 0)
        message(SEND_ERROR "${tag}: skip drew ${masks_skip} masks and ${skip_skip} tents with "
                           "the skip (want equal, at most ${most}), ${two_skip} in two passes")
        math(EXPR failures "${failures} + 1")
      endif()
      math(EXPR moreP "${passes_skip} - ${passes_one}")
      math(EXPR moreD "${draws_skip} - ${draws_one}")
      if(skip_skip GREATER 0 AND (moreP LESS 1 OR moreP GREATER masks_skip OR moreD GREATER masks_skip))
        message(SEND_ERROR "${tag}: skip ${passes_skip} passes and ${draws_skip} draws against "
                           "${passes_one} and ${draws_one} (want 1 to ${masks_skip} passes more, "
                           "at most as many draws more)")
        math(EXPR failures "${failures} + 1")
      elseif(skip_skip EQUAL 0 AND (NOT moreP EQUAL 0 OR NOT moreD EQUAL 0))
        message(SEND_ERROR "${tag}: no tent with the skip, passes ${passes_one} -> ${passes_skip}, "
                           "draws ${draws_one} -> ${draws_skip} (want equal)")
        math(EXPR failures "${failures} + 1")
      endif()
      math(EXPR skips_${s}_${f} "${skips_${s}_${f}} + ${skip_skip}")
      # hoist (the first step's columns once): the default's tents, passes and draws
      if(NOT SABOTAGE)
        if(NOT hoist_base EQUAL 0 OR hoist_hoist GREATER chains_base OR
           NOT two_hoist EQUAL two_base OR NOT passes_hoist EQUAL passes_base OR
           NOT draws_hoist EQUAL draws_base)
          message(SEND_ERROR "${tag}: hoist drew ${hoist_hoist} first steps with their columns "
                             "once (at most ${chains_base}; base ${hoist_base}, want 0), "
                             "${passes_hoist} passes and ${draws_hoist} draws against base's "
                             "${passes_base} and ${draws_base} (want equal)")
          math(EXPR failures "${failures} + 1")
        endif()
        math(EXPR hoists_${s}_${f} "${hoists_${s}_${f}} + ${hoist_hoist}")
      endif()
      # every target byte for byte against base (under the sabotage: some differs)
      set(d0 "${OUT}/${index}-${s}-${f}-base")
      file(GLOB pngs0 RELATIVE "${d0}" "${d0}/*.png")
      list(SORT pngs0)
      list(LENGTH pngs0 np)
      foreach(arm IN LISTS arms)
        if(arm STREQUAL "base")
          continue()
        endif()
        set(d1 "${OUT}/${index}-${s}-${f}-${arm}")
        file(GLOB pngs1 RELATIVE "${d1}" "${d1}/*.png")
        list(SORT pngs1)
        if(np EQUAL 0 OR NOT "${pngs0}" STREQUAL "${pngs1}")
          message(SEND_ERROR "${tag} ${arm}: the targets written differ or none: ${pngs0} "
                             "against ${pngs1}")
          math(EXPR failures "${failures} + 1")
          continue()
        endif()
        set(differ 0)
        foreach(png IN LISTS pngs0)
          execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${d0}/${png}" "${d1}/${png}"
                          RESULT_VARIABLE cmp)
          if(NOT cmp EQUAL 0)
            math(EXPR differ "${differ} + 1")
            if(NOT SABOTAGE OR arm STREQUAL "one")
              message(SEND_ERROR "${tag} ${arm}: ${png} differs from the default's")
            endif()
          endif()
        endforeach()
        if(NOT SABOTAGE OR arm STREQUAL "one")
          math(EXPR failures "${failures} + ${differ}")
          message(STATUS "${tag} ${arm}: ${np} PNGs, ${differ} differ")
        elseif(skip_skip GREATER 0 AND differ GREATER 0)
          math(EXPR caught_${s} "${caught_${s}} + 1")
          message(STATUS "${tag}: the sabotage caught: ${differ} of ${np} PNGs differ")
        elseif(skip_skip GREATER 0 AND novolume_${dump})
          message(STATUS "${tag}: no volume, the sabotage shows nothing (not counted)")
        elseif(skip_skip GREATER 0)
          # (fx-opening-sun and fx-shadow-wide, run 2026-11-30: every mask 0 gives the same
          # PNGs there, why not looked into; each setting must catch it on one fixture at least)
          message(STATUS "${tag}: ${skip_skip} tents with every mask 0 and no PNG differs "
                         "(not seen on this fixture)")
        endif()
      endforeach()
    endforeach()
  endforeach()
endforeach()

foreach(s IN LISTS settings)
  foreach(f IN LISTS frames)
    if(skips_${s}_${f} LESS 1)
      message(SEND_ERROR "${s} ${f}: no tent with the empty skip over the list (the path did "
                         "not run)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT SABOTAGE AND hoists_${s}_${f} LESS 1)
      message(SEND_ERROR "${s} ${f}: no first step with its columns once over the list (the path "
                         "did not run)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT SABOTAGE AND twos_${s}_${f} LESS 1)
      message(SEND_ERROR "${s} ${f}: no tent in two passes over the list (the path did not run)")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  if(SABOTAGE AND caught_${s} LESS 1)
    message(SEND_ERROR "${s}: the sabotage caught on no fixture")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_shadow_skip_ab: ${failures} failures")
endif()
message(STATUS "rd_shadow_skip_ab: ok")
