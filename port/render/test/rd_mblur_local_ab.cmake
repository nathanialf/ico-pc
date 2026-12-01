# rd_mblur_local_ab: the motion blur on the local read by its own entry (port/render/
# rd_mblur_local.c, fx_local_mblur_ps: fx_local_ps without the above-1x kernel, the fades fold,
# DATE and the alpha test) against fx_local_ps, byte for byte, on every fixture of the list
# (port/render/test/fixtures/lists/mblur_local.txt), rd_replay_tool DUMP - --pass-dump DIR
# --stats, arm 0 ICO_RD_MBLUR_LOCAL=0 against arm 1 ICO_RD_MBLUR_LOCAL=1 (=sabotage with
# -DSABOTAGE=1), at:
#   phone  the PowerVR phone's setting (ICO_VK_FAKE_LIMITS=moltenvk: lavapipe under the tile
#          class's fakes keeps its local read, so the profile's fxDstLocal is on and
#          rd_fx_plan.c draws the motion blur in the open pass by the local form, as the
#          owner's phone does, "fx local read on"), Enhanced 2364x1080 Full height Full pixel;
#   orig   the same fakes at Original 4:3 1x, no --present (the targets alone, no PRESENT.png).
# Per fixture and setting:
#   - every PNG of --pass-dump the same bytes in both arms (the same set, PRESENT.png among
#     them where the setting has --present), the same draws and passes ("stats: N draws, M passes");
#   - arm 0 "stats: mblur local off" with 0 taken;
#   - arm 1 "mblur local on (self-test passed" with every motion blur on the local read seen
#     taken (N of N, N > 0); at the phone's setting the fixture's declared mblur_local_seen
#     and mblur_local_taken (the path ran);
#   - sabotage (the phone's setting alone): arm 1 "off" with its self-test "failed at texel",
#     0 taken, the PNGs arm 0's bytes; the declared mblur_local_seen.
# No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder> [-DSABOTAGE=1]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
set(fakes ICO_VK_FAKE_LIMITS=moltenvk)
set(args_phone --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
set(args_orig --aspect 4:3)
if(SABOTAGE)
  set(settings phone)
  set(armB ICO_RD_MBLUR_LOCAL=sabotage)
else()
  set(settings phone orig)
  set(armB ICO_RD_MBLUR_LOCAL=1)
endif()
# the self-test's words taken greedily within the line: a failure's words hold brackets
set(statRe "stats: mblur local (on|off) \\(self-test ([^\n]*)\\): ([0-9]+) of ([0-9]+) motion blurs on the local read by fx_local_mblur_ps")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(failures 0)
set(total 0)
set(first TRUE)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${name})
  foreach(s IN LISTS settings)
    set(tag "${name}-${s}")
    set(bad FALSE)
    foreach(arm a b)
      if(arm STREQUAL "a")
        set(sw ICO_RD_MBLUR_LOCAL=0)
      else()
        set(sw ${armB})
      endif()
      file(MAKE_DIRECTORY "${OUT}/${tag}/${arm}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${fakes} ${sw}
                              "${TOOL}" "${dump}" - --pass-dump "${OUT}/${tag}/${arm}" --stats
                              ${args_${s}}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(first AND rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      set(first FALSE)
      string(REPLACE ";" "," flat "${out}")
      if(NOT rc EQUAL 0 OR NOT flat MATCHES "${statRe}" OR NOT flat MATCHES "${drawsRe}")
        message(SEND_ERROR "${tag} ${arm}: exit ${rc}, no mblur local or draws line:\n${out}\n${err}")
        math(EXPR failures "${failures} + 1")
        set(bad TRUE)
        break()
      endif()
      string(REGEX MATCH "${statRe}" m "${flat}")
      set(word_${arm} "${CMAKE_MATCH_1}")
      set(test_${arm} "${CMAKE_MATCH_2}")
      set(taken_${arm} "${CMAKE_MATCH_3}")
      set(seen_${arm} "${CMAKE_MATCH_4}")
      string(REGEX MATCH "${drawsRe}" m "${flat}")
      set(draws_${arm} "${CMAKE_MATCH_1}")
      set(passes_${arm} "${CMAKE_MATCH_2}")
      set(out_${arm} "${out}")
    endforeach()
    if(bad)
      continue()
    endif()
    message(STATUS "${tag}: A ${word_a} ${taken_a} of ${seen_a}, ${draws_a} draws ${passes_a} "
                   "passes; B ${word_b} (self-test ${test_b}) ${taken_b} of ${seen_b}, "
                   "${draws_b} draws ${passes_b} passes")
    if(NOT word_a STREQUAL "off" OR NOT taken_a EQUAL 0)
      message(SEND_ERROR "${tag}: arm 0 (ICO_RD_MBLUR_LOCAL=0) says ${word_a} with ${taken_a} taken")
      math(EXPR failures "${failures} + 1")
    endif()
    if(SABOTAGE)
      rd_fixture_require(${name} "${out_b}" mblur_local_seen)
      if(NOT word_b STREQUAL "off" OR NOT taken_b EQUAL 0 OR NOT test_b MATCHES "^failed at texel")
        message(SEND_ERROR "${tag}: the sabotaged arm says ${word_b} (self-test ${test_b}) with "
                           "${taken_b} taken (want off, failed at texel, 0)")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      if(s STREQUAL "phone")
        rd_fixture_require(${name} "${out_b}" mblur_local_seen mblur_local_taken)
      endif()
      if(NOT word_b STREQUAL "on" OR NOT test_b MATCHES "^passed" OR seen_b EQUAL 0 OR
         NOT taken_b EQUAL seen_b)
        message(SEND_ERROR "${tag}: arm 1 says ${word_b} (self-test ${test_b}) with ${taken_b} of "
                           "${seen_b} taken (want on, passed, every one)")
        math(EXPR failures "${failures} + 1")
      endif()
      math(EXPR total "${total} + ${taken_b}")
    endif()
    if(NOT draws_a EQUAL draws_b OR NOT passes_a EQUAL passes_b)
      message(SEND_ERROR "${tag}: ${draws_b} draws ${passes_b} passes against ${draws_a} and ${passes_a}")
      math(EXPR failures "${failures} + 1")
    endif()
    file(GLOB pa RELATIVE "${OUT}/${tag}/a" "${OUT}/${tag}/a/*.png")
    file(GLOB pb RELATIVE "${OUT}/${tag}/b" "${OUT}/${tag}/b/*.png")
    list(LENGTH pa na)
    list(LENGTH pb nb)
    # the present is written only where the setting asks for one (--present WxH: the tool's
    # second context, rd_replay_tool.c); orig asks for none (18 targets, no PRESENT.png)
    list(SORT pa)
    list(SORT pb)
    list(FIND pa "PRESENT.png" hasPresent)
    list(FIND args_${s} --present wantPresent)
    if(na EQUAL 0 OR NOT "${pa}" STREQUAL "${pb}" OR (wantPresent GREATER -1 AND hasPresent LESS 0))
      message(SEND_ERROR "${tag}: ${na} PNGs against ${nb} (PRESENT.png among them: ${hasPresent}, asked: ${wantPresent})")
      math(EXPR failures "${failures} + 1")
    endif()
    foreach(png IN LISTS pa)
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${tag}/a/${png}"
                              "${OUT}/${tag}/b/${png}" RESULT_VARIABLE differ)
      if(NOT differ EQUAL 0)
        message(SEND_ERROR "${tag}: ${png} differs between the arms")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
  endforeach()
endforeach()
if(NOT SABOTAGE AND total EQUAL 0)
  message(SEND_ERROR "no motion blur drawn by fx_local_mblur_ps over the run")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_mblur_local_ab: ${failures} failures")
endif()
