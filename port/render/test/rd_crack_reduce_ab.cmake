# rd_crack_reduce_ab: the crack fill inside the reduction (port/render/rd_crack_reduce.c,
# sprite_reduce_crack_ps) against today's fill pass and against no fill, on the fixtures of
# port/render/test/fixtures/lists/crack_reduce.txt (committed frames with no art: the crack
# fill's own and the reduction's), rd_replay_tool <dump> <picture> --stats, three arms:
#   today  ICO_RD_CRACK_REDUCE=0 (the fill at list 7, rd_crack_fill.c);
#   new    ICO_RD_CRACK_REDUCE=1 (=sabotage with -DSABOTAGE=1);
#   none   ICO_RD_CRACK_REDUCE=0 --no-crack-fill;
# at:
#   phone   the PowerVR phone's Resolution Auto (Enhanced, 2364x1080, full height, Full pixel,
#           presented at 2364x1080: the reduction 1:1) under the tile class's fakes;
#   desk3x  Enhanced 3x at 4:3, full height;
#   desk2x  Enhanced 2x at 4:3 without full height (SCENE's rows and DISPLAY's apart where the
#           frame draws the half height);
# each picture read by rd_png_diff (port/render/tools/rd_png_diff.c): today against none (the
# pixels today's fill changes), new against none, the crack pixels left (today's changed, the
# new one's not), new against today (pixels, levels) and the new form's pixels where today's
# fill changed nothing.  Per fixture and setting it asserts:
#   - arm new's "stats: crack reduce on (self-test passed" (sabotage: "off", the self-test
#     failed, 0 frames: the mutation caught) and arm today's "off";
#   - no crack pixel left and no pixel changed where today's fill changed nothing (the goal:
#     no visible crack, no new artifact); the most levels at the fills printed;
#   - a frame the unit refused (0 frames inside the reduction: its why printed) the same bytes
#     as today's;
# and over the list at least one frame drawn with the fill inside the reduction (the path
# ran), without the sabotage.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DDIFF=<rd_png_diff> -DFIXTURE_TOOL=<rd_fixture_tool>
# -DFIXTURES=<the fixtures' folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the
# list> -DOUT=<a folder> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
rd_fixture_list("${LIST}" names)

set(args_phone --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
set(args_desk3x --enhanced --resolution 3x --aspect 1.3333 --full-height --present 1920x1440)
set(args_desk2x --enhanced --resolution 2x --aspect 1.3333 --present 1280x960)
set(env_phone ICO_VK_FAKE_LIMITS=moltenvk)
set(env_desk3x "")
set(env_desk2x "")
if(SABOTAGE)
  set(settings phone)
  set(newWord ICO_RD_CRACK_REDUCE=sabotage)
else()
  set(settings phone desk3x desk2x)
  set(newWord ICO_RD_CRACK_REDUCE=1)
endif()

# the self-test's words hold parentheses (the case names, the counts): taken
# up to the last "): N frames" of the line
set(statRe "stats: crack reduce (on|off) \\(self-test ([^\n]*)\\): ([0-9]+) frames with the fill inside the reduction of ([0-9]+)([^\n]*)")
set(diffRe "png diff: [0-9]+ x [0-9]+, today against none ([0-9]+) pixels, new against none ([0-9]+), left ([0-9]+), new against today ([0-9]+) pixels at most ([0-9]+) levels, ([0-9]+) of them")
set(taken 0)
set(runs 0)
foreach(index IN LISTS names)
  rd_fixture_expand(${index} "${OUT}/fixtures" dump)
  foreach(s IN LISTS settings)
    set(skipped FALSE)
    foreach(arm today new none)
      set(word ICO_RD_CRACK_REDUCE=0)
      set(extra "")
      if(arm STREQUAL "new")
        set(word ${newWord})
      elseif(arm STREQUAL "none")
        set(extra --no-crack-fill)
      endif()
      set(pic "${OUT}/${index}-${s}-${arm}.png")
      file(REMOVE "${pic}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${s}} ${word}
                              "${TOOL}" "${dump}" "${pic}" --stats ${args_${s}} ${extra}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      if(NOT rc EQUAL 0 AND arm STREQUAL "today" AND "${err}" MATCHES "cannot show")
        message(STATUS "${index} ${s}: skipped (drawn narrower than the setting's aspect)")
        set(skipped TRUE)
        break()
      endif()
      if(NOT rc EQUAL 0 OR NOT EXISTS "${pic}" OR NOT "${out}" MATCHES "${statRe}")
        message(SEND_ERROR "${index} ${s} ${arm}: exit ${rc}, no picture or no crack reduce line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        break()
      endif()
      string(REGEX MATCH "${statRe}" m "${out}")
      set(on_${arm} "${CMAKE_MATCH_1}")
      set(test_${arm} "${CMAKE_MATCH_2}")
      set(frames_${arm} "${CMAKE_MATCH_3}")
      set(why_${arm} "${CMAKE_MATCH_5}")
    endforeach()
    if(skipped)
      continue()
    endif()
    math(EXPR runs "${runs} + 1")
    set(tag "${index} ${s}")
    if(NOT on_today STREQUAL "off" OR NOT frames_today EQUAL 0)
      message(SEND_ERROR "${tag}: arm today not off (${on_today}, ${frames_today} frames)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(SABOTAGE)
      if(NOT on_new STREQUAL "off" OR NOT test_new MATCHES "failed" OR NOT frames_new EQUAL 0)
        message(SEND_ERROR "${tag}: the sabotage not caught (${on_new}, self-test ${test_new}, ${frames_new} frames)")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(NOT on_new STREQUAL "on" OR NOT test_new MATCHES "^passed")
      message(SEND_ERROR "${tag}: arm new not on (${on_new}, self-test ${test_new})")
      math(EXPR failures "${failures} + 1")
    endif()
    execute_process(COMMAND "${DIFF}" "${OUT}/${index}-${s}-today.png" "${OUT}/${index}-${s}-new.png"
                            "${OUT}/${index}-${s}-none.png"
                    RESULT_VARIABLE rc OUTPUT_VARIABLE dout ERROR_VARIABLE derr)
    if(NOT rc EQUAL 0 OR NOT "${dout}" MATCHES "${diffRe}")
      message(SEND_ERROR "${tag}: rd_png_diff exit ${rc}: ${dout}${derr}")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    set(fillT "${CMAKE_MATCH_1}")
    set(fillN "${CMAKE_MATCH_2}")
    set(left "${CMAKE_MATCH_3}")
    set(differ "${CMAKE_MATCH_4}")
    set(levels "${CMAKE_MATCH_5}")
    set(elsewhere "${CMAKE_MATCH_6}")
    message(STATUS "${tag}: ${frames_new} frames inside the reduction${why_new}; crack pixels: "
                   "today's fill ${fillT}, the new one ${fillN}, left ${left}; new against today "
                   "${differ} pixels at most ${levels} levels, ${elsewhere} where today's fill "
                   "changed nothing")
    if(frames_new GREATER 0)
      math(EXPR taken "${taken} + 1")
      if(NOT left EQUAL 0 OR NOT elsewhere EQUAL 0)
        message(SEND_ERROR "${tag}: ${left} crack pixels left, ${elsewhere} changed where today's fill changed nothing")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(NOT differ EQUAL 0)
      message(SEND_ERROR "${tag}: refused, yet ${differ} pixels differ from today's")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
endforeach()
if(runs EQUAL 0)
  message(FATAL_ERROR "rd_crack_reduce_ab: no fixture replayed")
endif()
if(NOT SABOTAGE AND taken EQUAL 0)
  message(SEND_ERROR "rd_crack_reduce_ab: no frame drew the fill inside the reduction over ${runs} runs (the path never ran)")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_crack_reduce_ab: ${failures} failures over ${runs} runs")
endif()
message(STATUS "rd_crack_reduce_ab: ${runs} runs, ${taken} with the fill inside the reduction")
