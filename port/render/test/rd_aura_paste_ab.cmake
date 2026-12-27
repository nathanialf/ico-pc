# rd_aura_paste_ab: the aura's paste as the alpha alone over the rows that read
# only proven alpha 0 rows of FEED128 (port/render/rd_aura_paste.c), the split
# off (ICO_RD_AURA_PASTE=0) against on (=1).  For every fixture the list names
# (port/render/test/fixtures/lists/aura_paste.txt: fixture names of the
# repository, docs/port/TESTING_FIXTURES.md; a listed fixture that is absent or
# does not expand to its pinned SHA-256 FAILS; after the name the line's own
# properties, rd_fixture_list_props.cmake), rd_replay_tool's --pass-dump with
# --stats and ICO_RD_VU_PREPASS=0 at the PowerVR phone's Resolution Auto and
# Enhanced 2x 4:3 (both ICO_VK_FAKE_LIMITS=moltenvk: the local read), a
# desktop 16:9 window (lavapipe's own profile: no local read, the UINT views,
# so the split by the band's snapshot, RdProfile.auraBand), Original 1x at 4:3
# there, and issue 179's Mali-G52 at 1x into 1612x720 (TESTING.md's mali
# profile: the band's snapshot too): every PNG byte for byte, the
# same passes and attachment bytes (the split draws in the paste's own pass;
# by the band's snapshot the copy of the band's rows may add copied bytes and
# SCENE's colour one load, the one the whole paste's swap skips, never more
# loads or any stores), the off run splitting nothing, every split at the
# phone's setting with at most 32 band rows, at least one split over the
# list, and at each setting without the local read at least one split by the
# band's snapshot, each shading at most a quarter of SCENE's rows (the counter: the rows the
# paste shades, before and after).  The path ran
# (rd_fixture_require on the on run at the phone's setting): each fixture's
# declared aura_paste_split, the pastes split (the count of the frame's
# aura pastes whose FEED128 rows the chain proves alpha 0: the chain is the
# frame's commands, which the fixture keeps); a fixture the phone's setting
# did not replay FAILS.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the
# fixtures folder> -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<a
# fixture list> -DOUT=<a folder the test may write>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
cmake_policy(SET CMP0057 NEW) # if(... IN_LIST ...) in a -P script
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
set(failures 0)
set(dumps "")
rd_fixture_list("${LIST}" names)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" d)
  rd_fixture_list_props(${name})
  list(APPEND dumps "${d}")
  set(name_${d} "${name}")
  set(checked_${name} FALSE)
endforeach()
list(LENGTH dumps ndumps)

set(common ICO_RD_VU_PREPASS=0)
set(args_phone --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
set(env_phone ICO_VK_FAKE_LIMITS=moltenvk)
set(args_enh43 --enhanced --resolution 2x --aspect 1.3333 --present 1280x960)
set(env_enh43 ICO_VK_FAKE_LIMITS=moltenvk)
set(args_desk --enhanced --resolution 1920x1080 --full-height --full-pixel --present 1920x1080)
set(env_desk "")
set(args_mali --resolution 1x --present 1612x720)
set(env_mali ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_API=1.1
             ICO_VK_FAKE_NO_DUAL=1 ICO_VK_FAKE_NO_VERTEX_STORES=1 ICO_VK_FAKE_NO_DST=1
             ICO_VK_FAKE_NO_DYNAMIC=1 ICO_RD_UINT_VIEW=0)
# lavapipe under the vendor fake keeps the desktop profile class (the device table's
# TILE_COLUMNS reads the real vendor): ICO_RD_UINT_VIEW=0 gives it the Mali's lack of
# UINT views (a Mali-G52 has it from its class, rd_profile.c)
set(args_desk1x --resolution 1x --present 1280x960)
set(env_desk1x "")
set(settings phone enh43 desk desk1x mali)
set(snapSettings desk desk1x mali) # no local read: the band's snapshot

set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(apRe "stats: aura paste (on|off): ([0-9]+) split \\(([0-9]+) rows as the alpha alone, ([0-9]+) band rows\\), ([0-9]+) drawn whole")
set(trafficRe "stats: traffic: colour ([0-9.]+) MB loaded ([0-9.]+) MB stored, depth and stencil ([0-9.]+)/([0-9.]+) MB loaded/stored, [0-9.]+ MB cleared, ([0-9.]+) MB copied")

set(compared 0)
set(splitTotal 0)
foreach(s IN LISTS snapSettings)
  set(splitSnap_${s} 0)
endforeach()
set(index 0)
foreach(dump IN LISTS dumps)
  math(EXPR index "${index} + 1")
  foreach(s IN LISTS settings)
    set(skipped FALSE)
    foreach(ap 0 1)
      if(skipped)
        break()
      endif()
      set(dir "${OUT}/${index}-${s}-${ap}")
      file(REMOVE_RECURSE "${dir}")
      file(MAKE_DIRECTORY "${dir}")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${common} ${env_${s}} ICO_RD_AURA_PASTE=${ap}
                              "${TOOL}" "${dump}" "${dir}-out.png" --pass-dump "${dir}" --stats ${args_${s}}
                      RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
      if(rc EQUAL 77)
        message(STATUS "SKIP: no device: ${err}")
        return()
      endif()
      if(NOT rc EQUAL 0 AND ap EQUAL 0 AND "${err}" MATCHES "cannot show")
        message(STATUS "${dump} ${s}: skipped (drawn narrower than the setting's aspect)")
        set(skipped TRUE)
        continue()
      endif()
      if(NOT rc EQUAL 0)
        message(SEND_ERROR "${dump} ${s} aura paste ${ap}: exit ${rc}:\n${err}")
        math(EXPR failures "${failures} + 1")
        set(skipped TRUE)
        continue()
      endif()
      string(REPLACE ";" "," flat "${out}")
      set(out_${ap} "${out}")
      string(REPLACE ";" "," err_${ap} "${err}")
      set(ok TRUE)
      foreach(re drawsRe apRe trafficRe)
        if(NOT flat MATCHES "${${re}}")
          message(SEND_ERROR "${dump} ${s} aura paste ${ap}: no ${re} line:\n${out}")
          math(EXPR failures "${failures} + 1")
          set(ok FALSE)
        endif()
      endforeach()
      if(NOT ok)
        set(skipped TRUE)
        continue()
      endif()
      string(REGEX MATCH "${drawsRe}" m "${flat}")
      set(passes_${ap} "${CMAKE_MATCH_2}")
      string(REGEX MATCH "${apRe}" m "${flat}")
      set(word_${ap} "${CMAKE_MATCH_1}")
      set(split_${ap} "${CMAKE_MATCH_2}")
      set(rows_${ap} "${CMAKE_MATCH_3}")
      set(band_${ap} "${CMAKE_MATCH_4}")
      set(whole_${ap} "${CMAKE_MATCH_5}")
      string(REGEX MATCH "${trafficRe}" m "${flat}")
      set(traffic_${ap} "${CMAKE_MATCH_1}/${CMAKE_MATCH_2} ${CMAKE_MATCH_3}/${CMAKE_MATCH_4} ${CMAKE_MATCH_5}")
      set(moved_${ap} "${CMAKE_MATCH_1}/${CMAKE_MATCH_2} ${CMAKE_MATCH_3}/${CMAKE_MATCH_4}")
      set(copied_${ap} "${CMAKE_MATCH_5}")
      set(loaded_${ap} "${CMAKE_MATCH_1}")
      set(rest_${ap} "${CMAKE_MATCH_2} ${CMAKE_MATCH_3}/${CMAKE_MATCH_4}")
      message(STATUS "${dump} ${s} aura paste ${ap}: ${passes_${ap}} passes; ${split_${ap}} split "
                     "(${rows_${ap}} rows as the alpha alone, ${band_${ap}} band rows), "
                     "${whole_${ap}} whole; traffic ${traffic_${ap}}")
    endforeach()
    if(skipped)
      continue()
    endif()
    if(NOT word_0 STREQUAL "off" OR NOT split_0 EQUAL 0 OR NOT word_1 STREQUAL "on")
      message(SEND_ERROR "${dump} ${s}: the split says ${word_0} (${split_0}) off and ${word_1} on")
      math(EXPR failures "${failures} + 1")
    endif()
    # the split draws in the paste's own pass: the same passes and bytes moved
    # (without the local read the band's copy stands for the swap: the copies
    # may grow; the stores and the depth's traffic may not, and SCENE's colour
    # loads only by the one load the swap's pass skips: the whole paste's
    # swap leaves the pass begun after it unloaded, rd_replay.c s_swapFresh,
    # ICO_RD_SWAP_LOAD, while the band's pass keeps SCENE's rows outside the
    # band and so loads them)
    if(s IN_LIST snapSettings)
      set(cmp_0 "${rest_0}")
      set(cmp_1 "${rest_1}")
      if(copied_1 LESS copied_0)
        message(SEND_ERROR "${dump} ${s}: ${copied_1} MB copied with the split, ${copied_0} without")
        math(EXPR failures "${failures} + 1")
      endif()
      # SCENE's colour in hundredths of a MB (the traffic line's MiB, 2
      # places), its size from the off run's SCENE.png (the PNG header's
      # width and height)
      file(READ "${OUT}/${index}-${s}-0/SCENE.png" wh OFFSET 16 LIMIT 8 HEX)
      string(SUBSTRING "${wh}" 0 8 sw)
      string(SUBSTRING "${wh}" 8 8 sh)
      math(EXPR sceneC "(0x${sw} * 0x${sh} * 4 * 100 + 524288) / 1048576")
      string(REPLACE "." "" l0 "${loaded_0}")
      string(REPLACE "." "" l1 "${loaded_1}")
      math(EXPR dl "${l1} - ${l0}")
      math(EXPR dlOff "${dl} - ${sceneC}")
      message(STATUS "${dump} ${s}: SCENE's colour loaded ${loaded_1} MB with the split, "
                     "${loaded_0} without (one SCENE load ${sceneC} hundredths)")
      if(NOT dl EQUAL 0 AND (dlOff GREATER 1 OR dlOff LESS -1))
        message(SEND_ERROR "${dump} ${s}: ${loaded_1} MB of colour loaded with the split, "
                           "${loaded_0} without: neither the same nor one SCENE load more")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      set(cmp_0 "${traffic_0}")
      set(cmp_1 "${traffic_1}")
    endif()
    if(NOT passes_1 EQUAL passes_0 OR NOT cmp_1 STREQUAL cmp_0)
      message(SEND_ERROR "${dump} ${s}: ${passes_1} passes, traffic ${traffic_1} with the split; "
                         "${passes_0} and ${traffic_0} without")
      math(EXPR failures "${failures} + 1")
    endif()
    if(s STREQUAL "phone")
      # the path ran: the pastes this fixture declares split at the phone's setting
      set(name "${name_${dump}}")
      rd_fixture_require(${name} "${out_1}" aura_paste_split)
      set(checked_${name} TRUE)
      if(split_1 GREATER 0 AND band_1 GREATER 32)
        message(SEND_ERROR "${dump} ${s}: ${split_1} split with ${band_1} band rows; the band "
                           "within 32 rows (2 FEED128 rows of B-spline reach at 9.6 SCENE rows "
                           "each, and the margins)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
    if(s IN_LIST snapSettings AND split_1 GREATER 0)
      # the counter: the paste shaded every row of SCENE before, the band's
      # rows alone now, at most a quarter of them
      math(EXPR shaded "${rows_1} + ${band_1}")
      math(EXPR band4 "${band_1} * 4")
      message(STATUS "${dump} ${s}: the paste shades ${band_1} of ${shaded} rows of SCENE with "
                     "the split (${shaded} without); copied ${copied_0} to ${copied_1} MB")
      if(band4 GREATER shaded)
        message(SEND_ERROR "${dump} ${s}: ${band_1} band rows of ${shaded}: more than a quarter")
        math(EXPR failures "${failures} + 1")
      endif()
      if(NOT err_1 MATCHES "aura paste: no local read here: the band's")
        message(SEND_ERROR "${dump} ${s}: split without the band's snapshot line (the local read "
                           "taken where the profile has none?)")
        math(EXPR failures "${failures} + 1")
      endif()
      math(EXPR splitSnap_${s} "${splitSnap_${s}} + ${split_1}")
    endif()
    math(EXPR splitTotal "${splitTotal} + ${split_1}")
    set(dirOff "${OUT}/${index}-${s}-0")
    set(dirOn "${OUT}/${index}-${s}-1")
    file(GLOB pngs RELATIVE "${dirOff}" "${dirOff}/*.png")
    file(GLOB pngsOn RELATIVE "${dirOn}" "${dirOn}/*.png")
    list(LENGTH pngs npng)
    list(LENGTH pngsOn npngOn)
    if(npng EQUAL 0 OR NOT npng EQUAL npngOn)
      message(SEND_ERROR "${dump} ${s}: ${npng} targets written with the split off, ${npngOn} on")
      math(EXPR failures "${failures} + 1")
    endif()
    foreach(png IN LISTS pngs)
      math(EXPR compared "${compared} + 1")
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${dirOff}/${png}"
                              "${dirOn}/${png}" RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${dump} ${s}: ${png} differs with the split on: it must be the same "
                           "bytes")
        math(EXPR failures "${failures} + 1")
      endif()
    endforeach()
  endforeach()
endforeach()
foreach(name IN LISTS names)
  if(NOT checked_${name})
    message(SEND_ERROR "${name}: not replayed at the phone's setting: its split not checked")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_aura_paste_ab: ${failures} failures over ${ndumps} fixtures")
endif()
foreach(s IN LISTS snapSettings)
  if(splitSnap_${s} EQUAL 0)
    message(SEND_ERROR "rd_aura_paste_ab: no paste split by the band's snapshot at the setting ${s}")
    set(splitTotal 0)
  endif()
endforeach()
if(compared EQUAL 0 OR splitTotal EQUAL 0)
  message(FATAL_ERROR "rd_aura_paste_ab: ${compared} targets compared, ${splitTotal} pastes split "
                      "over ${ndumps} fixtures: one at least of each setting expected")
endif()
message(STATUS "rd_aura_paste_ab: ${compared} targets the same bytes over ${ndumps} fixtures; "
               "${splitTotal} pastes split")
