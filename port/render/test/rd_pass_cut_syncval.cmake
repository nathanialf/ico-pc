# rd_pass_cut_syncval: the clear skip's lazy clear across pictures under
# synchronisation validation, with the pictures handed over as the window
# hands them (port/render/rd_pass_cut.c, docs/port/WORK_BUFFERS.md "The
# clear skip").  For every phone frame of the list (lists/pass_cut.txt, the
# word phone) rd_replay_tool replays the frame three times in one context
# (--repeat 3, every target written after the third: --pass-dump, as
# rd_pass_cut_repeat_ab, whose runs are proven to reach the skip and the lazy
# clear) at the phone's setting.  Each replay is its own submission and the CPU
# waits only for the frame slot two pictures back (rd_replay.c rd__wait_frame,
# vk_cmd.c rhi_wait_frame: RHI_FRAMES_IN_FLIGHT 2), so picture N+1 is submitted
# while N may still run; submit-time validation orders the submissions by the
# queue and the fences, not by the CPU's timing.  Each frame runs twice: on
# the PowerVR's profile (ICO_VK_FAKE_VENDOR=0x1010) and on the device's own
# class (lavapipe's), both with the clear skip forced on (ICO_RD_CLEAR_SKIP=1;
# round 3's cells left it to the profile and none skipped) and the scopes this
# cell names
# (ICO_VK_FAKE_SCOPES=narrow|wide, rhi_tile_rule.h) and the lazy clear either
# drawn at each replay's start (DUE 0, the product) or pended before the
# replay's first touch of the target (DUE 1, ICO_RD_CLEAR_DUE=1).  The test's
# environment (port/render/CMakeLists.txt) loads the validation layer with
# VALIDATE_SYNC, SYNCVAL_SHADER_ACCESSES_HEURISTIC and
# SYNCVAL_SUBMIT_TIME_VALIDATION (hazards between submissions, not only inside
# one command buffer).  The cell fails on any validation error, each printed
# whole.  The path ran: the layer loaded, "barriers: <scopes>" in every run,
# AURA_WORK's clear skipped in at least one run, and with DUE 1 a lazy clear
# from the replay before met ("left undrawn by the replay before") in at least
# one run, with DUE 0 in none.  A run that skips nothing prints its pass cut,
# constant read and profile lines (why).  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<folder>
# -DFIXTURE_HELPERS=<file> -DLIST=<list> -DOUT=<folder> -DSCOPES=narrow|wide
# -DDUE=0|1
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
if(NOT SCOPES MATCHES "^(narrow|wide)$" OR NOT DUE MATCHES "^(0|1)$")
  message(FATAL_ERROR "rd_pass_cut_syncval: -DSCOPES=narrow|wide and -DDUE=0|1")
endif()
set(dumps "")
rd_fixture_list("${LIST}" names)
foreach(name IN LISTS names)
  rd_fixture_list_word(${name} phone isPhone)
  if(isPhone)
    rd_fixture_expand(${name} "${OUT}/fixtures" d)
    list(APPEND dumps "${d}")
  endif()
endforeach()
list(LENGTH dumps ndumps)
if(ndumps EQUAL 0)
  message(FATAL_ERROR "rd_pass_cut_syncval: no phone frame in ${LIST}")
endif()
set(args --enhanced --resolution 2364x1080 --full-height --full-pixel --aspect 2.189
         --present 2364x1080 --repeat 3 --stats)
set(env ICO_VK_FAKE_SCOPES=${SCOPES} ICO_RD_CLEAR_DUE=${DUE} ICO_RD_CLEAR_SKIP=1
        ICO_RD_CLEAR_CARRY=0 ICO_RD_LAST_STORE=0 ICO_RD_VU_PREPASS=1 ICO_RD_FOG_PATH=local
        ICO_RD_DATE_PATH=stencil ICO_RD_BLEND=fixed ICO_RD_STORE_PLAN=1 ICO_RD_FADES_FOLD=0)
set(classes phone own)
set(env_phone ICO_VK_FAKE_VENDOR=0x1010)
set(env_own "")
set(failures 0)
set(errors 0)
set(skippedFrames 0)
set(met 0)
set(ran 0)
set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  foreach(cls IN LISTS classes)
    set(dir "${OUT}/${index}-${cls}-${SCOPES}-${DUE}")
    file(REMOVE_RECURSE "${dir}")
    file(MAKE_DIRECTORY "${dir}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ${env_${cls}} "${TOOL}" "${dump}"
                            "${dir}.png" --pass-dump "${dir}" ${args}
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(rc EQUAL 77)
      message(STATUS "SKIP: no device: ${err}")
      return()
    endif()
    if(NOT rc EQUAL 0 AND "${err}" MATCHES "cannot show")
      message(STATUS "${dump}: skipped (drawn narrower than the setting's aspect)")
      continue()
    endif()
    if(NOT rc EQUAL 0)
      message(SEND_ERROR "${dump}: exit ${rc}:\n${err}")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    math(EXPR ran "${ran} + 1")
    set(all "${out}\n${err}")
    if(all MATCHES "VK_LAYER_KHRONOS_validation not installed")
      message(FATAL_ERROR "rd_pass_cut_syncval: the validation layer did not load: the cell "
                          "proves nothing")
    endif()
    if(NOT all MATCHES "barriers: ${SCOPES} ")
      message(SEND_ERROR "${dump}: no 'barriers: ${SCOPES}' line: the scopes not in force")
      math(EXPR failures "${failures} + 1")
    endif()
    # every validation error, whole
    string(REPLACE "\r" "" errLines "${err}")
    string(REPLACE ";" "\\;" errLines "${errLines}")
    string(REPLACE "\n" ";" errLines "${errLines}")
    set(n 0)
    foreach(l IN LISTS errLines)
      if(l MATCHES "^rhi_vk validation error: ")
        math(EXPR n "${n} + 1")
        message(STATUS "${dump}: ${l}")
      endif()
    endforeach()
    if(n GREATER 0)
      message(SEND_ERROR "${dump} (scopes ${SCOPES}, due ${DUE}): ${n} validation errors (above)")
      math(EXPR errors "${errors} + ${n}")
      math(EXPR failures "${failures} + 1")
    endif()
    set(skippedHere "no")
    string(REPLACE ";" "," flat "${out}")
    set(nSkipped 0)
    if(flat MATCHES "clear skip (on|off): ([0-9]+) clears skipped")
      set(nSkipped "${CMAKE_MATCH_2}")
    endif()
    if(all MATCHES "AURA_WORK's clear not drawn" OR nSkipped GREATER 0)
      set(skippedHere "yes")
      math(EXPR skippedFrames "${skippedFrames} + 1")
    endif()
    set(metHere "no")
    if(all MATCHES "left undrawn by the replay before")
      set(metHere "yes")
      math(EXPR met "${met} + 1")
    endif()
    message(STATUS "${dump} ${cls} (scopes ${SCOPES}, due ${DUE}): ${n} validation errors; "
                   "AURA_WORK's clear skipped: ${skippedHere}; a lazy clear from the replay before "
                   "met: ${metHere}")
    if(skippedHere STREQUAL "no")
      # why: the lines that decide the skip
      string(REPLACE "\r" "" whyLines "${all}")
      string(REPLACE ";" "\\;" whyLines "${whyLines}")
      string(REPLACE "\n" ";" whyLines "${whyLines}")
      foreach(l IN LISTS whyLines)
        if(l MATCHES "^rd: pass cut: |^rd: constant reads: |profile class|stats: pass cut: |^rhi_vk: barriers: ")
          message(STATUS "  ${l}")
        endif()
      endforeach()
    endif()
  endforeach()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(ran EQUAL 0 OR skippedFrames EQUAL 0)
  message(SEND_ERROR "rd_pass_cut_syncval: ${ran} runs, AURA_WORK's clear skipped in "
                     "${skippedFrames}: the gate saw nothing")
  math(EXPR failures "${failures} + 1")
endif()
if(DUE AND met EQUAL 0)
  message(SEND_ERROR "rd_pass_cut_syncval: ICO_RD_CLEAR_DUE=1 and no lazy clear met: the cut "
                     "did not run")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT DUE AND met GREATER 0)
  message(SEND_ERROR "rd_pass_cut_syncval: the lazy clear pended without ICO_RD_CLEAR_DUE=1")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_pass_cut_syncval (scopes ${SCOPES}, due ${DUE}): ${failures} failures, "
                      "${errors} validation errors over ${ran} frames")
endif()
message(STATUS "rd_pass_cut_syncval (scopes ${SCOPES}, due ${DUE}): no validation error over "
               "${ran} runs (5 phone frames, the PowerVR's profile and the device's own, three "
               "replays each); AURA_WORK's clear skipped in ${skippedFrames}, a lazy clear from "
               "the replay before met in ${met}")
