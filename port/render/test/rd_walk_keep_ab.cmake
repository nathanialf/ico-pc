# rd_walk_keep_ab: the VU passes' DrawCBs kept by their every input word
# (port/render/rd_walk_keep.h; docs/port/RENDER_PERF.md "A VU pass's DrawCB
# kept by its inputs") against every DrawCB filled (ICO_RD_WALKKEEP=0), byte
# for byte, with the tests' command fold on (ICO_RHI_FOLD=1,
# port/rhi/rhi_fold.h: every recorded command with its arguments, and every
# byte the frame wrote into its upload buffers, the uniform blocks among
# them) and the cull off (ICO_RD_CULL=off: every draw replayed).
#   1. Every Mali line of LIST (lists/walkkeep.txt: issue 179's Mali-G52
#      frames) under a Mali-G68's limits without dual-source blending
#      (ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_NO_DUAL=1), --repeat 2 (the
#      second picture's DrawCBs kept from the first's): on, off and checked
#      (ICO_RD_WALKKEEP=check: every kept DrawCB filled again and compared):
#      rd_replay_tool --pass-dump --stats.  Every target's PNG equal byte
#      for byte; the two folds ("stats: command fold H over N calls, bytes
#      fold B over M bytes") equal; the DrawCBs asked the same ("stats: VU
#      DrawCBs: A asked, R in the memo's reach, K kept ..."), none kept when
#      off, the on run's kept at least the line's vu_cbs_kept (the path
#      ran), "0 differ" in the check run; the commands' VuCB copies ("the
#      commands' VuCB copies N of the copying form's M") the same on and
#      off and N below M (the copies left out of the walk; counted at the
#      next replay's start, so over the first of the two pictures).  Where the folds
#      differ both runs are made again: each side the same again is a
#      failure; a side whose fold moved is a host whose command stream is
#      not steady from run to run and is named, not failed; at least one
#      fixture must compare steady.
#   2. The mutation (the line's word `mutation`): checked, with key word 14
#      (the pass's flags) left out of the key (ICO_RD_WALKKEEP_DROP=14):
#      the check run must find differing DrawCBs.
#   3. The sabotage arm (the line's word `sabotage`): on, with every kept
#      DrawCB stored with a flag bit flipped (ICO_RD_WALKKEEP_SABOTAGE=1):
#      the start's check must refuse it ("(off: the start's check)") and the
#      pictures must be the memo-off run's.
#   4. Every `plain` line (the other suites' fixtures) at the tool's
#      defaults, on and off: the PNGs, folds, DrawCBs asked and copies as
#      in 1.
# No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DOUT=<a folder the test may write> -DLIST=<list>
# -DFIXTURE_TOOL=... -DFIXTURES=... -DFIXTURE_HELPERS=...
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
set(steady 0)
set(unsteady "")
set(compared 0)
# (the output's semicolons are list separators: flattened to commas, so the
# regexes match [;,]; no [^)]* over a line with brackets)
set(cbRe "stats: VU DrawCBs: ([0-9]+) asked, ([0-9]+) in the memo's reach, ([0-9]+) kept from an equal key, ([0-9]+) checked, ([0-9]+) differ \\(([a-z:' ]+)\\)[;,] the commands' VuCB copies ([0-9]+) of the copying form's ([0-9]+) over ([0-9]+) replays")
set(foldRe "stats: command fold ([0-9a-f]+) over ([0-9]+) calls, bytes fold ([0-9a-f]+) over ([0-9]+) bytes")
set(foldNote "note: ICO_RHI_FOLD=1: every replay timed pass by pass")

# one run: its output (flattened)
function(keepRun dump dir mode extraEnv args outVar)
  file(REMOVE_RECURSE "${dir}")
  file(MAKE_DIRECTORY "${dir}")
  set(e ICO_RHI_FOLD=1 ICO_RD_CULL=off ICO_RD_WALKKEEP=${mode} ${extraEnv})
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${e} "${TOOL}" "${dump}" /dev/null
                          --pass-dump "${dir}" --stats ${args}
                  RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    set(${outVar} "SKIP" PARENT_SCOPE)
    return()
  endif()
  if(NOT rc EQUAL 0)
    message(SEND_ERROR "${dump}: ICO_RD_WALKKEEP=${mode}: exit ${rc}:\n${o}\n${err}")
    set(${outVar} "FAIL" PARENT_SCOPE)
    return()
  endif()
  string(REPLACE ";" "," flat "${o}")
  set(${outVar} "${flat}" PARENT_SCOPE)
endfunction()

# the figures of a run's output into <prefix>_fold, _asked, _reach, _kept,
# _checked, _differ, _tag, _copies, _copiesStack (empty where missing)
macro(keepFigures prefix text)
  foreach(_kf fold asked reach kept checked differ tag copies copiesStack)
    set(${prefix}_${_kf} "")
  endforeach()
  if("${text}" MATCHES "${foldRe}")
    set(${prefix}_fold "${CMAKE_MATCH_1}/${CMAKE_MATCH_2}/${CMAKE_MATCH_3}/${CMAKE_MATCH_4}")
  endif()
  if("${text}" MATCHES "${cbRe}")
    set(${prefix}_asked "${CMAKE_MATCH_1}")
    set(${prefix}_reach "${CMAKE_MATCH_2}")
    set(${prefix}_kept "${CMAKE_MATCH_3}")
    set(${prefix}_checked "${CMAKE_MATCH_4}")
    set(${prefix}_differ "${CMAKE_MATCH_5}")
    set(${prefix}_tag "${CMAKE_MATCH_6}")
    set(${prefix}_copies "${CMAKE_MATCH_7}")
    set(${prefix}_copiesStack "${CMAKE_MATCH_8}")
  endif()
endmacro()

# every PNG of dir a the same bytes in dir b
function(samePngs name a b failVar)
  set(f ${${failVar}})
  file(GLOB pngs RELATIVE "${a}" "${a}/*.png")
  list(LENGTH pngs n)
  if(n EQUAL 0)
    message(SEND_ERROR "${name}: no target written")
    math(EXPR f "${f} + 1")
  endif()
  foreach(png IN LISTS pngs)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${a}/${png}" "${b}/${png}"
                    RESULT_VARIABLE same)
    if(NOT same EQUAL 0)
      message(SEND_ERROR "${name}: ${png} differs between the memo on and off")
      math(EXPR f "${f} + 1")
    endif()
  endforeach()
  set(${failVar} ${f} PARENT_SCOPE)
endfunction()

# one fixture's on and off runs (and check where asked): the comparisons
function(keepPair name dump tag extraEnv args withCheck failVar steadyVar unsteadyVar
         comparedVar keptVar)
  set(f ${${failVar}})
  set(dOn "${OUT}/${tag}-${name}-on")
  set(dOff "${OUT}/${tag}-${name}-off")
  keepRun("${dump}" "${dOn}" 1 "${extraEnv}" "${args}" on)
  if(on STREQUAL "SKIP")
    set(${failVar} "SKIP" PARENT_SCOPE)
    return()
  endif()
  keepRun("${dump}" "${dOff}" 0 "${extraEnv}" "${args}" off)
  if(on STREQUAL "FAIL" OR off STREQUAL "FAIL")
    math(EXPR f "${f} + 1")
    set(${failVar} ${f} PARENT_SCOPE)
    return()
  endif()
  keepFigures(a "${on}")
  keepFigures(b "${off}")
  if(a_fold STREQUAL "" OR b_fold STREQUAL "" OR a_asked STREQUAL "" OR b_asked STREQUAL "")
    message(SEND_ERROR "${name} (${tag}): no fold or DrawCB line:\n${on}")
    math(EXPR f "${f} + 1")
    set(${failVar} ${f} PARENT_SCOPE)
    return()
  endif()
  samePngs("${name} (${tag})" "${dOn}" "${dOff}" f)
  if(NOT a_asked EQUAL b_asked OR NOT b_kept EQUAL 0 OR NOT a_tag STREQUAL "on" OR
     NOT b_tag STREQUAL "off")
    message(SEND_ERROR "${name} (${tag}): ${a_asked} DrawCBs asked on (${a_tag}), ${b_asked} off "
                       "(${b_tag}, ${b_kept} kept: 0 wanted)")
    math(EXPR f "${f} + 1")
  endif()
  # (the copies are handed over at the next replay's start: a run of one
  # picture may count none; the Mali runs' two pictures must)
  set(copiesWrong FALSE)
  if(NOT a_copies STREQUAL b_copies OR NOT a_copiesStack STREQUAL b_copiesStack OR
     a_copiesStack STREQUAL "")
    set(copiesWrong TRUE)
  elseif(a_copiesStack GREATER 0 AND NOT a_copies LESS a_copiesStack)
    set(copiesWrong TRUE)
  elseif(withCheck AND NOT a_copiesStack GREATER 0)
    set(copiesWrong TRUE)
  endif()
  if(copiesWrong)
    message(SEND_ERROR "${name} (${tag}): the commands' VuCB copies ${a_copies} of "
                       "${a_copiesStack} on, ${b_copies} of ${b_copiesStack} off (the same, and "
                       "fewer than the copying form's, wanted)")
    math(EXPR f "${f} + 1")
  endif()
  set(s ${${steadyVar}})
  set(u "${${unsteadyVar}}")
  foreach(side IN ITEMS on off)
    if(NOT "${${side}}" MATCHES "${foldNote}")
      message(SEND_ERROR "${name} (${tag}): the ${side} run did not say every replay is timed "
                         "pass by pass under the fold ('${foldNote}')")
      math(EXPR f "${f} + 1")
    endif()
  endforeach()
  if(a_fold STREQUAL b_fold)
    math(EXPR s "${s} + 1")
  else()
    keepRun("${dump}" "${dOn}2" 1 "${extraEnv}" "${args}" on2)
    keepRun("${dump}" "${dOff}2" 0 "${extraEnv}" "${args}" off2)
    keepFigures(d "${on2}")
    keepFigures(c "${off2}")
    set(moved "")
    if(NOT d_fold STREQUAL a_fold)
      list(APPEND moved "on (${a_fold}, again ${d_fold})")
    endif()
    if(NOT c_fold STREQUAL b_fold)
      list(APPEND moved "off (${b_fold}, again ${c_fold})")
    endif()
    if(moved STREQUAL "")
      message(SEND_ERROR "${name} (${tag}): the command or bytes fold differs, on ${a_fold}, "
                         "off ${b_fold} (each side steady)")
      math(EXPR f "${f} + 1")
    else()
      list(APPEND u "${name} (${tag})")
      string(REPLACE ";" " and " movedText "${moved}")
      message(STATUS "${name} (${tag}): the fold is not steady from run to run here: "
                     "${movedText}: the PNGs and DrawCBs compared alone")
    endif()
  endif()
  if(withCheck)
    keepRun("${dump}" "${OUT}/${tag}-${name}-check" check "${extraEnv}" "${args}" chk)
    keepFigures(k "${chk}")
    if(k_differ STREQUAL "" OR NOT k_differ EQUAL 0 OR k_checked EQUAL 0 OR
       NOT k_tag STREQUAL "check")
      message(SEND_ERROR "${name} (${tag}): check (${k_tag}): ${k_checked} kept DrawCBs filled "
                         "again, ${k_differ} differ (some checked and 0 wanted)")
      math(EXPR f "${f} + 1")
    else()
      samePngs("${name} (${tag}, check)" "${dOn}" "${OUT}/${tag}-${name}-check" f)
    endif()
  endif()
  message(STATUS "${name} (${tag}): ${a_asked} DrawCBs asked, ${a_reach} in the memo's reach, "
                 "${a_kept} kept from an equal key; the commands' VuCB copies ${a_copies} of "
                 "the copying form's ${a_copiesStack}; fold ${a_fold}")
  set(c ${${comparedVar}})
  math(EXPR c "${c} + 1")
  set(${failVar} ${f} PARENT_SCOPE)
  set(${steadyVar} ${s} PARENT_SCOPE)
  set(${unsteadyVar} "${u}" PARENT_SCOPE)
  set(${comparedVar} ${c} PARENT_SCOPE)
  set(${keptVar} "${a_kept}" PARENT_SCOPE)
endfunction()

rd_fixture_list("${LIST}" names)
set(maliEnv ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_NO_DUAL=1)
set(maliRuns 0)
set(plainRuns 0)
foreach(name IN LISTS names)
  rd_fixture_list_props(${name})
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  rd_fixture_list_word(${name} plain isPlain)
  if(isPlain)
    # 4: the other suites' fixtures at the tool's defaults
    keepPair(${name} "${dump}" plain "" "" FALSE failures steady unsteady compared kept)
    if(failures STREQUAL "SKIP")
      return()
    endif()
    math(EXPR plainRuns "${plainRuns} + 1")
    continue()
  endif()
  # 1: the Mali lines
  keepPair(${name} "${dump}" mali "${maliEnv}" "--repeat;2" TRUE failures steady unsteady
           compared kept)
  if(failures STREQUAL "SKIP")
    return()
  endif()
  math(EXPR maliRuns "${maliRuns} + 1")
  rd_fixture_require(${name}
                     "stats: VU DrawCBs: 0 asked, 0 in the memo's reach, ${kept} kept from an equal key"
                     vu_cbs_kept)
  # 2: the mutation
  rd_fixture_list_word(${name} mutation mut)
  if(mut)
    keepRun("${dump}" "${OUT}/mali-${name}-mutation" check "${maliEnv};ICO_RD_WALKKEEP_DROP=14"
            "--repeat;2" m)
    keepFigures(m "${m}")
    if(m_differ STREQUAL "" OR m_differ EQUAL 0)
      message(SEND_ERROR "${name}: key word 14 left out of the key, the check found "
                         "'${m_differ}' differing DrawCBs (some wanted)")
      math(EXPR failures "${failures} + 1")
    else()
      message(STATUS "${name}: key word 14 left out of the key: ${m_differ} of ${m_checked} "
                     "kept DrawCBs differ (the mutation caught)")
    endif()
  endif()
  # 3: the sabotage arm, refused by the start's check
  rd_fixture_list_word(${name} sabotage sab)
  if(sab)
    set(dSab "${OUT}/mali-${name}-sabotage")
    keepRun("${dump}" "${dSab}" 1 "${maliEnv};ICO_RD_WALKKEEP_SABOTAGE=1" "--repeat;2" sb)
    keepFigures(sb "${sb}")
    if(NOT sb_tag STREQUAL "off: the start's check" OR sb_differ STREQUAL "" OR
       sb_differ EQUAL 0)
      message(SEND_ERROR "${name}: the sabotage arm: '${sb_tag}', ${sb_differ} differ (off: the "
                         "start's check, and its refusal counted, wanted)")
      math(EXPR failures "${failures} + 1")
    else()
      samePngs("${name} (sabotage)" "${OUT}/mali-${name}-off" "${dSab}" failures)
      message(STATUS "${name}: the sabotage arm refused by the start's check (${sb_differ} "
                     "differing of ${sb_checked} checked), the pictures the memo-off run's")
    endif()
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")

list(LENGTH unsteady nu)
message(STATUS "rd_walk_keep_ab: ${compared} runs compared (${maliRuns} Mali, ${plainRuns} "
               "plain), the fold steady in ${steady}, not steady in ${nu}: ${unsteady}")
if(steady EQUAL 0)
  message(SEND_ERROR "rd_walk_keep_ab: no fixture's fold was steady: the command stream was "
                     "compared nowhere")
  math(EXPR failures "${failures} + 1")
endif()
if(maliRuns EQUAL 0 OR plainRuns EQUAL 0)
  message(SEND_ERROR "rd_walk_keep_ab: ${maliRuns} Mali and ${plainRuns} plain fixtures run "
                     "(some of each wanted)")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_walk_keep_ab: ${failures} failures")
endif()
