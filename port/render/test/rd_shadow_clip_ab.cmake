# rd_shadow_clip_ab, rd_shadow_clip_sabotage: the shadow count's box from the
# volumes' vertices (ICO_RD_SHADOW_CLIP=0) against from their triangles
# clipped to the picture (=1; port/render/rd_shadow_box.c
# rd_sb_extent_add_tri, docs/port/WORK_BUFFERS.md "The shadows over the
# volumes' box"), byte for byte.  For every fixture the list names
# (port/render/test/fixtures/lists/shadow_box.txt, docs/port/TESTING_FIXTURES.md;
# a listed fixture that is absent or does not expand to its pinned SHA-256
# FAILS), expanded into OUT, then rd_replay_tool's --pass-dump with --stats
# under the store plan (ICO_RD_STORE_PLAN=1), the box on (ICO_RD_SHADOW_BOX=1),
# the programs' own entries (ICO_RD_VU_PREPASS=0), at:
#   p4xl   the Pixel 4 XL's (ICO_VK_FAKE_LIMITS=moltenvk, ICO_VK_FAKE_NO_DST=1:
#          DATE by the R8 snapshot, the count in one draw): Enhanced,
#          3040x1440, Full height, presented 3040x1440;
#   phone  the PowerVR phone's (moltenvk: DATE through the stencil bit):
#          Enhanced, 2364x1080, Full height, Full pixel, presented 2364x1080.
# MODE=ab: each pair every PNG (SCENE, SHADOW0-2, the count target, DISPLAY,
# PRESENT, every other target) the same bytes, the same draws and passes; the
# =0 run says "shadow clip off", the =1 run "shadow clip on" with its count's
# box no larger than the vertices'; the path ran: the fixtures with volumes
# (shadow_volume_draws>=1, rd_fixture_require) box a count at each setting.
# The fixtures' volumes (rd_fixture.c RD_FX_GEN_SHTRIS: a footprint about the
# middle) reach no edge, so both boxes are the same there: the rc frames that
# reach past an edge are the bench's (rd_bench.c RD_BENCH_S_SB_CLIP).
# MODE=sabotage: the =1 run under ICO_RD_SHADOW_CLIP=sabotage (the count's box
# cut at the target's middle column): it must say "shadow clip sabotage", draw
# a smaller box, and change at least one target of a fixture with volumes at
# p4xl (the comparison sees a wrong box).  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the
# fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<a
# fixture list> -DOUT=<a folder the test may write> -DMODE=ab|sabotage
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
rd_fixture_list("${LIST}" names)
set(dumps "")
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  list(APPEND dumps "${d}")
  set(name_${d} "${name}")
  execute_process(COMMAND "${FIXTURE_TOOL}" props "${FIXTURES}/${name}.rdfix"
                  OUTPUT_VARIABLE p RESULT_VARIABLE rc)
  set(novolume_${d} FALSE)
  if(rc EQUAL 0 AND p MATCHES "(^|\n)shadow_volume_draws=0(\n|$)")
    set(novolume_${d} TRUE)
  endif()
endforeach()
list(LENGTH dumps ndumps)

set(common ICO_RD_STORE_PLAN=1 ICO_RD_VU_PREPASS=0 ICO_RD_SHADOW_BOX=1)
set(args_p4xl --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
set(env_p4xl ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(args_phone --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
set(env_phone ICO_VK_FAKE_LIMITS=moltenvk)
if("${MODE}" STREQUAL "sabotage")
  set(settings p4xl)
  set(onWord sabotage)
else()
  set(settings p4xl phone)
  set(onWord 1)
endif()

set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(clipRe "stats: shadow clip (on|off|sabotage): the last count's box ([0-9]+) GS pixels, the volumes' vertices' ([0-9]+)")

set(compared 0)
set(differed 0)
set(boxed 0)
set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  foreach(s IN LISTS settings)
    set(skipped FALSE)
    foreach(arm 0 1)
      if(skipped)
        break()
      endif()
      set(word 0)
      if(arm EQUAL 1)
        set(word ${onWord})
      endif()
      set(dir "${OUT}/${MODE}-${index}-${s}-${arm}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${common} ${env_${s}}
                              ICO_RD_SHADOW_CLIP=${word}
                              "${TOOL}" "${dump}" - --pass-dump "${dir}" --stats ${args_${s}}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      if(NOT rc EQUAL 0 AND arm EQUAL 0 AND "${err}" MATCHES "cannot show")
        message(STATUS "${dump} ${s}: skipped (the setting cannot show it)")
        set(skipped TRUE)
        continue()
      endif()
      if(NOT rc EQUAL 0)
        message(SEND_ERROR "${dump} ${s} clip ${word}: exit ${rc}:\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        continue()
      endif()
      set(out_${arm} "${out}")
      string(REPLACE ";" "," flat "${out}")
      if(NOT flat MATCHES "${drawsRe}" OR NOT flat MATCHES "${clipRe}")
        message(SEND_ERROR "${dump} ${s} clip ${word}: no draws or shadow clip line:\n${out}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        continue()
      endif()
      string(REGEX MATCH "${drawsRe}" m "${flat}")
      set(draws_${arm} "${CMAKE_MATCH_1}")
      set(passes_${arm} "${CMAKE_MATCH_2}")
      string(REGEX MATCH "${clipRe}" m "${flat}")
      set(cword_${arm} "${CMAKE_MATCH_1}")
      set(box_${arm} "${CMAKE_MATCH_2}")
      set(vtx_${arm} "${CMAKE_MATCH_3}")
      message(STATUS "${dump} ${s} clip ${word}: ${passes_${arm}} passes, ${draws_${arm}} draws; "
                     "shadow clip ${cword_${arm}}: the count's box ${box_${arm}} GS pixels, "
                     "the vertices' ${vtx_${arm}}")
    endforeach()
    if(skipped)
      continue()
    endif()
    set(want on)
    if("${MODE}" STREQUAL "sabotage")
      set(want sabotage)
    endif()
    if(NOT cword_0 STREQUAL "off" OR NOT cword_1 STREQUAL "${want}")
      message(SEND_ERROR "${dump} ${s}: =0 says ${cword_0}, the other arm ${cword_1}: off, then "
                         "${want}, expected")
      math(EXPR failures "${failures} + 1")
    endif()
    if(box_1 GREATER vtx_1)
      message(SEND_ERROR "${dump} ${s}: the clipped count's box ${box_1} GS pixels is larger than "
                         "the vertices' ${vtx_1}")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT novolume_${dump})
      if(box_1 EQUAL 0 AND NOT "${MODE}" STREQUAL "sabotage")
        message(SEND_ERROR "${dump} ${s}: a fixture with volumes boxed no count (0 GS pixels)")
        math(EXPR failures "${failures} + 1")
      endif()
      math(EXPR boxed "${boxed} + 1")
      rd_fixture_require(${name_${dump}} "${out_1}" shadow_volume_draws shadow_box_counts)
    endif()
    if(NOT "${MODE}" STREQUAL "sabotage" AND
       (NOT draws_0 EQUAL draws_1 OR NOT passes_0 EQUAL passes_1))
      message(SEND_ERROR "${dump} ${s}: ${draws_1} draws, ${passes_1} passes clipped; "
                         "${draws_0} and ${passes_0} from the vertices")
      math(EXPR failures "${failures} + 1")
    endif()
    set(dirOff "${OUT}/${MODE}-${index}-${s}-0")
    set(dirOn "${OUT}/${MODE}-${index}-${s}-1")
    file(GLOB pngs RELATIVE "${dirOff}" "${dirOff}/*.png")
    file(GLOB pngsOn RELATIVE "${dirOn}" "${dirOn}/*.png")
    list(LENGTH pngs npng)
    list(LENGTH pngsOn npngOn)
    if(npng EQUAL 0 OR NOT npng EQUAL npngOn)
      message(SEND_ERROR "${dump} ${s}: ${npng} targets written from the vertices, ${npngOn} "
                         "clipped")
      math(EXPR failures "${failures} + 1")
    endif()
    set(diff 0)
    foreach(png IN LISTS pngs)
      math(EXPR compared "${compared} + 1")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${dirOff}/${png}"
                              "${dirOn}/${png}" RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        math(EXPR diff "${diff} + 1")
        if(NOT "${MODE}" STREQUAL "sabotage")
          message(SEND_ERROR "${dump} ${s}: ${png} differs clipped: it must be the same bytes")
          math(EXPR failures "${failures} + 1")
        endif()
      endif()
    endforeach()
    if("${MODE}" STREQUAL "sabotage" AND NOT novolume_${dump})
      if(diff EQUAL 0)
        message(SEND_ERROR "${dump} ${s}: the sabotage's box cut at the middle changed no "
                           "target: the comparison cannot see a wrong box")
        math(EXPR failures "${failures} + 1")
      else()
        math(EXPR differed "${differed} + 1")
      endif()
      if(NOT box_1 LESS vtx_1)
        message(SEND_ERROR "${dump} ${s}: the sabotage's box ${box_1} is not smaller than the "
                           "vertices' ${vtx_1}")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
  endforeach()
endforeach()
if(boxed EQUAL 0)
  message(SEND_ERROR "rd_shadow_clip_ab: no fixture with volumes ran over ${ndumps} fixtures")
  math(EXPR failures "${failures} + 1")
endif()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_shadow_clip_ab (${MODE}): ${failures} failures over ${ndumps} fixtures")
endif()
if(compared EQUAL 0)
  message(FATAL_ERROR "rd_shadow_clip_ab (${MODE}): no target compared over ${ndumps} fixtures")
endif()
message(STATUS "rd_shadow_clip_ab (${MODE}): ${compared} targets compared over ${ndumps} "
               "fixtures; ${differed} changed by the sabotage")
