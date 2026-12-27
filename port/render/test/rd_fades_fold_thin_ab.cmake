# rd_fades_fold_thin_ab: the fades fold with the steps that change no texel
# left out (port/render/rd_fades_fold.c rd__fades_fold_thin) against every
# step run (ICO_RD_FOLD_IDLE=0, the tests' way), on the frames of
# lists/fades_fold_thin.txt: the log's line says one step of two is left out
# (run all the same in the other arm), and every PNG of --pass-dump, the
# present too, is the same bytes, alpha included.  Vulkan (lavapipe): Original
# 1x under the exact and the fixed-function blend, Enhanced 2x 4:3, the phone's
# setting; -DAPI=gl or gles: Original 1x and Enhanced 2x.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the
# fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the
# list> -DOUT=<a folder the test may write> [-DAPI=gl|gles]
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
set(rows orig enh2x)
if(NOT API)
  list(APPEND rows exact phone)
endif()
set(args_orig --present 640x480)
set(env_orig "")
set(args_exact --present 640x480)
set(env_exact ICO_RD_BLEND=attachment)
set(args_enh2x --enhanced --aspect 4:3 --resolution 2x --present 1280x960)
set(env_enh2x "")
set(args_phone --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
set(env_phone ICO_VK_FAKE_LIMITS=moltenvk ICO_RD_VU_PREPASS=0)
rd_fixture_list("${LIST}" names)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  foreach(s IN LISTS rows)
    foreach(way run left)
      set(dir "${OUT}/${name}-${s}-${way}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      set(seam ICO_RD_FOLD_IDLE=1)
      set(want "left out of the reduction, the same bytes")
      if(way STREQUAL "run")
        set(seam ICO_RD_FOLD_IDLE=0)
        set(want "run all the same")
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${s}} ${seam}
                              "${TOOL}" "${dump}" - --pass-dump "${dir}" ${args_${s}}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE e)
      if(rc EQUAL 77)
        message(STATUS "SKIP: no device: ${e}")
        return()
      endif()
      if(NOT rc EQUAL 0)
        message(FATAL_ERROR "${name} ${s} ${way}: exit ${rc}:\n${e}")
      endif()
      if(NOT "${e}${o}" MATCHES "fades fold: 1 of 2 steps change no texel [^\n]*: ${want}")
        message(SEND_ERROR "${name} ${s} ${way}: no line saying 1 of 2 steps was \"${want}\"")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
    file(GLOB pngs RELATIVE "${OUT}/${name}-${s}-run" "${OUT}/${name}-${s}-run/*.png")
    list(LENGTH pngs n)
    if(n EQUAL 0)
      message(FATAL_ERROR "${name} ${s}: no target written")
    endif()
    foreach(png IN LISTS pngs)
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files
                              "${OUT}/${name}-${s}-run/${png}" "${OUT}/${name}-${s}-left/${png}"
                      RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${name} ${s}: ${png} is not the same bytes")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
    message(STATUS "${name} ${s}: ${n} targets the same bytes")
  endforeach()
endforeach()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_fades_fold_thin_ab: ${failures} failures")
endif()
