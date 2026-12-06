# rd_sheet_fold_phone: the sheet fold's start-up self-test (port/render/rd_sheet_fold_check.c) in
# the Pixel 4 XL's form on lavapipe, through rd_replay_tool --game-selftests on one committed
# fixture (FIXTURE): render passes as VkRenderPass objects (ICO_VK_LEGACY_PASSES=1), the Adreno
# fakes without the destination read, fog early and the fog read in place (its self-test run:
# ICO_RD_CHECKS_ONLY names fog early's and the fold's checks alone), the anisotropic filter (the
# self-test's texture gets the generated levels, its odd sheets minified), the fold held behind
# its self-test (ICO_RD_SHEET_FOLD=held: its self-test decides; off by default in any build).  Two runs: the
# read-only pass's stencil by the device's choice (the load op NONE on lavapipe) and in the
# Vulkan 1.1 form (ICO_RD_RO_STENCIL=layout).  Each must say the fold passed in the phone's form:
# "on (self-test passed: 10 sheets folded in D draws of the split form (loop-free, a draw a region)
# in the fog's read-only depth pass, the run's texture of N levels through the anisotropic
# sampler" with N above 1 and D at least 1 (the split form, the default: the layers' constants in
# each region's block, straight-line, the members' own implicit tap), after fog in place's
# "on (self-test passed".  It fails where the fold stops engaging in that form (the run refused
# for its texture's levels, or the read-only pass not open at the run: the Pixel's rc45 refusals)
# or its picture leaves the 2-level bound.  No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<dir>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DFIXTURE=<name> -DOUT=<dir>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
rd_fixture_expand(${FIXTURE} "${OUT}/fixtures" dump)
set(env ICO_VK_LEGACY_PASSES=1 ICO_VK_FAKE_VENDOR=0x5143 ICO_VK_FAKE_ADRENO=1
        ICO_VK_FAKE_NO_DST=1 ICO_RD_FOG_EARLY=1 ICO_RD_SHEET_FOLD=held
        "ICO_RD_CHECKS_ONLY=fog early,sheet fold")
set(failures 0)
foreach(form default layout)
  if(form STREQUAL "layout")
    set(sw ICO_RD_RO_STENCIL=layout)
  else()
    set(sw ICO_RD_RO_STENCIL=)
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env "TMPDIR=${OUT}" ${env} ${sw} "${TOOL}"
                          "${dump}" "${OUT}/${form}.png" --enhanced --present 1520x720
                          --full-height --full-pixel --filter anisotropic --game-selftests
                  RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE e)
  # (the output's semicolons are commas here: a CMake list's separator)
  string(REPLACE ";" "," all "${o}\n${e}")
  file(WRITE "${OUT}/${form}.log" "${all}")
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${e}")
    return()
  endif()
  if(NOT rc EQUAL 0)
    message(SEND_ERROR "rd_sheet_fold_phone: ${form}: the tool exited ${rc}: ${OUT}/${form}.log")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  if(NOT all MATCHES "fog in place: on \\(self-test passed")
    message(SEND_ERROR "rd_sheet_fold_phone: ${form}: fog in place not on (the fold's read-only "
                       "pass needs it): ${OUT}/${form}.log")
    math(EXPR failures "${failures} + 1")
  endif()
  set(re "sheet fold: a run of stacked additive sheets drawn as one draw \\(sheet_fold_ps\\): on \\(self-test passed: 10 sheets folded in ([1-9][0-9]*) draws of the split form \\(loop-free, a draw a region\\) in the fog's read-only depth pass, the run's texture of ([0-9]+) levels through the anisotropic sampler, ([0-9]+) of ([0-9]+) colour bytes differ by up to ([0-9]) levels")
  if(all MATCHES "${re}")
    set(levels "${CMAKE_MATCH_2}")
    message(STATUS "rd_sheet_fold_phone: ${form}: passed: ${CMAKE_MATCH_1} draws, ${CMAKE_MATCH_2} levels, ${CMAKE_MATCH_3} of ${CMAKE_MATCH_4} bytes differ, up to ${CMAKE_MATCH_5}")
    if(levels LESS 2)
      message(SEND_ERROR "rd_sheet_fold_phone: ${form}: the texture had ${levels} level (the "
                         "anisotropic filter's chain not generated): ${OUT}/${form}.log")
      math(EXPR failures "${failures} + 1")
    endif()
  else()
    string(REGEX MATCH "sheet fold: [^\n]*" said "${all}")
    message(SEND_ERROR "rd_sheet_fold_phone: ${form}: the fold did not pass in the phone's form "
                       "(${said}): ${OUT}/${form}.log")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_sheet_fold_phone: ${failures} failure(s)")
endif()
