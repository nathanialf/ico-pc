# rd_release_mali_gate: the release's defaults on a device without dual-source
# blending (the issue 179 Mali-G52's class) against every renderer unit new since
# v0.11.16 off, on every fixture the list names (port/render/test/fixtures/lists/
# release_mali.txt: fixture names of the repository; a listed fixture that is
# absent or does not expand to its pinned SHA-256 FAILS), expanded into OUT.
# The owner's condition for releasing them (2026-12-02): "we also need to make
# sure we keepw ith signle passes for the mali", and his ruling that every unit
# on in a release is on for those devices too wherever it has a form they can
# take.
#
# Each fixture at two settings, the Mali's class (ICO_VK_FAKE_LIMITS=mali, no
# destination read, no dual-source blending, every state in the pipeline keys:
# ICO_VK_FAKE_NO_DYNAMIC=1, the Mali-G52's), presented at 1612x720:
#   mali     the reporter's own preset: the scene at 1x;
#   malienh  Enhanced at 2x, where the screen-space units take their entries;
# two arms, each rd_replay_tool --game-selftests (the start-up checks in the
# game's order, so a unit held until its check is on as in the game and the
# one-pass blend is chosen by its own device check, its install mark in OUT)
# --repeat 3 (the background queue's pipelines made: the last replay counted)
# --pass-dump --stats:
#   base     every switch below at 0: the units new since v0.11.16 off (the
#            v0.11.16 behaviour of these paths);
#   release  no switch: the build's defaults (this build is no release
#            candidate's: ICO_RC_TOOLS off, the release's own).
# The native draw (its own gate: rd_native_ab, rd_onepass_native_ab) is off in
# both arms: no vendor fake, so the device table's mali row does not turn it on.
# TWOPASS's change (the scenery without the attribute planes on such a device,
# the accepted VD-19 difference against the planes) has no switch and is in
# both arms.  Per fixture and setting it asserts:
#   - the one-pass blend "on" in both arms (chosen by its check), the release's
#     pairs in one pass at least the base's;
#   - the release's two-pass draws ("two-pass blend: N draws drawn twice") at
#     most the base's: no pair v0.11.16's paths drew in one pass is drawn in two;
#   - the release's render passes a picture at most the base's plus those of
#     the units whose own form is two passes where one was (the softening's
#     AA0 rows and the glow's reduction: their stats lines' passes), each
#     named;
#   - every PNG of --pass-dump the same bytes in both arms (the same set);
# and over the list at least one pair in one pass in the release arm (the path
# ran).  Each fixture's counts are printed.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the
# fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<a
# fixture list> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
set(dumps "")
rd_fixture_list("${LIST}" names)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  list(APPEND dumps "${d}")
endforeach()

set(env_dev ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1
    ICO_VK_FAKE_NO_DYNAMIC=1 ICO_RD_NATIVE_DRAW=0 ICO_ONEPASS_VERSION=v0.0.0)
set(args_mali --present 1612x720)
set(args_malienh --enhanced --resolution 2x --present 1612x720)
set(settings mali malienh)
# the units new since v0.11.16, each switch's 0 its old path (docs/port/TESTING.md)
set(base_words
    ICO_RD_A1X_FORM=0 ICO_RD_A1X_HW=0 ICO_RD_AA0_FIXED=0 ICO_RD_AA0_PAIRS=0 ICO_RD_AA0_QUADS=0
    ICO_RD_AA0_ROWS=0 ICO_RD_ALPHA_DROP=0 ICO_RD_AURA_ALPHA=0 ICO_RD_AURA_MOVE=0
    ICO_RD_AURA_ROWS=0 ICO_RD_CONST_SPEC=0 ICO_RD_COUNT_STRAIGHT=0 ICO_RD_CRACK_STRAIGHT=0
    ICO_RD_DEPTH_ALONE=0 ICO_RD_FLAT_HW=0 ICO_RD_FOG_EARLY=0 ICO_RD_FOG_FILL=0
    ICO_RD_FOG_STRAIGHT=0 ICO_RD_FX_BLEND=0 ICO_RD_FX_BOX=0 ICO_RD_FX_PLAIN=0
    ICO_RD_FX_STRAIGHT=0 ICO_RD_GLOW_BAND=0 ICO_RD_GLOW_BOX=0 ICO_RD_GLOW_STRAIGHT=0
    ICO_RD_MASK_SPEC=0 ICO_RD_MBLUR_AXIS=0 ICO_RD_MBLUR_DIRECT=0 ICO_RD_MBLUR_TWO=0
    ICO_RD_MBLUR_ONE=0 ICO_RD_MBLUR_GATHER=0 ICO_RD_MBLUR_LOCAL=0 ICO_RD_MBLUR_PASS=0
    ICO_RD_MBLUR_SPEC=0 ICO_RD_MENU_LEAN=0 ICO_RD_POST_LEAN=0 ICO_RD_REDUCE_HW=0
    ICO_RD_REDUCE_SPEC=0 ICO_RD_SHADOW_CLIP=0 ICO_RD_SHADOW_RECTS=0 ICO_RD_SNAP_TILE=0
    ICO_RD_SOFT_FOLD=0 ICO_RD_SOFT_HW=0 ICO_RD_SPRITE_STRAIGHT=0 ICO_RD_TAIL_DEPTH=0
    ICO_RD_TURN_ALL=0 ICO_RD_VU_EARLY=0 ICO_RD_VU_LEAN=0 ICO_RD_VU_PM=0 ICO_RD_ZERO_CUT=0
    ICO_RD_ZFIRST=0)

# (the output's semicolons read as commas: the list separator replaced)
set(opRe "stats: one-pass blend (on|off) \\(([^)]*)\\): ([0-9]+) pairs in one pass of ([0-9]+)")
set(twoRe "stats: two-pass blend: ([0-9]+) draws drawn twice")
set(passRe "stats: render passes: ([0-9]+) begun")
# the units whose form is two passes where the old was one: their passes this picture
# (the run's counts, every replay of --repeat: an allowance no smaller than the picture's)
set(rowsRe "stats: aa0 rows on [^\n]*: ([0-9]+) decimations in two passes")
set(boxRe "stats: glow box on: ([0-9]+) glow reductions in two passes")
set(oneTotal 0)
set(compared 0)
set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  foreach(s IN LISTS settings)
    set(skipped FALSE)
    foreach(arm base release)
      set(env ${env_dev} "ICO_ONEPASS_MARK=${OUT}/onepass_mark_${index}_${s}_${arm}.txt")
      if(arm STREQUAL "base")
        list(APPEND env ${base_words})
      endif()
      set(dir "${OUT}/${index}-${s}-${arm}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env}
                              "${TOOL}" "${dump}" - --game-selftests --repeat 3 --pass-dump "${dir}"
                              --stats ${args_${s}}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      if(NOT rc EQUAL 0 AND arm STREQUAL "base" AND "${err}" MATCHES "cannot show")
        message(STATUS "${dump} ${s}: skipped (the setting cannot show it)")
        set(skipped TRUE)
        break()
      endif()
      string(REPLACE ";" "," flat "${out}")
      if(NOT rc EQUAL 0 OR NOT flat MATCHES "${opRe}" OR NOT flat MATCHES "${twoRe}" OR
         NOT flat MATCHES "${passRe}")
        message(SEND_ERROR "${dump} ${s} ${arm}: exit ${rc}, no one-pass, two-pass or render "
                           "passes line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${opRe}" m "${flat}")
      set(word_${arm} "${CMAKE_MATCH_1}")
      set(why_${arm} "${CMAKE_MATCH_2}")
      set(one_${arm} "${CMAKE_MATCH_3}")
      set(pairs_${arm} "${CMAKE_MATCH_4}")
      string(REGEX MATCH "${twoRe}" m "${flat}")
      set(two_${arm} "${CMAKE_MATCH_1}")
      string(REGEX MATCH "${passRe}" m "${flat}")
      set(passes_${arm} "${CMAKE_MATCH_1}")
      set(extra_${arm} 0)
      set(extraWords_${arm} "")
      if(flat MATCHES "${rowsRe}")
        math(EXPR extra_${arm} "${extra_${arm}} + ${CMAKE_MATCH_1}")
        string(APPEND extraWords_${arm} " aa0 rows ${CMAKE_MATCH_1}")
      endif()
      if(flat MATCHES "${boxRe}")
        math(EXPR extra_${arm} "${extra_${arm}} + ${CMAKE_MATCH_1}")
        string(APPEND extraWords_${arm} " glow box ${CMAKE_MATCH_1}")
      endif()
    endforeach()
    if(skipped)
      continue()
    endif()
    set(tag "${dump} ${s}")
    message(STATUS "${tag}: base: one-pass ${word_base} (${why_base}), ${one_base} of "
                   "${pairs_base} pairs in one pass, ${two_base} draws drawn twice, "
                   "${passes_base} render passes; release: one-pass ${word_release} "
                   "(${why_release}), ${one_release} of ${pairs_release} pairs in one pass, "
                   "${two_release} draws drawn twice, ${passes_release} render passes "
                   "(two-step units:${extraWords_release})")
    math(EXPR oneTotal "${oneTotal} + ${one_release}")
    if(NOT word_base STREQUAL "on" OR NOT word_release STREQUAL "on")
      message(SEND_ERROR "${tag}: the one-pass blend not chosen: base ${word_base} "
                         "(${why_base}), release ${word_release} (${why_release}) (want on, on)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(one_release LESS one_base)
      message(SEND_ERROR "${tag}: ${one_release} pairs in one pass at the release's defaults, "
                         "${one_base} with the new units off (want at least as many)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(two_release GREATER two_base)
      message(SEND_ERROR "${tag}: ${two_release} draws drawn twice at the release's defaults, "
                         "${two_base} with the new units off (want no more)")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR allowed "${passes_base} + ${extra_release} - ${extra_base}")
    if(passes_release GREATER allowed)
      message(SEND_ERROR "${tag}: ${passes_release} render passes at the release's defaults, "
                         "${passes_base} with the new units off (want at most ${allowed}: the "
                         "base's and the two-step units' own:${extraWords_release})")
      math(EXPR failures "${failures} + 1")
    endif()
    # every picture the same bytes
    file(GLOB pngBase RELATIVE "${OUT}/${index}-${s}-base" "${OUT}/${index}-${s}-base/*.png")
    file(GLOB pngRel RELATIVE "${OUT}/${index}-${s}-release" "${OUT}/${index}-${s}-release/*.png")
    list(SORT pngBase)
    list(SORT pngRel)
    if(NOT pngBase OR NOT "${pngBase}" STREQUAL "${pngRel}")
      message(SEND_ERROR "${tag}: the targets dumped differ: base [${pngBase}], release "
                         "[${pngRel}]")
      math(EXPR failures "${failures} + 1")
    else()
      foreach(png IN LISTS pngBase)
        file(SHA256 "${OUT}/${index}-${s}-base/${png}" hb)
        file(SHA256 "${OUT}/${index}-${s}-release/${png}" hr)
        if(NOT hb STREQUAL hr)
          message(SEND_ERROR "${tag}: ${png} differs between the new units off and the "
                             "release's defaults")
          math(EXPR failures "${failures} + 1")
        endif()
      endforeach()
      math(EXPR compared "${compared} + 1")
    endif()
  endforeach()
endforeach()
if(compared EQUAL 0)
  message(SEND_ERROR "no fixture and setting compared")
  math(EXPR failures "${failures} + 1")
endif()
if(oneTotal EQUAL 0)
  message(SEND_ERROR "no pair in one pass at the release's defaults over the list (the path "
                     "did not run)")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_release_mali_gate: ${failures} failures")
endif()
message(STATUS "rd_release_mali_gate: ${compared} fixture settings compared, ${oneTotal} pairs "
               "in one pass at the release's defaults")
