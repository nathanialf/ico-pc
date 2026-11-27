# rd_pass_cut_repeat_ab: the clear skip across replays of one frame
# (port/render/rd_pass_cut.c, docs/port/WORK_BUFFERS.md "Passes cut"), byte
# for byte.  rd_pass_cut_ab replays each fixture once, so a lazy clear left by
# one replay and met by the next (rd__clear_skip_begin, the in-between
# pictures of a tick) is never in it.  Here every phone frame of the list
# (port/render/test/fixtures/lists/pass_cut.txt, the word phone) is replayed
# three times in one context (rd_replay_tool --repeat 3) at the phone's
# setting (rd_pass_cut_ab.cmake's), every target written after the third
# (--pass-dump, a target whose clear was skipped read back with its clear
# drawn first), twice: every pass cut off, and the clear skip alone on.  Every
# PNG of the second run must be the first's byte for byte, and the skip run's
# last replay must skip a clear (the path ran: the stats line's clears
# skipped >= 1 on at least one frame).  The skip run's lines say whether a
# lazy clear from the replay before was met ("left undrawn by the replay
# before"): printed, not required (a version that draws it at the replay's
# start has no such line).  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the
# fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<a
# fixture list> -DOUT=<a folder the test may write>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(dumps "")
rd_fixture_list("${LIST}" names)
foreach(name IN LISTS names)
  rd_fixture_list_word(${name} phone isPhone)
  if(NOT isPhone)
    continue()
  endif()
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  list(APPEND dumps "${d}")
endforeach()
list(LENGTH dumps ndumps)
if(ndumps EQUAL 0)
  message(FATAL_ERROR "rd_pass_cut_repeat_ab: no phone frame in ${LIST}")
endif()
set(args --enhanced --resolution 2364x1080 --full-height --full-pixel --aspect 2.189
         --present 2364x1080 --repeat 3)
set(env ICO_RD_VU_PREPASS=0 ICO_RD_FOG_PATH=local ICO_RD_DATE_PATH=stencil ICO_RD_BLEND=fixed
        ICO_RD_STORE_PLAN=1 ICO_RD_STORE_POISON=1 ICO_RD_FADES_FOLD=0 ICO_RD_CLEAR_CARRY=0
        ICO_RD_LAST_STORE=0)
set(cutRe "clear skip (on|off): ([0-9]+) clears skipped")
set(failures 0)
set(compared 0)
set(skippedAll 0)
set(met 0)
set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  set(skippedFrame FALSE)
  foreach(run IN ITEMS off skip)
    set(dir "${OUT}/${index}-${run}")
    file(REMOVE_RECURSE "${dir}")
    file(MAKE_DIRECTORY "${dir}")
    set(skip 0)
    if(run STREQUAL "skip")
      set(skip 1)
    endif()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ICO_RD_CLEAR_SKIP=${skip}
                            "${TOOL}" "${dump}" "${OUT}/out.png" --pass-dump "${dir}" --stats
                            ${args}
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(rc EQUAL 77)
      message(STATUS "SKIP: no device: ${err}")
      return()
    endif()
    if(NOT rc EQUAL 0 AND run STREQUAL "off" AND "${err}" MATCHES "cannot show")
      message(STATUS "${dump}: skipped (drawn narrower than the setting's aspect)")
      set(skippedFrame TRUE)
      break()
    endif()
    if(NOT rc EQUAL 0)
      message(SEND_ERROR "${dump} ${run}: exit ${rc}:\n${err}")
      math(EXPR failures "${failures} + 1")
      break()
    endif()
    string(REPLACE ";" "," flat "${out}")
    if(NOT flat MATCHES "${cutRe}")
      message(SEND_ERROR "${dump} ${run}: no pass cut line:\n${out}")
      math(EXPR failures "${failures} + 1")
      break()
    endif()
    set(skipped_${run} "${CMAKE_MATCH_2}")
    set(lazyMet "no")
    if("${err}" MATCHES "left undrawn by the replay before")
      set(lazyMet "yes")
      math(EXPR met "${met} + 1")
    endif()
    message(STATUS "${dump} ${run}: ${skipped_${run}} clears skipped in the last replay; a lazy "
                   "clear from the replay before met: ${lazyMet}")
    if(run STREQUAL "off")
      if(NOT skipped_off EQUAL 0)
        message(SEND_ERROR "${dump}: the skip off skipped ${skipped_off}")
        math(EXPR failures "${failures} + 1")
      endif()
      file(GLOB pngs RELATIVE "${dir}" "${dir}/*.png")
      list(LENGTH pngs npng)
      if(npng EQUAL 0)
        message(SEND_ERROR "${dump}: no target written")
        math(EXPR failures "${failures} + 1")
      endif()
      continue()
    endif()
    math(EXPR skippedAll "${skippedAll} + ${skipped_skip}")
    foreach(png IN LISTS pngs)
      if(NOT EXISTS "${dir}/${png}")
        message(SEND_ERROR "${dump}: ${png} written with the skip off only")
        math(EXPR failures "${failures} + 1")
        continue()
      endif()
      math(EXPR compared "${compared} + 1")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${index}-off/${png}"
                              "${dir}/${png}" RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${dump}: ${png} after three replays differs with the clear skip on: "
                           "it must be the same bytes")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
  endforeach()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_pass_cut_repeat_ab: ${failures} failures over ${ndumps} phone frames")
endif()
if(compared EQUAL 0 OR skippedAll EQUAL 0)
  message(FATAL_ERROR "rd_pass_cut_repeat_ab: ${compared} targets compared, ${skippedAll} clears "
                      "skipped in the last replays: the gate saw nothing")
endif()
message(STATUS "rd_pass_cut_repeat_ab: ${compared} targets the same bytes over ${ndumps} phone "
               "frames after three replays; ${skippedAll} clears skipped in the last replays, a "
               "lazy clear from the replay before met in ${met} runs")
