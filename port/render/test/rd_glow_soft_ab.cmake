# rd_glow_soft_ab: a glow with no light is not drawn either where the screen
# softening is the first thing after it (port/render/rd_glow_light.c;
# docs/port/RENDER_POST.md, "The glow where it adds light"), against the
# chain drawn whole (ICO_RD_GLOW_LIGHT=0), on the committed frame of
# test/fixtures/lists/glow_soft.txt with its motion blur turned into a NOP
# (what the renderer is given with Motion blur off).
#
# Rows (Vulkan on lavapipe; -DAPI=gl or gles: the first three on llvmpipe):
#   orig      Original at 1x: list 11's fade and brightness applied by the
#             reduction (the fades fold), so SCENE's own texture keeps the
#             alpha the softening laid back over it
#   origdrawn the same with those sprites drawn into SCENE
#             (ICO_RD_FADES_FOLD=0): SCENE's alpha is the chain's too
#   enh2x     Enhanced 2x 4:3
#   phone     Enhanced at a phone's 2364x1080, Full height, a tile-based
#             GPU's profile
#   mali      Original at 1x under a Mali device's identity
#   exact     Original at 1x, the exact blend
#   msaa      Enhanced 2x with MSAA: the plan refuses, both runs the chain
#   bare      Original at 1x without the fade and the brightness: nothing
#             rewrites SCENE's alpha before the reduction carries it into
#             DISPLAY, so the plan refuses, both runs the chain
#   blur      Original at 1x with the motion blur drawn (it rewrites SCENE's
#             alpha before the softening): dark, as without this rule
# Checked on every row: DISPLAY, the present and every other image of the pass
# dump the same bytes, alpha too, but the alpha of WORK1, WORK2, WORK3 and
# WORK3_HELD (VD-30), of AA0 and AA1, and of SCENE where the reduction applies
# list 11's sprites; the RGB of those the same.  The plan by the stats' line.
# Where it is dark: the chain begins at most one pass, the run at least 15
# render passes and 13 draws fewer than the chain's.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the
# fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the
# list> -DPY=<python3> -DDIFF=<png_level_diff.py> -DOUT=<a folder the test may
# write> [-DAPI=gl|gles]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
set(rows orig origdrawn enh2x)
if(NOT API)
  list(APPEND rows phone mali exact msaa bare blur)
endif()
set(args_orig --present 640x480)
set(env_orig "")
set(args_origdrawn --present 640x480)
set(env_origdrawn ICO_RD_FADES_FOLD=0)
set(args_enh2x --enhanced --aspect 4:3 --resolution 2x --present 1280x960)
set(env_enh2x "")
set(args_phone --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
set(env_phone ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_VU_PREPASS=0)
set(args_mali --present 640x480)
set(env_mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_LIMITS=mali ICO_RD_VU_PREPASS=0)
set(args_exact --present 640x480)
set(env_exact ICO_RD_BLEND=attachment)
set(args_msaa --enhanced --aspect 4:3 --resolution 2x --aa msaa4 --present 640x480)
set(env_msaa "")
set(args_bare --present 640x480)
set(env_bare "")
set(args_blur --present 640x480)
set(env_blur "")
set(free WORK1.png WORK2.png WORK3.png WORK3_HELD.png AA0.png AA1.png)

function(channels_differ a b ch out)
  execute_process(COMMAND "${PY}" -I "${DIFF}" --channels ${ch} "${a}" "${b}"
                  RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE e)
  if(rc EQUAL 0 AND o MATCHES ", ([0-9]+) pixels differ")
    set(${out} "${CMAKE_MATCH_1}" PARENT_SCOPE)
  else()
    set(${out} "unread (${o}${e})" PARENT_SCOPE)
  endif()
endfunction()

rd_fixture_list("${LIST}" names)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  if(NOT "${RDFX_FIELDS_${name}}" MATCHES "blur:([^ \t]+)[ \t]+last:([^ \t]+)")
    message(FATAL_ERROR "${name}: its list line has no blur: and last: words")
  endif()
  set(blurNop "${CMAKE_MATCH_1}")
  set(lastNop "${CMAKE_MATCH_2}")
  foreach(s IN LISTS rows)
    set(nop --nop "${blurNop}")
    set(want dark)
    if(s STREQUAL "bare")
      set(nop --nop "${blurNop},${lastNop}")
      set(want whole)
    elseif(s STREQUAL "blur")
      set(nop "")
    elseif(s STREQUAL "msaa")
      set(want whole)
    endif()
    foreach(way chain plan)
      set(dir "${OUT}/${name}-${s}-${way}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      set(seam ICO_RD_LAMPS=noglowblur)
      if(way STREQUAL "chain")
        list(APPEND seam ICO_RD_GLOW_LIGHT=0)
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${seam} ${env_${s}}
                              "${TOOL}" "${dump}" "${dir}/out.png" --pass-dump "${dir}" --stats
                              ${nop} ${args_${s}}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE e)
      if(rc EQUAL 77)
        message(STATUS "SKIP: no device: ${e}")
        return()
      endif()
      if(NOT rc EQUAL 0)
        message(FATAL_ERROR "${name} ${s} ${way}: exit ${rc}:\n${e}")
      endif()
      string(REPLACE ";" "," o "${o}")
      if(NOT o MATCHES "stats: ([0-9]+) draws, ([0-9]+) passes")
        message(FATAL_ERROR "${name} ${s} ${way}: no draws and passes in the stats:\n${o}")
      endif()
      set(draws_${way} ${CMAKE_MATCH_1})
      set(passes_${way} ${CMAKE_MATCH_2})
      if(NOT o MATCHES "glow: light plan (on|off): ([a-z]+)[^\n]*, ([0-9]+) passes in the chain,")
        message(FATAL_ERROR "${name} ${s} ${way}: no light plan in the stats:\n${o}")
      endif()
      set(plan "${CMAKE_MATCH_2}")
      set(inChain ${CMAKE_MATCH_3})
    endforeach()
    message(STATUS "${name} ${s}: ${plan}; draws ${draws_chain} -> ${draws_plan}, passes "
                   "${passes_chain} -> ${passes_plan} (${inChain} in the chain)")
    if(NOT plan STREQUAL want)
      message(SEND_ERROR "${name} ${s}: the plan is ${plan}, want ${want}")
      math(EXPR failures "${failures} + 1")
    elseif(want STREQUAL "dark")
      math(EXPR p "${passes_plan} + 15")
      math(EXPR d "${draws_plan} + 13")
      if(inChain GREATER 1 OR p GREATER passes_chain OR d GREATER draws_chain)
        message(SEND_ERROR "${name} ${s}: the dark glow still costs passes or draws (want at most "
                           "1 pass in its chain, 15 passes and 13 draws fewer)")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(passes_plan GREATER passes_chain OR NOT draws_plan EQUAL draws_chain)
      message(SEND_ERROR "${name} ${s}: more passes or another count of draws with the chain drawn")
      math(EXPR failures "${failures} + 1")
    endif()
    set(freeHere ${free})
    if(NOT s STREQUAL "origdrawn")
      list(APPEND freeHere SCENE.png)
    endif()
    if(want STREQUAL "whole")
      set(freeHere "")
    endif()
    file(GLOB pngs RELATIVE "${OUT}/${name}-${s}-chain" "${OUT}/${name}-${s}-chain/*.png")
    list(LENGTH pngs n)
    foreach(need DISPLAY.png PRESENT.png SCENE.png AA0.png)
      list(FIND pngs ${need} at)
      if(at LESS 0)
        message(SEND_ERROR "${name} ${s}: no ${need} in the pass dump")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
    set(alphas "")
    foreach(png IN LISTS pngs)
      set(a "${OUT}/${name}-${s}-chain/${png}")
      set(b "${OUT}/${name}-${s}-plan/${png}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${a}" "${b}"
                      RESULT_VARIABLE same OUTPUT_QUIET ERROR_QUIET)
      if(same EQUAL 0)
        continue()
      endif()
      channels_differ("${a}" "${b}" RGB rgb)
      list(FIND freeHere "${png}" at)
      if(rgb STREQUAL "0" AND NOT at LESS 0)
        list(APPEND alphas "${png}")
        continue()
      endif()
      channels_differ("${a}" "${b}" A alpha)
      message(SEND_ERROR "${name} ${s}: ${png}: RGB ${rgb}, alpha ${alpha} pixels differ")
      math(EXPR failures "${failures} + 1")
    endforeach()
    message(STATUS "${name} ${s}: ${n} images; the alpha alone apart on: ${alphas}")
  endforeach()
endforeach()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_glow_soft_ab: ${failures} failures")
endif()
message(STATUS "rd_glow_soft_ab: every row the same picture")
