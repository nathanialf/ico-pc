# rd_cmd_skip_ab: the VU draws' plans kept by their every input word
# (port/render/rd_cmd_skip.h; docs/port/RENDER_PERF.md "A VU draw's plan kept
# by its inputs") against every plan planned (ICO_RD_CMDSKIP=0), byte for
# byte, with the tests' command fold on (ICO_RHI_FOLD=1, port/rhi/rhi_fold.h:
# every recorded command with its arguments, and every byte the frame wrote
# into its upload buffers, the uniform blocks among them) and the cull off
# (ICO_RD_CULL=off: every draw replayed).
#   1. Every fixture of FIXTURES/fixtures.txt at the tool's defaults:
#      rd_replay_tool --pass-dump --stats, on and off.  Every target's PNG
#      equal byte for byte; the two folds ("stats: command fold H over N
#      calls, bytes fold B over M bytes") equal; the plans asked the same
#      ("stats: VU plans: A asked, K kept ..."), none kept when off.  Every
#      run says the tool timed every replay pass by pass (its note under
#      ICO_RHI_FOLD=1: the pass stamps in every picture, not in the one the
#      clock picks, rd_perf.c RD_PERF_PASS_EVERY_MS).  Where the folds
#      differ both runs are made again: each side the same again (both
#      steady on this host) is a failure; a side whose fold moved is a host
#      whose command stream is not steady from run to run and is named, the
#      side with it, not failed; at least one fixture must compare steady.
#   2. Every fixture of LIST (lists/cmdskip.txt: issue 179's Mali-G52
#      frames) under a Mali-G68's limits without dual-source blending
#      (ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_NO_DUAL=1: the two-pass blend of
#      that phone), --repeat 2 (the second picture's plans kept from the
#      first's): on, off and checked (ICO_RD_CMDSKIP=check: every kept plan
#      planned again and compared): the PNGs and folds as above, "0 differ"
#      in the check run, and the on run's kept plans at least the list
#      line's vu_plans_kept (the path ran); the VU blocks' copies outside the
#      ring, printed for on and off, the same.
#   3. The mutation: the list's fixture marked `mutation`, checked, with key
#      word 2 (ABE and the blend) left out of the key
#      (ICO_RD_CMDSKIP_DROP=2): the check run must find differing plans.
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
set(planRe "stats: VU plans: ([0-9]+) asked, ([0-9]+) kept from an equal key, ([0-9]+) checked, ([0-9]+) differ \\(([a-z]+)\\)")
set(copyRe "the VU blocks' copies outside the ring ([0-9]+) bytes over ([0-9]+) replays")
set(foldRe "stats: command fold ([0-9a-f]+) over ([0-9]+) calls, bytes fold ([0-9a-f]+) over ([0-9]+) bytes")
set(foldNote "note: ICO_RHI_FOLD=1: every replay timed pass by pass")

# one run: its output (flattened), the folds, the plan counts
function(skipRun dump dir mode extraEnv args outVar)
  file(REMOVE_RECURSE "${dir}")
  file(MAKE_DIRECTORY "${dir}")
  set(e ICO_RHI_FOLD=1 ICO_RD_CULL=off ICO_RD_CMDSKIP=${mode} ${extraEnv})
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${e} "${TOOL}" "${dump}" /dev/null
                          --pass-dump "${dir}" --stats ${args}
                  RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    set(${outVar} "SKIP" PARENT_SCOPE)
    return()
  endif()
  if(NOT rc EQUAL 0)
    message(SEND_ERROR "${dump}: ICO_RD_CMDSKIP=${mode}: exit ${rc}:\n${o}\n${err}")
    set(${outVar} "FAIL" PARENT_SCOPE)
    return()
  endif()
  string(REPLACE ";" "," flat "${o}")
  set(${outVar} "${flat}" PARENT_SCOPE)
endfunction()

# the figures of a run's output into <prefix>_fold, _asked, _kept, _checked,
# _differ, _copies (empty where its line is missing)
macro(skipFigures prefix text)
  set(${prefix}_fold "")
  set(${prefix}_asked "")
  set(${prefix}_kept "")
  set(${prefix}_checked "")
  set(${prefix}_differ "")
  set(${prefix}_copies "")
  if("${text}" MATCHES "${foldRe}")
    set(${prefix}_fold "${CMAKE_MATCH_1}/${CMAKE_MATCH_2}/${CMAKE_MATCH_3}/${CMAKE_MATCH_4}")
  endif()
  if("${text}" MATCHES "${planRe}")
    set(${prefix}_asked "${CMAKE_MATCH_1}")
    set(${prefix}_kept "${CMAKE_MATCH_2}")
    set(${prefix}_checked "${CMAKE_MATCH_3}")
    set(${prefix}_differ "${CMAKE_MATCH_4}")
  endif()
  if("${text}" MATCHES "${copyRe}")
    set(${prefix}_copies "${CMAKE_MATCH_1}/${CMAKE_MATCH_2}")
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
function(skipPair name dump tag extraEnv args withCheck failVar steadyVar unsteadyVar
         comparedVar keptVar)
  set(f ${${failVar}})
  set(dOn "${OUT}/${tag}-${name}-on")
  set(dOff "${OUT}/${tag}-${name}-off")
  skipRun("${dump}" "${dOn}" 1 "${extraEnv}" "${args}" on)
  if(on STREQUAL "SKIP")
    set(${failVar} "SKIP" PARENT_SCOPE)
    return()
  endif()
  skipRun("${dump}" "${dOff}" 0 "${extraEnv}" "${args}" off)
  if(on STREQUAL "FAIL" OR off STREQUAL "FAIL")
    math(EXPR f "${f} + 1")
    set(${failVar} ${f} PARENT_SCOPE)
    return()
  endif()
  skipFigures(a "${on}")
  skipFigures(b "${off}")
  if(a_fold STREQUAL "" OR b_fold STREQUAL "" OR a_asked STREQUAL "" OR b_asked STREQUAL "")
    message(SEND_ERROR "${name} (${tag}): no fold or plan line:\n${on}")
    math(EXPR f "${f} + 1")
    set(${failVar} ${f} PARENT_SCOPE)
    return()
  endif()
  samePngs("${name} (${tag})" "${dOn}" "${dOff}" f)
  if(NOT a_asked EQUAL b_asked OR NOT b_kept EQUAL 0)
    message(SEND_ERROR "${name} (${tag}): ${a_asked} plans asked on, ${b_asked} off "
                       "(${b_kept} kept off: 0 wanted)")
    math(EXPR f "${f} + 1")
  endif()
  if(NOT a_copies STREQUAL b_copies)
    message(SEND_ERROR "${name} (${tag}): the VU blocks' copies ${a_copies} on, ${b_copies} off")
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
    # both sides made again: a difference with each side steady fails; a
    # side whose fold moved is named (the PNGs and plans compared alone)
    skipRun("${dump}" "${dOn}2" 1 "${extraEnv}" "${args}" on2)
    skipRun("${dump}" "${dOff}2" 0 "${extraEnv}" "${args}" off2)
    skipFigures(d "${on2}")
    skipFigures(c "${off2}")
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
                     "${movedText}: the PNGs and plans compared alone")
    endif()
  endif()
  if(withCheck)
    skipRun("${dump}" "${OUT}/${tag}-${name}-check" check "${extraEnv}" "${args}" chk)
    skipFigures(k "${chk}")
    if(k_differ STREQUAL "" OR NOT k_differ EQUAL 0 OR k_checked EQUAL 0)
      message(SEND_ERROR "${name} (${tag}): check: ${k_checked} kept plans planned again, "
                         "${k_differ} differ (some checked and 0 wanted)")
      math(EXPR f "${f} + 1")
    else()
      samePngs("${name} (${tag}, check)" "${dOn}" "${OUT}/${tag}-${name}-check" f)
    endif()
  endif()
  message(STATUS "${name} (${tag}): ${a_asked} plans asked, ${a_kept} kept from an equal key; "
                 "the VU blocks' copies ${a_copies} (bytes/replays) on and off; fold ${a_fold}")
  set(c ${${comparedVar}})
  math(EXPR c "${c} + 1")
  set(${failVar} ${f} PARENT_SCOPE)
  set(${steadyVar} ${s} PARENT_SCOPE)
  set(${unsteadyVar} "${u}" PARENT_SCOPE)
  set(${comparedVar} ${c} PARENT_SCOPE)
  set(${keptVar} "${a_kept}" PARENT_SCOPE)
endfunction()

# 2 and 3: the Mali list
rd_fixture_list("${LIST}" maliNames)
set(maliEnv ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_NO_DUAL=1)
foreach(name IN LISTS maliNames)
  rd_fixture_list_props(${name})
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  skipPair(${name} "${dump}" mali "${maliEnv}" "--repeat;2" TRUE failures steady unsteady
           compared kept)
  if(failures STREQUAL "SKIP")
    return()
  endif()
  rd_fixture_require(${name} "stats: VU plans: 0 asked, ${kept} kept from an equal key"
                     vu_plans_kept)
  rd_fixture_list_word(${name} mutation mut)
  if(mut)
    skipRun("${dump}" "${OUT}/mali-${name}-mutation" check "${maliEnv};ICO_RD_CMDSKIP_DROP=2"
            "--repeat;2" m)
    skipFigures(m "${m}")
    if(m_differ STREQUAL "" OR m_differ EQUAL 0)
      message(SEND_ERROR "${name}: key word 2 left out of the key, the check found "
                         "'${m_differ}' differing plans (some wanted)")
      math(EXPR failures "${failures} + 1")
    else()
      message(STATUS "${name}: key word 2 left out of the key: ${m_differ} of ${m_checked} "
                     "kept plans differ (the mutation caught)")
    endif()
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")

# 1: every fixture at the tool's defaults
rd_fixture_list("${FIXTURES}/fixtures.txt" allNames)
foreach(name IN LISTS allNames)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  skipPair(${name} "${dump}" plain "" "" FALSE failures steady unsteady compared kept)
  if(failures STREQUAL "SKIP")
    return()
  endif()
endforeach()

list(LENGTH unsteady nu)
message(STATUS "rd_cmd_skip_ab: ${compared} runs compared, the fold steady in ${steady}, not "
               "steady in ${nu}: ${unsteady}")
if(steady EQUAL 0)
  message(SEND_ERROR "rd_cmd_skip_ab: no fixture's fold was steady: the command stream was "
                     "compared nowhere")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_cmd_skip_ab: ${failures} failures")
endif()
