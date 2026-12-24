# rd_fades_fold_idle_ab: the fades fold's steps of factor 0 left out of the
# reduction at scale 1 (port/render/rd_fades_fold.c rd__fades_fold_idle)
# against the same steps run (ICO_RD_FOLD_IDLE=0, the tests' way).  Every
# fixture the list names (lists/fades_fold_idle.txt) at Original, presented
# at 640x480, under the exact and the fixed-function blend: every target of
# --pass-dump byte for byte, and the log line of each run ("every step's
# factor is 0") saying which way it drew; a fixture whose steps are not idle
# FAILS.  No device: SKIP (77).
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
  foreach(blend attachment fixed)
    foreach(way run left)
      set(dir "${OUT}/${name}-${blend}-${way}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      set(seam "ICO_RD_FOLD_IDLE=1")
      if(way STREQUAL "run")
        set(seam "ICO_RD_FOLD_IDLE=0")
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_RD_BLEND=${blend} ${seam}
                              "${TOOL}" "${dump}" "${dir}-out.png" --pass-dump "${dir}"
                              --present 640x480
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
    endforeach()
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
