# rd_pass_cut_syncval: the clear skip's lazy clear across pictures under
# synchronisation validation, with the pictures handed over as the window
# hands them (port/render/rd_pass_cut.c, docs/port/WORK_BUFFERS.md "The
# clear skip").  For every phone frame of the list (lists/pass_cut.txt, the
# word phone) rd_replay_tool makes the presented picture three times
# (--repeat 3 --render-thread on: the three handed over back to back, each
# one's submit and present on the submit thread while the next records; the
# CPU waits only at a frame slot's reuse, as the game does) at the phone's
# setting, on the PowerVR's profile (ICO_VK_FAKE_VENDOR=0x1010: the tile-based
# phone class, the pass cut on) with the scopes this cell names
# (ICO_VK_FAKE_SCOPES=narrow|wide, rhi_tile_rule.h) and the lazy clear either
# drawn at each replay's start (DUE 0, the product) or pended before the
# replay's first touch of the target (DUE 1, ICO_RD_CLEAR_DUE=1).  The test's
# environment (port/render/CMakeLists.txt) loads the validation layer with
# VALIDATE_SYNC, SYNCVAL_SHADER_ACCESSES_HEURISTIC and
# SYNCVAL_SUBMIT_TIME_VALIDATION (hazards between submissions, not only inside
# one command buffer).  The cell fails on any validation error, each printed
# whole.  The path ran: the layer loaded, "barriers: <scopes>", "render
# thread: on", AURA_WORK's clear skipped on at least one frame, and with DUE 1
# a lazy clear from the replay before met ("left undrawn by the replay
# before"), with DUE 0 none.  No device: SKIP (77).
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
         --present 2364x1080 --repeat 3 --render-thread on)
set(env ICO_VK_FAKE_VENDOR=0x1010 ICO_VK_FAKE_SCOPES=${SCOPES} ICO_RD_CLEAR_DUE=${DUE}
        ICO_RD_VU_PREPASS=1 ICO_RD_FOG_PATH=local ICO_RD_DATE_PATH=stencil ICO_RD_FADES_FOLD=0)
set(failures 0)
set(errors 0)
set(skippedFrames 0)
set(met 0)
set(ran 0)
set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} "${TOOL}" "${dump}"
                          "${OUT}/${index}-${SCOPES}-${DUE}.png" ${args}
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
  if(NOT all MATCHES "render thread: on ")
    message(SEND_ERROR "${dump}: the render thread did not say it ran")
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
  if(all MATCHES "AURA_WORK's clear not drawn")
    set(skippedHere "yes")
    math(EXPR skippedFrames "${skippedFrames} + 1")
  endif()
  set(metHere "no")
  if(all MATCHES "left undrawn by the replay before")
    set(metHere "yes")
    math(EXPR met "${met} + 1")
  endif()
  message(STATUS "${dump} (scopes ${SCOPES}, due ${DUE}): ${n} validation errors; AURA_WORK's "
                 "clear skipped: ${skippedHere}; a lazy clear from the replay before met: "
                 "${metHere}")
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(ran EQUAL 0 OR skippedFrames EQUAL 0)
  message(SEND_ERROR "rd_pass_cut_syncval: ${ran} frames replayed, AURA_WORK's clear skipped on "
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
               "${ran} phone frames, three pictures each handed over back to back; AURA_WORK's "
               "clear skipped on ${skippedFrames}, a lazy clear from the replay before met on "
               "${met}")
