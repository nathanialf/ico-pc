# rd_release_on_default: the five exact units on in a release by the owner's ruling for lamps of
# 2026-12-12 (the VU passes' early twins rd_vu_early.c, the shadows over the volumes' rectangles
# rd_shadow_rects.c, the DATE snapshot's pass over its area rd_date_area.c, the depth copied
# without its stencil rd_depth_alone.c, the last step without SCENE's dead depth rd_tail_depth.c)
# held to their build's default in whatever build runs it (a release's or a release candidate's:
# the default is 1 in both), on one committed frame with no art (-DFIXTURE,
# docs/port/TESTING_FIXTURES.md), rd_replay_tool --game-selftests (the game's start-up checks in
# its order; the default arm's checks the five and the units their frames draw through, by
# ICO_RD_CHECKS_ONLY: the shadow count, the volumes' entry and the menu's entries with the two
# checks that run them; the VU entries' checks are bracketed and always run), at a 640x448 window,
# full height:
#   default  no word of the five set: each unit's first ask names "the build's default, on in a
#            release" (held until its self-test passes) and each self-test passed ("on (self-test
#            passed"): the check ran on the device and the unit is on;
#   zero     each word at 0 (ICO_RD_VU_EARLY=0 ICO_RD_SHADOW_RECTS=0 ICO_RD_DATE_AREA=0
#            ICO_RD_DEPTH_ALONE=0 ICO_RD_TAIL_DEPTH=0), the five checks alone
#            (ICO_RD_CHECKS_ONLY): each unit's state line off by its word, no self-test passed.
# The A/B of each unit's picture is its own test (rd_vu_early_ab, rd_shadow_rects_ab,
# rd_date_area_ab, rd_depth_alone_ab, rd_tail_depth_ab).  Its run time on lavapipe with the
# validation layer is in tools/ci_costs.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures' folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DFIXTURE=<name> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
rd_fixture_expand(${FIXTURE} "${OUT}/fixtures" dump)
set(args --enhanced --resolution 640x448 --full-height --present 640x448 --game-selftests)
set(words ICO_RD_VU_EARLY ICO_RD_SHADOW_RECTS ICO_RD_DATE_AREA ICO_RD_DEPTH_ALONE ICO_RD_TAIL_DEPTH)
set(names "vu early" "shadow rects" "date area" "depth alone" "tail depth")
set(unset "")
set(zero "")
foreach(w IN LISTS words)
  list(APPEND unset --unset=${w})
  list(APPEND zero ${w}=0)
endforeach()
set(only "ICO_RD_CHECKS_ONLY=depth alone,tail depth,vu early,shadow rects,date area")
# the default arm's checks: the five and those whose units their frames draw through (the shadow
# count and the volumes' entry, the menu's entries through the two checks that run them); the
# VU entries' checks are bracketed and run whatever it names
set(env_default ${unset} "ICO_RD_CHECKS_ONLY=shadow count,shadow volumes,crack fill swap,lamps,menu lean,depth alone,tail depth,vu early,shadow rects,date area")
set(env_zero ${zero} "${only}")
foreach(arm default zero)
  set(dir "${OUT}/${FIXTURE}-${arm}")
  file(REMOVE_RECURSE "${dir}")
  file(MAKE_DIRECTORY "${dir}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${arm}} "${TOOL}" "${dump}"
                          "${dir}/picture.png" ${args}
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  file(WRITE "${dir}.txt" "${out}\n--- stderr ---\n${err}")
  # (the output's semicolons read as commas)
  string(REPLACE ";" "," flat "${out}\n${err}")
  if(NOT rc EQUAL 0)
    message(SEND_ERROR "${arm}: exit ${rc} (${dir}.txt)")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  foreach(i RANGE 4)
    list(GET names ${i} name)
    list(GET words ${i} word)
    # the vu early's state line holds its description before the state; the others' state follows
    # the name
    if(name STREQUAL "vu early")
      set(lead "rd: vu early: [^\n]*: ")
    else()
      set(lead "rd: ${name}: ")
    endif()
    set(passed "${lead}on \\(self-test passed")
    if(arm STREQUAL "default")
      if(name STREQUAL "vu early")
        set(askRe "${lead}held until its start-up self-test passes \\(the build's default, on in a release")
      else()
        set(askRe "${lead}asked, held until its start-up self-test passes \\(the build's default, on in a release\\)")
      endif()
      if(NOT flat MATCHES "${askRe}")
        message(SEND_ERROR "default: ${name}: no first ask by the build's default, on in a release (${dir}.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(NOT flat MATCHES "${passed}")
        message(SEND_ERROR "default: ${name}: its self-test did not pass or did not run (no \"on (self-test passed\"; ${dir}.txt)")
        math(EXPR failures "${failures} + 1")
      else()
        message(STATUS "default: ${name}: on by the build's default, its self-test passed")
      endif()
    else()
      if(NOT flat MATCHES "${lead}off \\(${word}=0\\)")
        message(SEND_ERROR "zero: ${name}: no state line off by ${word}=0 (${dir}.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
      if(flat MATCHES "${passed}")
        message(SEND_ERROR "zero: ${name}: a self-test passed under ${word}=0 (${dir}.txt)")
        math(EXPR failures "${failures} + 1")
      else()
        message(STATUS "zero: ${name}: off by ${word}=0")
      endif()
    endif()
  endforeach()
endforeach()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_release_on_default: ${failures} failures")
endif()
