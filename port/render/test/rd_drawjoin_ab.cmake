# rd_drawjoin_ab: the draw joins (port/render/rd_drawjoin.h) against today's
# draws, byte for byte, on every fixture the list names
# (port/render/test/fixtures/lists/drawjoin.txt: fixture names of the
# repository, docs/port/TESTING_FIXTURES.md; a listed fixture that is absent
# or does not expand to its pinned SHA-256 FAILS), expanded into OUT, then
# rd_replay_tool --pass-dump --stats under the Mali reporter's class
# (ICO_VK_FAKE_LIMITS=mali, no destination read, no dual-source blending: the
# two-pass blend) at 1x, presented at 1612x720, at two settings:
#   mali    every state in the pipeline keys (ICO_VK_FAKE_NO_DYNAMIC=1, the
#           Mali-G52's: the colour and the alpha pass two pipelines);
#   malidyn lavapipe's dynamic state (the two passes perhaps one pipeline,
#           their blend set at each bind).
# The arms:
#   0  ICO_RD_PASS_JOIN=0 ICO_RHI_BIND_JOIN=0: each run's two passes together,
#      one vkCmdBindDescriptorSets a set (today's draws);
#   1  the defaults: both on;
#   2  ICO_RD_PASS_JOIN_SABOTAGE=drop (mali only): the first held alpha pass of
#      every stretch not drawn (the mutation);
#   3  ICO_RHI_BIND_JOIN=sabotage (mali only): a call of two sets or more
#      from slot 0 gives slot 0's dynamic offsets as 0 (the mutation);
#   4  ICO_LOSS_ROW=1 (the first fixture, mali only): both off for the start
#      (the loss ladder's way back taken), its words in the log.
# Per fixture and setting it asserts:
#   - every PNG of --pass-dump the same bytes in arms 0 and 1 (the same set of
#     targets), the same draws;
#   - arm 0: no run joined, its sets bound in as many calls as sets, "off";
#   - arm 1: the runs that could join the same count as arm 0's, at most all
#     of them joined, and arm 0's pipeline binds less arm 1's equal to the
#     binds arm 1 says the joins left out (the counter proves the reduction);
# and over the list: under mali at least one run joined and at least one
# call that bound two sets (the paths ran), arm 2 and arm 3 each with a
# target that differs from arm 1's (both mutations caught), arm 4 off for
# both with no run joined and a call a set.  Each fixture's counts are
# printed.  No device: SKIP (77).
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
list(LENGTH dumps ndumps)

set(args --present 1612x720)
set(env_mali ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1
    ICO_VK_FAKE_NO_DYNAMIC=1)
set(env_malidyn ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1)
set(settings mali malidyn)
set(arms_mali 0 1 2 3)
set(arms_malidyn 0 1)
set(arm0 ICO_RD_PASS_JOIN=0 ICO_RHI_BIND_JOIN=0)
set(arm1 "")
set(arm2 ICO_RD_PASS_JOIN_SABOTAGE=drop)
set(arm3 ICO_RHI_BIND_JOIN=sabotage)
set(arm4 ICO_LOSS_ROW=1)

# (the output's semicolons read as commas: the list separator replaced)
set(djRe "stats: draw joins: ([0-9]+) of ([0-9]+) two-pass runs drawn pass by pass after the run before \\(([0-9]+) pipeline binds fewer, (on|off)\\), descriptor sets ([0-9]+) bound in ([0-9]+) calls \\(together (on|off)\\)")
set(statsRe "stats: ([0-9]+) draws, [0-9]+ passes, [^\n]* bind group binds, ([0-9]+) pipeline binds")
set(joined_mali 0)
set(together_mali 0)
set(dropCaught 0)
set(setCaught 0)
set(compared 0)

# the PNGs of two arms' folders: *same TRUE when every one is the same bytes
function(dj_compare d0 d1 tag same)
  file(GLOB pngs0 RELATIVE "${d0}" "${d0}/*.png")
  file(GLOB pngs1 RELATIVE "${d1}" "${d1}/*.png")
  list(SORT pngs0)
  list(SORT pngs1)
  list(LENGTH pngs0 np)
  set(ok TRUE)
  if(np EQUAL 0 OR NOT "${pngs0}" STREQUAL "${pngs1}")
    set(ok FALSE)
  endif()
  set(n 0)
  foreach(png IN LISTS pngs0)
    if(NOT EXISTS "${d1}/${png}")
      continue()
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${d0}/${png}" "${d1}/${png}"
                    RESULT_VARIABLE rc)
    if(NOT rc EQUAL 0)
      set(ok FALSE)
      message(STATUS "${tag}: ${png} differs")
    else()
      math(EXPR n "${n} + 1")
    endif()
  endforeach()
  set(${same} ${ok} PARENT_SCOPE)
  set(dj_n ${n} PARENT_SCOPE)
endfunction()

set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  foreach(s IN LISTS settings)
    set(armList ${arms_${s}})
    if(index EQUAL 1 AND s STREQUAL "mali")
      list(APPEND armList 4)
    endif()
    set(skipped FALSE)
    foreach(arm IN LISTS armList)
      set(env ${env_${s}} ${arm${arm}})
      set(dir "${OUT}/${index}-${s}-${arm}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env}
                              "${TOOL}" "${dump}" - --pass-dump "${dir}" --stats ${args}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      string(REPLACE ";" "," flat "${out}")
      if(NOT rc EQUAL 0 OR NOT flat MATCHES "${djRe}")
        message(SEND_ERROR "${dump} ${s} arm ${arm}: exit ${rc}, no draw joins line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${djRe}" m "${flat}")
      set(joined_${arm} "${CMAKE_MATCH_1}")
      set(could_${arm} "${CMAKE_MATCH_2}")
      set(fewer_${arm} "${CMAKE_MATCH_3}")
      set(batch_${arm} "${CMAKE_MATCH_4}")
      set(sets_${arm} "${CMAKE_MATCH_5}")
      set(calls_${arm} "${CMAKE_MATCH_6}")
      set(join_${arm} "${CMAKE_MATCH_7}")
      if(NOT flat MATCHES "${statsRe}")
        message(SEND_ERROR "${dump} ${s} arm ${arm}: no draws line:\n${out}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${statsRe}" m "${flat}")
      set(draws_${arm} "${CMAKE_MATCH_1}")
      set(pipes_${arm} "${CMAKE_MATCH_2}")
      set(err_${arm} "${err}")
    endforeach()
    if(skipped)
      continue()
    endif()
    set(tag "${dump} ${s}")
    if(NOT batch_0 STREQUAL "off" OR NOT join_0 STREQUAL "off" OR NOT joined_0 EQUAL 0 OR
       NOT calls_0 EQUAL sets_0)
      message(SEND_ERROR "${tag}: arm 0 (${arm0}): batching ${batch_0}, together ${join_0}, ${joined_0} runs joined, ${sets_0} sets in ${calls_0} calls (want off, off, 0, a call a set)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT batch_1 STREQUAL "on" OR NOT join_1 STREQUAL "on" OR NOT could_1 EQUAL could_0 OR
       joined_1 GREATER could_1 OR calls_1 GREATER sets_1)
      message(SEND_ERROR "${tag}: arm 1: batching ${batch_1}, together ${join_1}, ${joined_1} of ${could_1} runs joined (arm 0 ${could_0} could), ${sets_1} sets in ${calls_1} calls")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT draws_0 EQUAL draws_1)
      message(SEND_ERROR "${tag}: ${draws_0} draws (arm 0) against ${draws_1} (arm 1): the joins change no draw")
      math(EXPR failures "${failures} + 1")
    endif()
    math(EXPR gone "${pipes_0} - ${pipes_1}")
    if(NOT gone EQUAL fewer_1)
      message(SEND_ERROR "${tag}: ${pipes_0} pipeline binds (arm 0) less ${pipes_1} (arm 1) is ${gone}, the counter says ${fewer_1}")
      math(EXPR failures "${failures} + 1")
    endif()
    dj_compare("${OUT}/${index}-${s}-0" "${OUT}/${index}-${s}-1" "${tag} arm 0 against 1" same)
    if(NOT same)
      message(SEND_ERROR "${tag}: a target differs between arm 0 (${arm0}) and arm 1, or none was written")
      math(EXPR failures "${failures} + 1")
    else()
      math(EXPR compared "${compared} + ${dj_n}")
    endif()
    if(s STREQUAL "mali")
      math(EXPR joined_mali "${joined_mali} + ${joined_1}")
      math(EXPR together_mali "${together_mali} + ${sets_1} - ${calls_1}")
      dj_compare("${OUT}/${index}-${s}-1" "${OUT}/${index}-${s}-2" "${tag} arm 1 against 2" same2)
      if(NOT same2)
        math(EXPR dropCaught "${dropCaught} + 1")
      endif()
      dj_compare("${OUT}/${index}-${s}-1" "${OUT}/${index}-${s}-3" "${tag} arm 1 against 3" same3)
      if(NOT same3)
        math(EXPR setCaught "${setCaught} + 1")
      endif()
      if(NOT batch_2 STREQUAL "on" OR NOT join_3 STREQUAL "on")
        message(SEND_ERROR "${tag}: the mutations' arms not on (batching ${batch_2}, together ${join_3})")
        math(EXPR failures "${failures} + 1")
      endif()
      if(index EQUAL 1)
        if(NOT batch_4 STREQUAL "off" OR NOT join_4 STREQUAL "off" OR NOT joined_4 EQUAL 0 OR
           NOT calls_4 EQUAL sets_4 OR
           NOT err_4 MATCHES "two-pass runs drawn pass by pass: off for this start \\(the loss ladder: 1 start in a row" OR
           NOT err_4 MATCHES "descriptor sets bound together: off for this start \\(the loss ladder: 1 start in a row")
          message(SEND_ERROR "${tag}: arm 4 (${arm4}): batching ${batch_4}, together ${join_4}, ${joined_4} joined, ${sets_4} sets in ${calls_4} calls, or the loss ladder's words missing (want off, off, 0, a call a set):\n${err_4}")
          math(EXPR failures "${failures} + 1")
        endif()
      endif()
    endif()
    if(failures EQUAL 0)
      foreach(arm IN LISTS armList)
        file(REMOVE_RECURSE "${OUT}/${index}-${s}-${arm}")
      endforeach()
    endif()
    message(STATUS "${tag}: ${joined_1} of ${could_1} two-pass runs joined, ${fewer_1} pipeline binds fewer (${pipes_0} to ${pipes_1}), ${sets_1} sets in ${calls_1} calls (${sets_0} in ${calls_0} apart), ${draws_1} draws")
  endforeach()
endforeach()
message(STATUS "rd_drawjoin_ab: mali: ${joined_mali} runs joined, ${together_mali} set binds in a call with another; the drop caught on ${dropCaught}, the offsets on ${setCaught} of ${ndumps} fixtures")
if(joined_mali EQUAL 0 OR together_mali EQUAL 0)
  message(SEND_ERROR "rd_drawjoin_ab: under mali ${joined_mali} runs joined and ${together_mali} sets bound with another over the list (a path never ran)")
  math(EXPR failures "${failures} + 1")
endif()
if(dropCaught EQUAL 0 OR setCaught EQUAL 0)
  message(SEND_ERROR "rd_drawjoin_ab: a mutation not caught (the drop on ${dropCaught}, the offsets on ${setCaught} fixtures)")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(compared EQUAL 0)
  message(SEND_ERROR "rd_drawjoin_ab: no target compared over ${ndumps} fixtures")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_drawjoin_ab: ${failures} failures over ${ndumps} fixtures")
endif()
message(STATUS "rd_drawjoin_ab: ${compared} targets the same bytes over ${ndumps} fixtures")
