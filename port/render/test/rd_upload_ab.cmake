# rd_upload_ab: two ways of uploading the game's textures give the same
# picture (issue 243).  Every fixture of LIST, expanded into ${OUT}/fixtures,
# replayed twice in the Original preset by rd_replay_tool --pass-dump --stats
# --repeat 2 (REPEATS: more counts, one after the other: 1 is the picture
# that uploads every texture), with the words of ENV_A and of ENV_B; every target PNG of the
# two equal byte for byte.
#   rd_upload_levels_ab  A every mip chain whole (ICO_RD_FAKE_ALL_LEVELS=1),
#                        B the levels the draws reach (rd_upload.c texLevels)
#   rd_upload_form_ab    OpenGL 4.3 without buffer storage, A the pixel unpack
#                        buffer, B client memory (port/rhi/gl/gl_upload.c), the
#                        start's times given (ICO_GL_FAKE_UPLOAD_MS)
#   rd_upload_form_storage_ab  the same with buffer storage: the mapping read
# REGEX_A, REGEX_B: a line each run must print.  FEWER: over the fixtures B
# makes fewer copies than A (the stats lines).  A device missing in A: SKIP.
# -DTOOL -DOUT -DLIST -DFIXTURE_TOOL -DFIXTURES -DFIXTURE_HELPERS
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
cmake_policy(SET CMP0057 NEW) # if(... IN_LIST ...) in a -P script
set(failures 0)
include("${FIXTURE_HELPERS}")
rd_fixture_list("${LIST}" fxNames)
if(NOT REPEATS)
  set(REPEATS 2)
endif()
set(compared 0)
set(copies_A 0)
set(copies_B 0)
foreach(name IN LISTS fxNames)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  if(NOT dump)
    continue()
  endif()
  foreach(rep IN LISTS REPEATS)
    foreach(v A B)
      set(dir "${OUT}/${name}-${v}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ICO_RD_CHECKS_ONLY=none ${ENV_${v}} "${TOOL}"
                              "${dump}" /dev/null --pass-dump "${dir}" --stats --repeat ${rep}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      set(text "${out}\n${err}")
      if(rc EQUAL 77 AND v STREQUAL "A")
        message(STATUS "SKIP: no device")
        return()
      endif()
      if(NOT rc EQUAL 0)
        message(FATAL_ERROR "${name} ${v}: exit ${rc}:\n${text}")
      endif()
      if(REGEX_${v} AND NOT text MATCHES "${REGEX_${v}}")
        message(SEND_ERROR "${name} ${v}: no line matching ${REGEX_${v}}:\n${err}")
        math(EXPR failures "${failures} + 1")
      endif()
      string(REGEX MATCHALL "stats: [0-9]+ draws, [^\n]* ([0-9]+) copies" lines "${text}")
      foreach(l IN LISTS lines)
        string(REGEX MATCH "([0-9]+) copies" l "${l}")
        math(EXPR copies_${v} "${copies_${v}} + ${CMAKE_MATCH_1}")
      endforeach()
    endforeach()
    file(GLOB pngs RELATIVE "${OUT}/${name}-A" "${OUT}/${name}-A/*.png")
    file(GLOB pngsB RELATIVE "${OUT}/${name}-B" "${OUT}/${name}-B/*.png")
    if(NOT "SCENE.png" IN_LIST pngs OR NOT "${pngs}" STREQUAL "${pngsB}")
      message(SEND_ERROR "${name}: the targets written: [${pngs}] and [${pngsB}]")
      math(EXPR failures "${failures} + 1")
    endif()
    foreach(png IN LISTS pngs)
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${name}-A/${png}"
                              "${OUT}/${name}-B/${png}" RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${name}: ${png} differs")
        math(EXPR failures "${failures} + 1")
      endif()
      math(EXPR compared "${compared} + 1")
    endforeach()
    if(failures EQUAL 0)
      file(REMOVE_RECURSE "${OUT}/${name}-A" "${OUT}/${name}-B")
    endif()
  endforeach()
endforeach()
message(STATUS "rd_upload_ab: ${compared} targets compared; copies ${copies_A} and ${copies_B}")
if(compared EQUAL 0)
  message(FATAL_ERROR "rd_upload_ab: nothing compared")
endif()
if(FEWER AND NOT copies_B LESS copies_A)
  message(SEND_ERROR "rd_upload_ab: ${copies_B} copies, not fewer than ${copies_A}")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_upload_ab: ${failures} failures")
endif()
