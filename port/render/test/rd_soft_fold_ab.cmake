# rd_soft_fold_ab, rd_soft_fold_sabotage and rd_soft_fold_drift: the screen softening's composite
# applied in the reduction (port/render/rd_soft_fold.c, soft_fold_ps; docs/port/RENDER_PERF.md,
# "The softening in the reduction") against its own pass on SCENE, on every fixture of the list
# (port/render/test/fixtures/lists/soft_fold.txt: committed frames with no art,
# docs/port/TESTING_FIXTURES.md), rd_replay_tool --pass-dump --stats, arm 0 ICO_RD_SOFT_FOLD=0
# against arm 1 ICO_RD_SOFT_FOLD=1 (=sabotage in MODE sabotage), at:
#   p4xl    the Pixel 4 XL's Enhanced at its window (3040x1440, full height) under the tile
#           class's fakes without the local read (ICO_VK_FAKE_LIMITS=moltenvk
#           ICO_VK_FAKE_NO_DST=1, as its driver): the reduction reads SCENE texel for texel;
#   nodual  the same without dual-source blending (ICO_VK_FAKE_NO_DUAL=1: the composites'
#           two-pass blend, the start-up check through it);
#   orig    Original 4:3 at 1x: the reduction's GS sprite model, nothing folded; no --present,
#           so the targets alone (no PRESENT.png);
#   desk2x  Enhanced 2x at 4:3, full height: a whole scale, the reduction's sample between two
#           texels (not one SCENE texel a DISPLAY texel at a whole offset), nothing folded;
#   gl      (MODE gl, rd_soft_fold_gl) the Pixel 4 XL's resolution on OpenGL (llvmpipe): the
#           AA targets at t2 and t3 sampled through s1 (gl_resource.c gl_texture_sampler: the
#           lowest sampler slot), the GLSL translation's combined samplers.
# MODE ab, per fixture and setting:
#   - arm 0 "stats: soft fold off" with none applied; arm 1 "on (start-up check passed", at p4xl
#     and nodual its words naming the case at SCENE's own size ("SCENE's own 3.7..");
#   - no "the reduction took another way" in arm 1 (a planned fold the reduction left);
#   - where arm 1 folded: fewer passes and fewer draws than arm 0, and every PNG of --pass-dump
#     and the presented picture (where the setting has --present) within RD_SOFT_FOLD_TINT_LEVELS (3) of arm 0's on every channel
#     (png_level_diff.py; SCENE drawn with its owed softening at the read, the channels apart
#     counted and printed); where it folded nothing, every PNG byte for byte, the reason printed;
#   - the path ran: at p4xl and nodual arm 1 shows the softenings the fixture declares
#     (soft_fold_seen) and applies them (soft_fold_taken); a fixture no setting ran fails;
#   - over the list, at p4xl and nodual at least one softening applied.
# MODE sabotage (rd_soft_fold_sabotage): p4xl and nodual, arm 1 ICO_RD_SOFT_FOLD=sabotage: the
# start-up check's fold arm draws the second composite at a FIX 16 higher, the gate refuses it:
# arm 1 "off" with "failed in case", none applied, every PNG byte for byte, the softenings seen.
# MODE gl: MODE ab's rules at the gl setting alone.
# MODE drift (rd_soft_fold_drift): p4xl, the fixtures whose line holds the word drift (a motion
# blur: DISPLAY its history), --repeat 12: the picture after twelve replays of the frame, each
# reading the DISPLAY the one before left, every PNG and the presented picture within
# RD_SOFT_FOLD_DRIFT_LEVELS (6) of arm 0's, the fold applied in the last replay.
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures' folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DPY=<python3>
# -DDIFF=<png_level_diff.py> -DOUT=<a folder> -DMODE=ab|sabotage|drift
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
rd_fixture_list("${LIST}" names)
list(LENGTH names ndumps)

# rd_soft_fold.h RD_SOFT_FOLD_TINT_LEVELS: two levels on the softened texel, the fixtures'
# reduction tints up to 156 / 128 on DISPLAY and the present
set(gateLevels 3)
set(driftLevels 6) # rd_soft_fold.h RD_SOFT_FOLD_DRIFT_LEVELS
set(args_p4xl --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
set(args_nodual ${args_p4xl})
set(args_orig --aspect 4:3)
set(args_desk2x --enhanced --resolution 2x --aspect 1.3333 --full-height --present 1280x960)
set(env_p4xl ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(env_nodual ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1)
set(env_orig "")
set(env_desk2x "")
set(args_gl ${args_p4xl} --backend opengl)
set(env_gl "")
set(arm0 ICO_RD_SOFT_FOLD=0)
set(arm1 ICO_RD_SOFT_FOLD=1)
set(extra "")
if(MODE STREQUAL "sabotage")
  set(settings p4xl nodual)
  set(arm1 ICO_RD_SOFT_FOLD=sabotage)
elseif(MODE STREQUAL "drift")
  set(settings p4xl)
  set(extra --repeat 12)
elseif(MODE STREQUAL "gl")
  set(settings gl)
else()
  set(settings p4xl nodual orig desk2x)
endif()
set(needTaken p4xl nodual gl)

# (the output's semicolons read as commas: the list separator replaced)
set(foldRe "stats: soft fold (on|off) \\(start-up check ([^)]*)\\): ([0-9]+) softenings applied in the reduction of ([0-9]+)[;,]")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(diffRe "png_level_diff: [0-9]+ x [0-9]+, ([0-9]+) channels: ([0-9]+) equal, ([0-9]+) one level apart, ([0-9]+) more \\(largest ([0-9]+)\\)")
foreach(s IN LISTS settings)
  set(seen_${s} 0)
  set(taken_${s} 0)
endforeach()

foreach(index IN LISTS names)
  rd_fixture_expand(${index} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${index})
  if(MODE STREQUAL "drift")
    rd_fixture_list_word(${index} drift isDrift)
    if(NOT isDrift)
      continue()
    endif()
  endif()
  set(checked FALSE)
  foreach(s IN LISTS settings)
    set(skipped FALSE)
    foreach(arm 0 1)
      set(env ${env_${s}} ${arm${arm}})
      set(dir "${OUT}/${index}-${s}-${arm}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env}
                              "${TOOL}" "${dump}" - --pass-dump "${dir}" --stats
                              ${args_${s}} ${extra}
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
      if(NOT rc EQUAL 0 OR NOT flat MATCHES "${foldRe}")
        message(SEND_ERROR "${index} ${s} arm ${arm}: exit ${rc}, no soft fold line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${foldRe}" m "${flat}")
      set(word_${arm} "${CMAKE_MATCH_1}")
      set(check_${arm} "${CMAKE_MATCH_2}")
      set(taken_${arm} "${CMAKE_MATCH_3}")
      set(seen_${arm} "${CMAKE_MATCH_4}")
      set(out_${arm} "${out}")
      set(err_${arm} "${err}")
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
    set(checked TRUE)
    set(why "")
    if("${err_1}${out_1}" MATCHES "soft fold: a picture's softening drawn in its own pass on SCENE: ([^(\n]*)")
      set(why " (${CMAKE_MATCH_1})")
    endif()
    # the path ran: the softenings the fixture declares, applied
    list(FIND needTaken "${s}" at)
    if(at GREATER_EQUAL 0)
      if(MODE STREQUAL "sabotage")
        rd_fixture_require(${index} "${out_1}" soft_fold_seen)
      elseif(MODE STREQUAL "ab" OR MODE STREQUAL "gl")
        rd_fixture_require(${index} "${out_1}" soft_fold_seen soft_fold_taken)
      endif()
    endif()
    # the words and the counts
    if(NOT word_0 STREQUAL "off" OR NOT taken_0 EQUAL 0)
      message(SEND_ERROR "${tag}: arm 0 (${arm0}) says ${word_0} with ${taken_0} softenings applied in the reduction")
      math(EXPR failures "${failures} + 1")
    endif()
    if(MODE STREQUAL "sabotage")
      if(NOT word_1 STREQUAL "off" OR NOT taken_1 EQUAL 0 OR NOT check_1 MATCHES "^failed in case")
        message(SEND_ERROR "${tag}: the sabotaged start-up check says \"${check_1}\", the fold ${word_1}, ${taken_1} applied (want failed in case, off, 0)")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(NOT word_1 STREQUAL "on" OR NOT check_1 MATCHES "^passed")
      message(SEND_ERROR "${tag}: arm 1 (${arm1}) says ${word_1} (start-up check ${check_1}): want on, passed")
      math(EXPR failures "${failures} + 1")
    elseif((s STREQUAL "p4xl" OR s STREQUAL "nodual") AND NOT check_1 MATCHES "SCENE's own [0-9]")
      # the gate measured at SCENE's own size and scale too, not the two
      # phone scales alone (the third render review's M2)
      message(SEND_ERROR "${tag}: arm 1's start-up check (${check_1}) has no case at SCENE's own size")
      math(EXPR failures "${failures} + 1")
    endif()
    if("${err_1}${out_1}" MATCHES "soft fold: the reduction took another way \\(([^)]*)\\)")
      message(SEND_ERROR "${tag}: a planned fold the reduction did not take (${CMAKE_MATCH_1}): the picture lacks the softening")
      math(EXPR failures "${failures} + 1")
    endif()
    if(draws_0 LESS 0 OR draws_1 LESS 0)
      message(SEND_ERROR "${tag}: no draws line")
      math(EXPR failures "${failures} + 1")
    endif()
    set(folded FALSE)
    if(taken_1 GREATER 0)
      set(folded TRUE)
      if(NOT MODE STREQUAL "drift" AND (NOT passes_1 LESS passes_0 OR NOT draws_1 LESS draws_0))
        message(SEND_ERROR "${tag}: folded with passes ${passes_0} -> ${passes_1}, draws ${draws_0} -> ${draws_1} (want fewer of both)")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(MODE STREQUAL "drift")
      message(SEND_ERROR "${tag}: the last replay applied no softening in the reduction${why}")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR seen_${s} "${seen_${s}} + ${seen_1}")
    math(EXPR taken_${s} "${taken_${s}} + ${taken_1}")
    # every target and the presented picture (PRESENT.png: under --pass-dump the tool writes the
    # present there, from its second context, and no output PNG; rd_replay_tool.c): byte for byte
    # where nothing was folded, else within the gate (the drift's bound after the repeats)
    set(bound ${gateLevels})
    if(MODE STREQUAL "drift")
      set(bound ${driftLevels})
    endif()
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
    # the present is written only where the setting asks for one (--present WxH: the tool's
    # second context, rd_replay_tool.c); orig asks for none (18 targets, no PRESENT.png)
    list(FIND pngs0 PRESENT.png atPresent)
    list(FIND args_${s} --present wantPresent)
    if(wantPresent GREATER -1 AND atPresent LESS 0)
      message(SEND_ERROR "${tag}: no presented picture (PRESENT.png) written")
      math(EXPR failures "${failures} + 1")
    endif()
    set(pairs "")
    foreach(png IN LISTS pngs0)
      list(APPEND pairs "${d0}/${png}|${d1}/${png}|${png}")
    endforeach()
    foreach(pair IN LISTS pairs)
      string(REPLACE "|" ";" pp "${pair}")
      list(GET pp 0 a)
      list(GET pp 1 b)
      list(GET pp 2 what)
      if(NOT EXISTS "${a}" OR NOT EXISTS "${b}")
        message(SEND_ERROR "${tag}: ${what} written by one arm alone")
        math(EXPR failures "${failures} + 1")
        continue()
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${a}" "${b}" RESULT_VARIABLE same)
      if(same EQUAL 0)
        continue()
      endif()
      if(NOT folded OR MODE STREQUAL "sabotage")
        message(SEND_ERROR "${tag}: ${what} differs where nothing was folded${why}: it must be the same bytes")
        math(EXPR failures "${failures} + 1")
        continue()
      endif()
      execute_process(COMMAND "${PY}" -I "${DIFF}" "${a}" "${b}"
                      RESULT_VARIABLE rcDiff OUTPUT_VARIABLE outDiff)
      string(STRIP "${outDiff}" outDiff)
      if(NOT rcDiff EQUAL 0 OR NOT outDiff MATCHES "${diffRe}")
        message(SEND_ERROR "${tag}: ${what} differs and cannot be measured: ${outDiff}")
        math(EXPR failures "${failures} + 1")
        continue()
      endif()
      set(largest "${CMAKE_MATCH_5}")
      message(STATUS "  ${tag} ${what}: ${outDiff}")
      if(largest GREATER bound)
        message(SEND_ERROR "${tag}: ${what} ${largest} levels from the composites' own pass (the bound ${bound})")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
    message(STATUS "${tag}: ${np} targets, ${seen_1} softenings seen, ${taken_1} applied in the reduction${why}; passes ${passes_0} -> ${passes_1}, draws ${draws_0} -> ${draws_1}")
  endforeach()
  if(NOT checked)
    message(SEND_ERROR "${index}: no setting ran it (each drawn narrower than its aspect)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
foreach(s IN LISTS settings)
  message(STATUS "rd_soft_fold_${MODE} ${s}: ${taken_${s}} of ${seen_${s}} softenings applied in the reduction over ${ndumps} fixtures")
  list(FIND needTaken "${s}" at)
  if(at GREATER_EQUAL 0 AND seen_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no softening seen over the list")
    math(EXPR failures "${failures} + 1")
  endif()
  if(at GREATER_EQUAL 0 AND NOT MODE STREQUAL "sabotage" AND taken_${s} EQUAL 0)
    message(SEND_ERROR "${s}: no softening applied in the reduction over the list")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_soft_fold_${MODE}: ${failures} failures over ${ndumps} fixtures")
endif()
