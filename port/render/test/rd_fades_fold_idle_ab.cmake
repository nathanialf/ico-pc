# rd_fades_fold_idle_ab: the fades fold's steps of factor 0 left out of the
# reduction at scale 1 (port/render/rd_fades_fold.c rd__fades_fold_idle)
# against the same steps run (ICO_RD_FOLD_IDLE=0, the tests' way).  Every
# fixture the list names (lists/fades_fold_idle.txt) at Original, presented
# at 640x480, under the exact and the fixed-function blend: every target of
# --pass-dump byte for byte, and the log line of each run ("every step's
# factor is 0") saying which way it drew; a fixture whose steps are not idle
# FAILS.  No device: SKIP (77).
# -DGLES=1 (rd_fades_fold_idle_ab_gles; the test's environment chooses OpenGL
# ES): there is no fx_reduce_ps there, so the reduction, without the steps'
# flag, is drawn by fx_plain_ps in place of fx_sprite_ps.  Both ways as an
# immediate-mode GPU and as a phone's (ICO_GL_FAKE_VENDOR_ID=5143); on the
# phone's the run without the steps must draw one sprite more by fx_plain_ps,
# and every target is the same bytes all the same.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the
# fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<a
# fixture list> -DOUT=<a folder the test may write>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
set(compared 0)
rd_fixture_list("${LIST}" names)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  set(kinds attachment fixed)
  if(GLES)
    set(kinds desktop phone)
  endif()
  foreach(blend IN LISTS kinds)
    foreach(way run left)
      set(dir "${OUT}/${name}-${blend}-${way}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      set(seam "ICO_RD_FOLD_IDLE=1")
      if(way STREQUAL "run")
        set(seam "ICO_RD_FOLD_IDLE=0")
      endif()
      set(kind "ICO_RD_BLEND=${blend}")
      set(more "")
      if(GLES)
        set(kind "ICO_GL_FAKE_VENDOR_ID=0")
        if(blend STREQUAL "phone")
          set(kind "ICO_GL_FAKE_VENDOR_ID=5143")
        endif()
        set(more --stats --game-selftests)
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${kind} ${seam}
                              "${TOOL}" "${dump}" "${dir}-out.png" --pass-dump "${dir}"
                              --present 640x480 ${more}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      if(NOT rc EQUAL 0)
        message(FATAL_ERROR "${name} ${blend} ${way}: exit ${rc}:\n${err}")
      endif()
      set(want "run all the same")
      if(way STREQUAL "left")
        set(want "drawn without them, the same bytes")
      endif()
      if(NOT "${err}${out}" MATCHES "every step's factor is 0 [^\n]*${want}")
        message(SEND_ERROR "${name} ${blend} ${way}: no line saying the steps of factor 0 were "
                           "\"${want}\"")
        math(EXPR failures "${failures} + 1")
      endif()
      set(plain_${way} -1)
      if("${err}${out}" MATCHES "([0-9]+) sprites without a blend by fx_plain_ps of ([0-9]+)")
        set(plain_${way} ${CMAKE_MATCH_1})
      endif()
    endforeach()
    if(GLES)
      message(STATUS "${name} ${blend}: by fx_plain_ps ${plain_run} with the steps, ${plain_left} without")
      math(EXPR one "${plain_run} + 1")
      if(blend STREQUAL "phone" AND (plain_run LESS 0 OR NOT plain_left EQUAL one))
        message(SEND_ERROR "${name} ${blend}: ${plain_left} sprites by fx_plain_ps without the "
                           "steps, ${plain_run} with them (one more wanted)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    set(a "${OUT}/${name}-${blend}-run")
    set(b "${OUT}/${name}-${blend}-left")
    file(GLOB pngs RELATIVE "${a}" "${a}/*.png")
    if(NOT pngs)
      message(FATAL_ERROR "${name} ${blend}: no target written")
    endif()
    foreach(png IN LISTS pngs)
      math(EXPR compared "${compared} + 1")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${a}/${png}" "${b}/${png}"
                      RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${name} ${blend}: ${png} is not the same bytes")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
  endforeach()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0 OR compared EQUAL 0)
  message(FATAL_ERROR "rd_fades_fold_idle_ab: ${failures} failures, ${compared} targets compared")
endif()
message(STATUS "rd_fades_fold_idle_ab: ${compared} targets the same bytes")
