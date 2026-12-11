# rd_release_mali_gate: the release's defaults on a device without dual-source
# blending (the issue 179 Mali-G52's class) against every renderer unit new since
# v0.11.16 off, on every fixture the list names (port/render/test/fixtures/lists/
# release_mali.txt: fixture names of the repository; a listed fixture that is
# absent or does not expand to its pinned SHA-256 FAILS), expanded into OUT.
# The owner's condition for releasing them (2026-12-02): "we also need to make
# sure we keepw ith signle passes for the mali", his ruling that every unit on in
# a release is on for those devices too wherever it has a form they can take, and
# his ruling of the same day that the four units held to a gate of their own (not
# byte-exact) are on in a release on every device: the native draw (with its
# shared vertices and position-only stream), the one-pass present (turn all), the
# softening in the reduction (soft fold) and the softening's pairs (aa0 pairs).
#
# Each fixture at three settings, the Mali's class (ICO_VK_FAKE_LIMITS=mali, no
# destination read, no dual-source blending, every state in the pipeline keys:
# ICO_VK_FAKE_NO_DYNAMIC=1, the Mali-G52's) with its swapchain turned 90 degrees
# (ICO_VK_FAKE_TRANSFORM=90: the reporter's log says "pre-rotated 90 (the
# surface's transform 0x2"; the headless twin reads the presented picture back
# turned back, rd_prerotate.c), presented at 1612x720:
#   mali      the reporter's own preset: the scene at 1x;
#   malienh   Enhanced at 2x, where the screen-space units take their entries;
#   malifull  Enhanced at the window's own size, full height (a fractional scale,
#             where the softening in the reduction and the softening's pairs can
#             apply);
# each arm rd_replay_tool --game-selftests (the start-up checks in the game's
# order, so a unit held until its check is on as in the game and the one-pass
# blend is chosen by its own device check, its install mark in OUT) --repeat 3
# (the background queue's pipelines made: the last replay counted) --pass-dump
# --stats.  The arms (the gated words: ICO_RD_NATIVE_DRAW=0 ICO_RD_TURN_ALL=0
# ICO_RD_SOFT_FOLD=0 ICO_RD_AA0_PAIRS=0):
#   base     every unit new since v0.11.16 off (the switches below at 0: the
#            v0.11.16 behaviour of these paths), the native draw off;
#   exact    the release's defaults on a Mali (mali_held_words) with the four
#            gated units off and the unit
#            held to a bound of its own (the additive sheets within 2 levels: on
#            in a release by the owner's word of 2026-12-05, its picture by its
#            own self-test and A/B) off: every exact unit as a release has it;
#   release  the build's defaults on a Mali (this build is no release
#            candidate's: ICO_RC_TOOLS off, the release's own), the units the
#            device table's row mali-held holds back off as on the device
#            (mali_held_words: the row reads the real GPU, not a fake);
#   native   (every setting) the gated words but the native draw's;
#   turn     (mali) the gated words but turn all's;
#   fold     (malifull) the gated words but the soft fold's;
#   pairs    (malifull) the gated words but the aa0 pairs';
# the four gated arms on the list's first fixture alone (each unit's picture
# gate over its own list is its own A/B's; the release arm says on every
# fixture which of them is on).
# TWOPASS's change (the scenery without the attribute planes on such a device,
# the accepted VD-19 difference against the planes) has no switch and is in
# every arm.  Per fixture and setting it asserts:
#   - the one-pass blend "on" in base and release (chosen by its check), the
#     release's pairs in one pass at least the base's;
#   - the release's two-pass draws ("two-pass blend: N draws drawn twice") at
#     most the base's: no pair v0.11.16's paths drew in one pass is drawn in two;
#   - the release's render passes a picture at most the base's plus those of
#     the units whose own form is two passes where one was (the softening's
#     AA0 rows and the glow's reduction: their stats lines' passes), each
#     named;
#   - exact against base: every PNG of --pass-dump the same bytes (the same
#     set): the exact units are exact on this device;
#   - each gated unit's arm against exact, on the targets it touches by its
#     own gate and every other target byte for byte:
#       native  every target (the world meshes reach every one) within the
#               native draw's "looks the same" gate (rd_native.h
#               RD_NATIVE_GATE_*, read from the header; tools/png_dirs_diff.py
#               --gate, the shown targets DISPLAY, PRESENT and SCENE with no
#               wide pixel), its start-up check passed ("stats: native draw:
#               on: N draws");
#       turn    PRESENT within turn all's gate (rd_turn_all.h RD_TA_GATE_*,
#               held as its own A/B holds its picture: a work-class image),
#               its self-test passed ("stats: turn all on");
#       fold    SCENE (its owed softening drawn at the read), DISPLAY and
#               PRESENT within RD_SOFT_FOLD_TINT_LEVELS on every channel (as
#               rd_soft_fold_ab), its start-up check passed ("stats: soft fold
#               on");
#       pairs   AA0 within RD_A0P_GATE_LEVELS (as rd_aa0_pairs_ab); AA1, SCENE,
#               DISPLAY and PRESENT (drawn from AA0 after it: a level of AA0
#               can become more there) said, not gated, as its own A/B says
#               them; its self-test passed ("aa0 pairs: on (self-test passed");
# and over the list at least one pair in one pass in the release arm (the path
# ran) and at least one native draw in a native arm.  Each fixture's counts are
# printed, and each arm's output is kept beside its folder (<arm>.txt).  No
# device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the
# fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<a
# fixture list> -DOUT=<a folder> -DPYTHON=<python3> -DDIFF=<tools/png_dirs_diff.py>
# -DHEADERS=<port/render: rd_native.h, rd_turn_all.h, rd_soft_fold.h and
# rd_aa0_pairs.h read from it>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
set(dumps "")
rd_fixture_list("${LIST}" names)
# the list's first fixture alone unless -DALL=1 (the merge check's time budget: each run starts
# with every start-up check in the game's order, about 75 s on lavapipe; the other frames stay
# listed for a by-hand run), and -DSETTINGS (names split by spaces; default every setting) the
# settings this run replays: the suite runs one setting a test (rd_release_mali_gate mali,
# rd_release_mali_gate_enh malienh, rd_release_mali_gate_full malifull)
if(NOT ALL)
  list(GET names 0 names)
endif()
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  list(APPEND dumps "${d}")
endforeach()

# the gates, from the headers the device's checks read too
file(READ "${HEADERS}/rd_native.h" hNative)
set(gate_native "")
foreach(k LEVELS WIDE_PPM WIDE_MIN ANY_PPM SHOWN_WIDE)
  if(NOT hNative MATCHES "#define RD_NATIVE_GATE_${k} ([0-9]+)u")
    message(FATAL_ERROR "no RD_NATIVE_GATE_${k} in ${HEADERS}/rd_native.h")
  endif()
  list(APPEND gate_native "${CMAKE_MATCH_1}")
endforeach()
file(READ "${HEADERS}/rd_turn_all.h" hTurn)
set(gate_turn "")
foreach(k LEVELS WIDE_PPM WIDE_MIN ANY_PPM)
  if(NOT hTurn MATCHES "#define RD_TA_GATE_${k} ([0-9]+)u")
    message(FATAL_ERROR "no RD_TA_GATE_${k} in ${HEADERS}/rd_turn_all.h")
  endif()
  list(APPEND gate_turn "${CMAKE_MATCH_1}")
endforeach()
file(READ "${HEADERS}/rd_soft_fold.h" hFold)
if(NOT hFold MATCHES "#define RD_SOFT_FOLD_TINT_LEVELS ([0-9]+)u")
  message(FATAL_ERROR "no RD_SOFT_FOLD_TINT_LEVELS in ${HEADERS}/rd_soft_fold.h")
endif()
# every channel within the levels: no wide pixel anywhere, any pixel may differ
set(gate_fold ${CMAKE_MATCH_1} 0 0 1000000 0)
file(READ "${HEADERS}/rd_aa0_pairs.h" hPairs)
if(NOT hPairs MATCHES "#define RD_A0P_GATE_LEVELS ([0-9]+)u")
  message(FATAL_ERROR "no RD_A0P_GATE_LEVELS in ${HEADERS}/rd_aa0_pairs.h")
endif()
set(gate_pairs ${CMAKE_MATCH_1} 0 0 1000000)

set(env_dev ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1
    ICO_VK_FAKE_NO_DYNAMIC=1 ICO_VK_FAKE_TRANSFORM=90 ICO_ONEPASS_VERSION=v0.0.0)
set(args_mali --present 1612x720)
set(args_malienh --enhanced --resolution 2x --present 1612x720)
set(args_malifull --enhanced --resolution 1612x720 --full-height --present 1612x720)
set(settings mali malienh malifull)
if(SETTINGS)
  string(REPLACE " " ";" settings "${SETTINGS}")
endif()
set(arms_mali base exact release native turn)
set(arms_malienh base exact release native)
set(arms_malifull base exact release native fold pairs)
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
    ICO_RD_ZFIRST=0 ICO_RD_NATIVE_DRAW=0 ICO_RD_CLEAR_DUE=0 ICO_RD_GLOW_CLEANUP_SKIP=0
    ICO_RD_SHEET_ADD=0 ICO_RD_VOLUME_PAIRS=0 ICO_RD_REDUCE_WINDOW=0 ICO_RD_RO_STENCIL=0
    ICO_RD_GLOW_ROWS=0 ICO_RD_SCENE_HOLD=0 ICO_RD_FOG_RO=0 ICO_RD_REDUCE_FLOAT=0
    ICO_RD_REDUCE_NEAREST=0 ICO_RD_SSTR_OWN_RUN=0 ICO_RD_FOLD_DEAD=0 ICO_RD_ZC_FAST=0
    ICO_RD_VOLUME_BOUNDS=0 ICO_RD_AURA_LERP=0 ICO_RD_FOG_ZTEST=0)
# the units the device table holds back on a Mali (the row mali-held: FOG_EARLY_OFF, which takes
# the fog's depth read in place with it, RO_STENCIL_OFF, REDUCE_WINDOW_OFF, CLEAR_DUE_OFF;
# docs/port/DEVICE_TABLE.md).  The row reads the real GPU's vendor (no fake), so on the host they
# would stay on: their words at 0 in every arm, the release arm too, so each arm is what a Mali
# runs (the release arm: the build's defaults on the Mali's class)
set(mali_held_words ICO_RD_FOG_EARLY=0 ICO_RD_RO_STENCIL=0 ICO_RD_REDUCE_WINDOW=0
    ICO_RD_CLEAR_DUE=0)
# the unit on in a release held to a bound of its own (not byte-exact): off in every arm but
# base's (off there too) and the release's; the shadow volumes' shared side quads are in their
# exact form in a release (off in base, on in exact and release: exact against base holds it)
set(bounded_words ICO_RD_SHEET_ADD=0)
# the four units held to gates of their own (on in a release by the ruling)
set(gated native turn fold pairs)
set(word_native ICO_RD_NATIVE_DRAW=0)
set(word_turn ICO_RD_TURN_ALL=0)
set(word_fold ICO_RD_SOFT_FOLD=0)
set(word_pairs ICO_RD_AA0_PAIRS=0)

# (the output's semicolons read as commas: the list separator replaced)
set(opRe "stats: one-pass blend (on|off) \\(([^)]*)\\): ([0-9]+) pairs in one pass of ([0-9]+)")
set(twoRe "stats: two-pass blend: ([0-9]+) draws drawn twice")
set(passRe "stats: render passes: ([0-9]+) begun")
# the units whose form is two passes where the old was one: their passes this picture
# (the run's counts, every replay of --repeat: an allowance no smaller than the picture's)
set(rowsRe "stats: aa0 rows on [^\n]*: ([0-9]+) decimations in two passes")
set(boxRe "stats: glow box on: ([0-9]+) glow reductions in two passes")
# each gated unit on in its arm (its start-up check passed on this device) and what it did
set(onRe_native "stats: native draw: on: ([0-9]+) draws")
set(onRe_turn "stats: turn all on \\(self-test [^\n]*\\): ([0-9]+) presents turned in one pass")
set(onRe_fold "stats: soft fold on \\(start-up check [^\n]*\\): ([0-9]+) softenings applied")
set(onRe_pairs "aa0 pairs: on \\(self-test passed()")
# the targets each gated unit touches, held to its own gate (ALL: every target)
set(touch_native ALL)
set(touch_turn PRESENT)
set(touch_fold SCENE DISPLAY PRESENT)
set(touch_pairs AA0)
# drawn from the pairs' AA0 after it: said, not gated (rd_aa0_pairs_ab's rule)
set(said_pairs AA1 SCENE DISPLAY PRESENT)

# dir B's PNGs against dir A's for a gated unit: the targets it touches through
# png_dirs_diff.py --gate with its gate (turn all's picture renamed lower case:
# its own A/B holds it as a work image), its said targets printed, every other
# PNG byte for byte; failures added to the caller's
function(gate_arm tag dirA dirB unit)
  set(f 0)
  file(GLOB pa RELATIVE "${dirA}" "${dirA}/*.png")
  file(GLOB pb RELATIVE "${dirB}" "${dirB}/*.png")
  list(SORT pa)
  list(SORT pb)
  if(NOT pa OR NOT "${pa}" STREQUAL "${pb}")
    message(SEND_ERROR "${tag}: the targets dumped differ: exact [${pa}], ${unit} [${pb}]")
    math(EXPR failures "${failures} + 1")
    set(failures ${failures} PARENT_SCOPE)
    return()
  endif()
  set(ga "${dirB}-gate-a")
  set(gb "${dirB}-gate-b")
  set(sa "${dirB}-said-a")
  set(sb "${dirB}-said-b")
  file(REMOVE_RECURSE "${ga}" "${gb}" "${sa}" "${sb}")
  file(MAKE_DIRECTORY "${ga}" "${gb}" "${sa}" "${sb}")
  set(nGated 0)
  set(nSaid 0)
  foreach(png IN LISTS pa)
    string(REGEX REPLACE "\\.png$" "" stem "${png}")
    set(gate FALSE)
    if("${touch_${unit}}" STREQUAL "ALL")
      set(gate TRUE)
    else()
      list(FIND touch_${unit} "${stem}" at)
      if(at GREATER -1)
        set(gate TRUE)
      endif()
    endif()
    if(gate)
      set(to "${png}")
      if(unit STREQUAL "turn")
        string(TOLOWER "${png}" to)
      endif()
      configure_file("${dirA}/${png}" "${ga}/${to}" COPYONLY)
      configure_file("${dirB}/${png}" "${gb}/${to}" COPYONLY)
      math(EXPR nGated "${nGated} + 1")
      continue()
    endif()
    file(SHA256 "${dirA}/${png}" ha)
    file(SHA256 "${dirB}/${png}" hb)
    if(ha STREQUAL hb)
      continue()
    endif()
    list(FIND said_${unit} "${stem}" at)
    if(at GREATER -1)
      configure_file("${dirA}/${png}" "${sa}/${png}" COPYONLY)
      configure_file("${dirB}/${png}" "${sb}/${png}" COPYONLY)
      math(EXPR nSaid "${nSaid} + 1")
      continue()
    endif()
    message(SEND_ERROR "${tag}: ${png} differs between the exact arm and the ${unit} arm, "
                       "outside the targets the unit touches (${touch_${unit}})")
    math(EXPR f "${f} + 1")
  endforeach()
  if(nGated EQUAL 0)
    message(SEND_ERROR "${tag}: no target the ${unit} unit touches (${touch_${unit}}) dumped")
    math(EXPR f "${f} + 1")
  else()
    execute_process(COMMAND "${PYTHON}" -I "${DIFF}" --gate ${gate_${unit}} "${ga}" "${gb}"
                    RESULT_VARIABLE rc OUTPUT_VARIABLE diff ERROR_VARIABLE derr)
    string(REGEX MATCH "png_dirs_diff: [^\n]*" last "${diff}")
    message(STATUS "${tag}: the ${unit} unit's gate (${gate_${unit}}) on ${nGated} targets: "
                   "${last}")
    if(NOT rc EQUAL 0)
      message(SEND_ERROR "${tag}: the ${unit} arm outside its gate (${gate_${unit}}):\n"
                         "${diff}${derr}")
      math(EXPR f "${f} + 1")
    endif()
  endif()
  if(nSaid GREATER 0)
    execute_process(COMMAND "${PYTHON}" -I "${DIFF}" "${sa}" "${sb}"
                    OUTPUT_VARIABLE shown ERROR_QUIET)
    string(REPLACE "\n" " | " shown "${shown}")
    message(STATUS "${tag}: drawn from its target after it (said, not gated): ${shown}")
  endif()
  math(EXPR failures "${failures} + ${f}")
  set(failures ${failures} PARENT_SCOPE)
endfunction()

set(oneTotal 0)
set(nativeTotal 0)
set(compared 0)
set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  foreach(s IN LISTS settings)
    set(skipped FALSE)
    set(relUnits "")
    # the gated units' own arms on the list's first fixture alone: each unit's picture gate is
    # held over its own list by its own A/B (rd_native_ab, rd_turn_all_ab, rd_soft_fold_ab,
    # rd_aa0_pairs_ab); here its start-up check on the Mali's class and its gate once, and the
    # release arm's line says on every fixture whether each is on
    set(armsHere "")
    foreach(arm IN LISTS arms_${s})
      list(FIND gated "${arm}" at)
      if(index EQUAL 1 OR at EQUAL -1)
        list(APPEND armsHere ${arm})
      endif()
    endforeach()
    foreach(arm IN LISTS armsHere)
      set(env ${env_dev} "ICO_ONEPASS_MARK=${OUT}/onepass_mark_${index}_${s}_${arm}.txt")
      if(arm STREQUAL "base")
        list(APPEND env ${base_words})
      elseif(arm STREQUAL "release")
        list(APPEND env ${mali_held_words})
      else()
        list(APPEND env ${mali_held_words} ${bounded_words})
        foreach(u IN LISTS gated)
          if(NOT u STREQUAL arm)
            list(APPEND env ${word_${u}})
          endif()
        endforeach()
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
      file(WRITE "${dir}.txt" "${out}\n--- stderr ---\n${err}")
      string(REPLACE ";" "," flat "${out}")
      string(REPLACE ";" "," flatErr "${err}")
      if(NOT rc EQUAL 0)
        message(SEND_ERROR "${dump} ${s} ${arm}: exit ${rc} (${dir}.txt)")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      if(arm STREQUAL "base" OR arm STREQUAL "release")
        if(NOT flat MATCHES "${opRe}" OR NOT flat MATCHES "${twoRe}" OR
           NOT flat MATCHES "${passRe}")
          message(SEND_ERROR "${dump} ${s} ${arm}: no one-pass, two-pass or render passes line "
                             "(${dir}.txt)")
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
        if(arm STREQUAL "release")
          foreach(u IN LISTS gated)
            if("${flat}\n${flatErr}" MATCHES "${onRe_${u}}")
              string(APPEND relUnits " ${u} on ${CMAKE_MATCH_1}")
            else()
              string(APPEND relUnits " ${u} not on")
            endif()
          endforeach()
        endif()
      elseif(NOT arm STREQUAL "exact")
        if(NOT "${flat}\n${flatErr}" MATCHES "${onRe_${arm}}")
          message(SEND_ERROR "${dump} ${s} ${arm}: the ${arm} unit not on: its start-up check "
                             "did not pass on the Mali's class (${dir}.txt)")
          math(EXPR failures "${failures} + 1")
        else()
          message(STATUS "${dump} ${s} ${arm}: on (${CMAKE_MATCH_1})")
          if(arm STREQUAL "native")
            math(EXPR nativeTotal "${nativeTotal} + ${CMAKE_MATCH_1}")
          endif()
        endif()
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
                   "(two-step units:${extraWords_release}; gated units:${relUnits})")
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
    # the exact units: every picture the same bytes as with every new unit off
    set(db "${OUT}/${index}-${s}-base")
    set(de "${OUT}/${index}-${s}-exact")
    file(GLOB pngBase RELATIVE "${db}" "${db}/*.png")
    file(GLOB pngExact RELATIVE "${de}" "${de}/*.png")
    list(SORT pngBase)
    list(SORT pngExact)
    if(NOT pngBase OR NOT "${pngBase}" STREQUAL "${pngExact}")
      message(SEND_ERROR "${tag}: the targets dumped differ: base [${pngBase}], exact "
                         "[${pngExact}]")
      math(EXPR failures "${failures} + 1")
    else()
      foreach(png IN LISTS pngBase)
        file(SHA256 "${db}/${png}" hb)
        file(SHA256 "${de}/${png}" he)
        if(NOT hb STREQUAL he)
          message(SEND_ERROR "${tag}: ${png} differs between the new units off and the "
                             "release's exact units")
          math(EXPR failures "${failures} + 1")
        endif()
      endforeach()
      math(EXPR compared "${compared} + 1")
    endif()
    # each gated unit by its own gate on its targets, byte for byte elsewhere
    foreach(arm IN LISTS armsHere)
      list(FIND gated "${arm}" at)
      if(at GREATER -1)
        gate_arm("${tag} ${arm}" "${de}" "${OUT}/${index}-${s}-${arm}" "${arm}")
      endif()
    endforeach()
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
if(nativeTotal EQUAL 0)
  message(SEND_ERROR "no native draw in a native arm over the list (the path did not run)")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_release_mali_gate: ${failures} failures")
endif()
message(STATUS "rd_release_mali_gate: ${compared} fixture settings compared, ${oneTotal} pairs "
               "in one pass at the release's defaults, ${nativeTotal} native draws in the "
               "native arms")
