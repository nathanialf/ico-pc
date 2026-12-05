# rd_sprite_straight_ab: the reduction, the shadow levels and composites, the softening's composites,
# the untextured sprites, the softening in the reduction, the present and the reduction with the
# fades fold drawn by the straight-line entries of their per-draw cases (port/render/rd_sprite_straight.c, port/shaders/sprite_straight.hlsl,
# blit_straight.hlsl) against their lean entries (sprite_reduce_ps, sprite_comp_ps,
# sprite_comp_date_ps, sprite_flat_ps, soft_fold_ps, blit_ps), byte for byte, on two fixtures of
# the list (port/render/test/fixtures/lists/sprite_straight.txt), rd_replay_tool --pass-dump
# --present --stats, arm 0 ICO_RD_SPRITE_STRAIGHT=0 against arm 1 ICO_RD_SPRITE_STRAIGHT=1
# (ICO_RD_SPRITE_STRAIGHT=sabotage with -DSABOTAGE=1), both arms ICO_RD_COMP_SPEC=1 (the shadow
# composites and levels by their lean entry, which the straight-line entries turn), at:
#   p4xl     the Pixel 4 XL's Enhanced window (3040x1440, full height) under the tile class's fakes
#            (ICO_VK_FAKE_LIMITS=moltenvk);
#   p4xlnd   the same without the local read (ICO_VK_FAKE_NO_DST=1: the shadow composites under
#            DATE by the snapshot, sprite_comp_date_ps, as on the phone);
#   p4xlfold the same with the softening in the reduction (ICO_RD_SOFT_FOLD=1; on by default in
#            every build, so every other setting here turns it off with ICO_RD_SOFT_FOLD=0: the
#            softening's composites drawn in their own pass, for the softcomp group);
#   desk2x   Enhanced 2x at 4:3, full height (lavapipe's desktop class);
#   nodual   the Pixel 4 XL's setting without dual-source blending (ICO_VK_FAKE_NO_DUAL=1: the
#            _nodual twins, the two-pass blend's passes).
# With -DSABOTAGE=1, p4xl and nodual.  Per fixture and setting, for each group (its own --stats
# line: reduce, softcomp, shadow, flat, fold, present, reducefades): every PNG the same bytes (the present's
# too); the same passes and draws; the same draws seen; arm 0 off with none turned; arm 1 on and
# passed with none more than seen (sabotage: off, its self-test failed at texel or not run, none
# turned; the sprites' and the present's self-tests failed at texel).  Over the list, without the
# sabotage, at least one draw of each group turned: reduce, softcomp, flat and present at p4xl,
# shadow at p4xlnd, fold at p4xlfold, reducefades at desk2x (the path ran; the present counted from its own context's
# once line, "sprite straight: the present by blit_copy_ps, frame", the stats being the first
# context's).  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures' folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
rd_fixture_list("${LIST}" names)
# the A/B on the list's first fixture (the lightning: every group but reducefades) at every
# setting but desk2x and fx-vu-3086 (list 11's fades folded into the reduction) at desk2x alone; the sabotage
# on the first (the mutation is the unit's start-up check's, refused the same on every frame).
# Both arms ask for the lamps' start-up check, the lean entries' the unit turns (the reduction
# above 1x, soft, flat, the softening fold, the reduction in float) and the unit's alone (each runs
# inside the lamps'; the others cost about 25 s a run and leave their units off in both arms alike)
if(SABOTAGE)
  list(GET names 0 names)
else()
  list(GET names 0 firstName)
  set(names ${firstName} fx-vu-3086)
endif()
list(GET names 0 firstName)
list(LENGTH names ndumps)

set(args_p4xl --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
set(args_p4xlnd ${args_p4xl})
set(args_p4xlfold ${args_p4xl})
set(args_desk2x --enhanced --resolution 2x --aspect 1.3333 --full-height --present 1280x960)
set(args_nodual ${args_p4xl})
set(env_p4xl ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_SOFT_FOLD=0)
set(env_p4xlnd ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_RD_SOFT_FOLD=0)
set(env_p4xlfold ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_SOFT_FOLD=1)
set(env_desk2x ICO_RD_SOFT_FOLD=0)
set(env_nodual ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DUAL=1 ICO_RD_SOFT_FOLD=0)
# -DSETTINGS (without the sabotage; default "p4xl p4xlnd p4xlfold desk2x nodual"): the settings
# this run replays, so the suite runs p4xl, p4xlnd and p4xlfold in rd_sprite_straight_ab and
# nodual and desk2x in rd_sprite_straight_ab_nd (each under two minutes on lavapipe, the merge
# check's budget); a group whose setting (need_ below) is not in the run is not required there
string(REPLACE " " ";" SETTINGS "${SETTINGS}") # -DSETTINGS: names split by spaces
if(SABOTAGE)
  set(settings p4xl nodual)
elseif(SETTINGS)
  set(settings ${SETTINGS})
else()
  set(settings p4xl p4xlnd p4xlfold desk2x nodual)
endif()
list(FIND settings desk2x atDesk)
if(atDesk EQUAL -1)
  list(GET names 0 names) # fx-vu-3086 is replayed at desk2x alone
  set(ndumps 1)
endif()
set(arm0 ICO_RD_SPRITE_STRAIGHT=0)
if(SABOTAGE)
  set(arm1 ICO_RD_SPRITE_STRAIGHT=sabotage)
else()
  set(arm1 ICO_RD_SPRITE_STRAIGHT=1)
endif()
set(groups reduce softcomp shadow flat fold present reducefades)
# the shadow composites and levels by their own entry in both arms (ICO_RD_COMP_SPEC=1: the tool
# runs rd_comp_spec.c's self-test only where the word is set; without it every composite and level
# is kept on sprite_ps, "comp spec off (self-test not run)", so no lean entry's bind is there for the
# straight-line entries of the shadow and reduce groups to turn)
set(held ICO_RD_COMP_SPEC=1)
# where each group must have turned a draw over the list (the path ran)
set(need_reduce p4xl)
set(need_softcomp p4xl)
set(need_shadow p4xlnd)
set(need_flat p4xl)
set(need_fold p4xlfold)
set(need_present p4xl)
# the reduction with the fades fold: a 4:3 fixture whose list 11 ends in fade sprites, folded into
# the reduction at Enhanced 2x (the fades fold on by default, the softening off there)
set(need_reducefades desk2x)

# (the output's semicolons read as commas: the list separator replaced)
# (the self-test's words greedily within the line: a line a group, its words name no bracket)
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
foreach(g IN LISTS groups)
  set(re_${g} "stats: sprite straight ${g} (on|off) \\(self-test ([^\n]*)\\): ([0-9]+) of ([0-9]+) turned")
  foreach(s IN LISTS settings)
    set(taken_${g}_${s} 0)
  endforeach()
endforeach()

foreach(index IN LISTS names)
  rd_fixture_expand(${index} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${index})
  set(checked FALSE)
  foreach(s IN LISTS settings)
    if(index STREQUAL firstName AND s STREQUAL "desk2x")
      continue()
    endif()
    if(NOT index STREQUAL firstName AND NOT s STREQUAL "desk2x")
      continue()
    endif()
    set(skipped FALSE)
    foreach(arm 0 1)
      set(env ${env_${s}} ${held} ${arm${arm}} "ICO_RD_CHECKS_ONLY=lamps,reduce above 1x,soft,flat,soft fold,reduce float,sprite straight")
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
      file(WRITE "${dir}.txt" "${out}\n--- stderr ---\n${err}")
      set(log_${arm} "${out}${err}")
      if(NOT rc EQUAL 0)
        message(SEND_ERROR "${index} ${s} arm ${arm}: exit ${rc} (${dir}.txt)")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      foreach(g IN LISTS groups)
        if(NOT flat MATCHES "${re_${g}}")
          message(SEND_ERROR "${index} ${s} arm ${arm}: no sprite straight ${g} line (${dir}.txt)")
          math(EXPR failures "${failures} + 1")
          set(skipped TRUE)
          break()
        endif()
        set(word_${g}_${arm} "${CMAKE_MATCH_1}")
        set(test_${g}_${arm} "${CMAKE_MATCH_2}")
        set(taken_${g}_${arm} "${CMAKE_MATCH_3}")
        set(seen_${g}_${arm} "${CMAKE_MATCH_4}")
      endforeach()
      if(skipped)
        break()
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
    if(NOT draws_0 EQUAL draws_1 OR NOT passes_0 EQUAL passes_1 OR draws_0 LESS 0)
      message(SEND_ERROR "${tag}: draws ${draws_0}/${draws_1}, passes ${passes_0}/${passes_1} (arm 0/arm 1: want the same: an entry changes a pipeline's fragment module alone)")
      math(EXPR failures "${failures} + 1")
    endif()
    set(report "")
    foreach(g IN LISTS groups)
      if(NOT seen_${g}_0 EQUAL seen_${g}_1)
        message(SEND_ERROR "${tag} ${g}: seen ${seen_${g}_0}/${seen_${g}_1} (want the same)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(NOT word_${g}_0 STREQUAL "off" OR NOT taken_${g}_0 EQUAL 0)
        message(SEND_ERROR "${tag} ${g}: arm 0 (${arm0}) says ${word_${g}_0} with ${taken_${g}_0} turned (want off, 0)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(SABOTAGE)
        set(want_failed TRUE)
        if(g STREQUAL "fold")
          set(want_failed FALSE) # the fold is off at these settings: its self-test not run
        endif()
        if(NOT word_${g}_1 STREQUAL "off" OR NOT taken_${g}_1 EQUAL 0 OR
           (want_failed AND NOT test_${g}_1 MATCHES "^failed at texel"))
          message(SEND_ERROR "${tag} ${g}: arm 1 (${arm1}) says ${word_${g}_1} (self-test ${test_${g}_1}) with ${taken_${g}_1} turned (want off, failed at texel, 0)")
          math(EXPR failures "${failures} + 1")
        endif()
      elseif(test_${g}_1 MATCHES "^passed")
        if(NOT word_${g}_1 STREQUAL "on" OR taken_${g}_1 GREATER seen_${g}_1)
          message(SEND_ERROR "${tag} ${g}: arm 1 says ${word_${g}_1} (self-test ${test_${g}_1}) with ${taken_${g}_1} of ${seen_${g}_1} turned (want on, none more than seen)")
          math(EXPR failures "${failures} + 1")
        endif()
      elseif(NOT taken_${g}_1 EQUAL 0)
        message(SEND_ERROR "${tag} ${g}: self-test ${test_${g}_1}, yet ${taken_${g}_1} turned")
        math(EXPR failures "${failures} + 1")
      else()
        message(STATUS "${tag} ${g}: its self-test ${test_${g}_1}: none turned")
      endif()
      math(EXPR taken_${g}_${s} "${taken_${g}_${s}} + ${taken_${g}_1}")
      string(APPEND report " ${g} ${taken_${g}_1} of ${seen_${g}_1}")
    endforeach()
    # the present: drawn in the tool's second context (--pass-dump with --present: PRESENT.png from a
    # renderer made again after the stats were printed), so the stats line's present counts are the
    # first context's, where nothing is presented; the unit's once line of the second context says
    # the present was drawn by the entry
    set(presentLine "sprite straight: the present by blit_copy_ps, frame")
    string(FIND "${log_0}" "${presentLine}" presAt0)
    string(FIND "${log_1}" "${presentLine}" presAt1)
    if(presAt0 GREATER_EQUAL 0)
      message(SEND_ERROR "${tag} present: arm 0 (${arm0}) drew the present by blit_copy_ps")
      math(EXPR failures "${failures} + 1")
    endif()
    if(presAt1 GREATER_EQUAL 0)
      if(SABOTAGE)
        message(SEND_ERROR "${tag} present: the sabotaged arm drew the present by blit_copy_ps")
        math(EXPR failures "${failures} + 1")
      else()
        math(EXPR taken_present_${s} "${taken_present_${s}} + 1")
        string(APPEND report " (the present's context: by blit_copy_ps)")
      endif()
    endif()
    # every target byte for byte, the present's among them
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
    if(NOT EXISTS "${d0}/PRESENT.png")
      message(SEND_ERROR "${tag}: no PRESENT.png (the present not drawn)")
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
    message(STATUS "${tag}: ${np} targets; turned:${report}")
  endforeach()
  if(NOT checked)
    message(SEND_ERROR "${index}: no setting ran it (each drawn narrower than its aspect)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
foreach(g IN LISTS groups)
  foreach(s IN LISTS settings)
    message(STATUS "rd_sprite_straight_ab ${g} ${s}: ${taken_${g}_${s}} turned over ${ndumps} fixtures")
  endforeach()
  list(FIND settings "${need_${g}}" atNeed)
  if(NOT SABOTAGE AND NOT atNeed EQUAL -1 AND taken_${g}_${need_${g}} EQUAL 0)
    message(SEND_ERROR "${g}: none turned at ${need_${g}} over the list (the path did not run)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_sprite_straight_ab: ${failures} failures over ${ndumps} fixtures")
endif()
