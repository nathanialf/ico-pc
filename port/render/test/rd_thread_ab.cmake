# rd_thread_ab: the replays on the render thread against the replays where
# they are made, byte for byte (port/render/rd_thread.h; docs/port/RENDER.md,
# "The render thread").  For every frame the list names (lists/thread.txt's
# fixtures, read by rd_vu_inputs.cmake), rd_replay_tool's --pass-dump with
# --stats and --render-thread off, sync (every job
# waited for) and on (the pictures handed over), at two settings:
#   orig    Original at the dump's aspect, presented at 640x480;
#   enh2x   Enhanced 2x 4:3, presented at 1280x960;
# and for every fixture whose list words name the tick before's fixture
# (prev=NAME; in the paths form an F12 zip: the frame and the tick before it)
# the blended present between them, --interp 0.5 <prev>, presented, at
# Enhanced 2x.
# Every target's PNG of sync and on must equal off's byte for byte, and the
# sync and on runs must say "render thread: sync" / "render thread: on" (the
# thread ran); the blended present is made three times in a row
# (--repeat 3: on hands the three over back to back) and its on run must
# say "submit thread: ended (N" with N at least 3 (their submit and present
# ran on the submit thread, port/render/rd_submit_thread.h); where the
# device's frame slots are apart ("rhi_vk: frame slots: apart") the on run
# must also say "submit thread: the frame slots apart" (the second and
# third pictures recorded while the one before was submitted: the slots
# rule, "the slots" there).  The path ran: on the render thread's on run at
# both settings every fixture's declared prepass_vertices, every fixture
# checked.  No dump, or no device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DLIST=<list> [-DEXTRA=<a second list>]
# -DOUT=<a folder the test may write>
# [-DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<folder> -DFIXTURE_HELPERS=<file>]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${CMAKE_CURRENT_LIST_DIR}/rd_vu_inputs.cmake")
rd_vu_inputs("${LIST}" "${EXTRA}")
set(dumps "${vuDumps}")
list(LENGTH dumps ndumps)
if(ndumps EQUAL 0)
  message(STATUS "SKIP: no dump of ${LIST} or ${EXTRA} is here")
  return()
endif()

set(settings "orig" "enh2x")
set(args_orig --present 640x480)
set(args_enh2x --enhanced --resolution 2x --aspect 4:3 --present 1280x960)
set(runs "off" "sync" "on")
set(compared 0)
set(interps 0)
set(failures 0)
set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  set(cases ${settings})
  # the blended present: an F12 zip (the frame and the tick before it), or a
  # fixture whose list words name the tick before's fixture (prev=NAME)
  set(prev "")
  if(dump MATCHES "\\.zip$")
    set(prev "${dump}")
  elseif("${vuWords_${index}}" MATCHES "(^| )prev=([^ ]+)")
    rd_fixture_expand(${CMAKE_MATCH_2} "${OUT}/fixtures" prev)
  endif()
  if(NOT prev STREQUAL "")
    list(APPEND cases "interp")
  endif()
  foreach(s IN LISTS cases)
    set(ok TRUE)
    foreach(run IN LISTS runs)
      set(dir_${run} "${OUT}/${index}-${s}-${run}")
      file(REMOVE_RECURSE "${dir_${run}}")
      file(MAKE_DIRECTORY "${dir_${run}}")
      if(s STREQUAL "interp")
        set(cmd "${TOOL}" "${dump}" "${dir_${run}}/PRESENT.png" --interp 0.5 "${prev}"
                --repeat 3 ${args_enh2x})
      else()
        set(cmd "${TOOL}" "${dump}" "${dir_${run}}.png" --pass-dump "${dir_${run}}" --stats
                ${args_${s}})
      endif()
      execute_process(COMMAND ${cmd} --render-thread ${run}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      if(NOT rc EQUAL 0)
        message(SEND_ERROR "${dump} ${s} ${run}: exit ${rc}:\n${err}")
        set(ok FALSE)
        break()
      endif()
      if(NOT run STREQUAL "off" AND NOT "${out}${err}" MATCHES "render thread: ${run} ")
        message(SEND_ERROR "${dump} ${s} ${run}: the render thread did not say it ran:\n${err}")
        set(ok FALSE)
        break()
      endif()
      # the blended present handed over: its submit and present on the
      # submit thread (rd_submit_thread.h), at least one picture there
      if(run STREQUAL "on" AND s STREQUAL "interp" AND
         NOT "${out}${err}" MATCHES "submit thread: ended \\(([3-9]|[1-9][0-9])")
        message(SEND_ERROR "${dump} ${s} on: fewer than the three pictures were submitted on "
                           "the submit thread:\n${err}")
        set(ok FALSE)
        break()
      endif()
      if(run STREQUAL "on" AND s STREQUAL "interp" AND
         "${out}${err}" MATCHES "rhi_vk: frame slots: apart" AND
         NOT "${out}${err}" MATCHES "submit thread: the frame slots apart")
        message(SEND_ERROR "${dump} ${s} on: the device's frame slots are apart but the submit "
                           "thread kept them one at a time:\n${err}")
        set(ok FALSE)
        break()
      endif()
      # the path ran: the replays on the render thread drew the VU commands
      # through the pre-pass (a fixture's declared prepass_vertices)
      if(run STREQUAL "on" AND NOT s STREQUAL "interp")
        rd_vu_require(${index} "${out}" prepass_vertices)
      endif()
    endforeach()
    if(NOT ok)
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    file(GLOB pngs RELATIVE "${dir_off}" "${dir_off}/*.png")
    list(LENGTH pngs npng)
    if(npng EQUAL 0)
      message(SEND_ERROR "${dump} ${s}: no target written")
      math(EXPR failures "${failures} + 1")
    endif()
    foreach(png IN LISTS pngs)
      foreach(run sync on)
        if(NOT EXISTS "${dir_${run}}/${png}")
          message(SEND_ERROR "${dump} ${s}: ${png} written with the render thread off only (${run})")
          math(EXPR failures "${failures} + 1")
          continue()
        endif()
        execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${dir_off}/${png}"
                                "${dir_${run}}/${png}" RESULT_VARIABLE same)
        math(EXPR compared "${compared} + 1")
        if(NOT same EQUAL 0)
          message(SEND_ERROR "${dump} ${s}: ${png} differs between the render thread off and "
                             "${run}")
          math(EXPR failures "${failures} + 1")
        endif()
      endforeach()
    endforeach()
    if(s STREQUAL "interp")
      math(EXPR interps "${interps} + 1")
    endif()
    message(STATUS "${dump} ${s}: ${npng} pictures, off = sync = on")
  endforeach()
endforeach()
if(compared EQUAL 0 AND failures EQUAL 0)
  message(STATUS "SKIP: no dump of ${LIST} or ${EXTRA} could be compared")
  return()
endif()
rd_vu_inputs_done(failures)
message(STATUS "rd_thread_ab: ${compared} pictures compared over ${ndumps} dumps (${interps} "
               "blended presents)")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_thread_ab: ${failures} failures")
endif()
