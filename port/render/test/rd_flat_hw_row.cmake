# rd_flat_hw_row: the rc bench's row "v125: untextured sprites by sprite_flat_ps where its
# self-test refused it (exact)" (port/render/rd_try_rows.h RD_TR_V125_FLAT_REFUSED;
# port/render/rd_flat_hw.c rd__flat_hw_refused), on one play fixture whose list 4 draws the
# fog's offset sprite (fx-phone-4657, port/render/test/fixtures/lists/flat_hw.txt), Original 4:3
# at 1x, rd_replay_tool --pass-dump --stats:
#   arm 0  ICO_RD_FLAT_HW=0: sprite_ps draws it;
#   arm 1  ICO_RD_FLAT_HW=sabotage: the self-test refuses the entry by its bytes (a failure with
#          a sound entry, as the Adreno 640's OpenGL ES refuses it by its reference draw): off,
#          sprite_ps draws it;
#   arm 2  arm 1 with the row in force (ICO_RD_TRY_ROW=<ROW>, the tests' word): the entry draws
#          it over the refusal.
# It asserts: arm 1 and arm 2's self-test "failed at texel"; arm 0 and arm 1 off with 0 draws by
# the entry; arm 2 on with every untextured draw seen drawn by it (at least one: the path ran),
# the row named in force and its first draw's line; the same draws and passes in the three arms;
# every PNG of --pass-dump the same bytes in the three arms.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures' folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DOUT=<a folder> -DROW=<the row's index>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
set(index fx-phone-4657)
rd_fixture_expand(${index} "${OUT}/fixtures" dump)
set(rowName "v125: untextured sprites by sprite_flat_ps where its self-test refused it \\(exact\\)")
set(env_0 ICO_RD_FLAT_HW=0)
set(env_1 ICO_RD_FLAT_HW=sabotage)
set(env_2 ICO_RD_FLAT_HW=sabotage ICO_RD_TRY_ROW=${ROW})
set(specRe "stats: flat hw (on|off) \\(self-test ([^\n]*)\\): ([0-9]+) untextured screen draws by sprite_flat_ps of ([0-9]+), ")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
foreach(arm 0 1 2)
  set(dir "${OUT}/${index}-${arm}")
  file(REMOVE_RECURSE "${dir}")
  file(MAKE_DIRECTORY "${dir}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env_${arm}}
                          "${TOOL}" "${dump}" - --pass-dump "${dir}" --stats --aspect 4:3
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  string(REPLACE ";" "," text "${out}\n${err}")
  if(NOT rc EQUAL 0 OR NOT text MATCHES "${specRe}")
    message(FATAL_ERROR "arm ${arm}: exit ${rc}, no flat hw line:\n${out}\n${err}")
  endif()
  set(word_${arm} "${CMAKE_MATCH_1}")
  set(test_${arm} "${CMAKE_MATCH_2}")
  set(taken_${arm} "${CMAKE_MATCH_3}")
  set(seen_${arm} "${CMAKE_MATCH_4}")
  set(text_${arm} "${text}")
  set(draws_${arm} -1)
  set(passes_${arm} -1)
  if(text MATCHES "${drawsRe}")
    set(draws_${arm} "${CMAKE_MATCH_1}")
    set(passes_${arm} "${CMAKE_MATCH_2}")
  endif()
endforeach()

foreach(arm 0 1)
  if(NOT word_${arm} STREQUAL "off" OR NOT taken_${arm} EQUAL 0)
    message(SEND_ERROR "arm ${arm}: ${word_${arm}} with ${taken_${arm}} draws by sprite_flat_ps (want off, 0)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(text_${arm} MATCHES "try rows: ")
    message(SEND_ERROR "arm ${arm}: a try rows line without the row's word")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
foreach(arm 1 2)
  if(NOT test_${arm} MATCHES "^failed at texel")
    message(SEND_ERROR "arm ${arm}: the sabotaged self-test says \"${test_${arm}}\" (want failed at texel)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(NOT word_2 STREQUAL "on" OR taken_2 LESS 1 OR NOT taken_2 EQUAL seen_2)
  message(SEND_ERROR "arm 2: ${word_2} with ${taken_2} of ${seen_2} untextured screen draws by sprite_flat_ps (want on, every one, at least one)")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT text_2 MATCHES "try rows: ${rowName} in force by ICO_RD_TRY_ROW")
  message(SEND_ERROR "arm 2: row ${ROW} is not the flat entry's row (no line naming it in force)")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT text_2 MATCHES "try rows: ${rowName}: an untextured screen draw by sprite_flat_ps at command")
  message(SEND_ERROR "arm 2: no line of the row's first draw by sprite_flat_ps")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT text_2 MATCHES "flat: [^\n]*on for the rc bench's row over its refused self-test")
  message(SEND_ERROR "arm 2: no state line of the entry on for the row")
  math(EXPR failures "${failures} + 1")
endif()
foreach(arm 1 2)
  if(NOT seen_0 EQUAL seen_${arm} OR NOT draws_0 EQUAL draws_${arm} OR
     NOT passes_0 EQUAL passes_${arm} OR draws_0 LESS 0)
    message(SEND_ERROR "arm ${arm}: untextured draws seen ${seen_0}/${seen_${arm}}, draws ${draws_0}/${draws_${arm}}, passes ${passes_0}/${passes_${arm}} (arm 0/arm ${arm}: want equal)")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()

# every target byte for byte
set(d0 "${OUT}/${index}-0")
file(GLOB pngs0 RELATIVE "${d0}" "${d0}/*.png")
list(LENGTH pngs0 n0)
if(n0 LESS 1)
  message(SEND_ERROR "arm 0: no target dumped")
  math(EXPR failures "${failures} + 1")
endif()
foreach(arm 1 2)
  set(d "${OUT}/${index}-${arm}")
  file(GLOB pngs RELATIVE "${d}" "${d}/*.png")
  if(NOT "${pngs0}" STREQUAL "${pngs}")
    message(SEND_ERROR "arm ${arm}: its targets are not arm 0's (${pngs0} | ${pngs})")
    math(EXPR failures "${failures} + 1")
  endif()
  foreach(p IN LISTS pngs0)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${d0}/${p}" "${d}/${p}"
                    RESULT_VARIABLE differs)
    if(NOT differs EQUAL 0)
      message(SEND_ERROR "arm ${arm}: ${p} differs from arm 0's")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
endforeach()

if(failures GREATER 0)
  message(FATAL_ERROR "rd_flat_hw_row: ${failures} failures")
endif()
message(STATUS "rd_flat_hw_row: ${n0} targets the same bytes in three arms; the row drew ${taken_2} of ${seen_2} untextured screen draws by sprite_flat_ps over the refused self-test")
