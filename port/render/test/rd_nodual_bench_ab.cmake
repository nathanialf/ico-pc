# rd_nodual_bench_ab: the rc bench's rows without dual-source blending (port/render/
# rd_nodual_bench.h; docs/port/RENDER_PERF_2.md "The scene without dual-source blending on the
# bench") on lavapipe, which blends with two outputs, over every fixture of -DLIST
# (port/render/test/fixtures/lists/nodual_bench.txt), at one setting (-DSETTING):
#   local  the PowerVR phone's class with the local read on (ICO_VK_FAKE_LIMITS=moltenvk
#          ICO_VK_FAKE_VENDOR=0x1010: the tile class keeps lavapipe's local read, so the fog,
#          the motion blur and the aura read SCENE in its open pass, "fx local read on"),
#          Enhanced 2364x1080 Full height Full pixel: the two-pass blend with the local read,
#          which no shipped device combines;
#   plain  the same fakes without the destination and local read (ICO_VK_FAKE_NO_DST=1,
#          "fx local read off"), Enhanced 1612x720 Full height.
# Per fixture, four runs of rd_replay_tool:
#   bench  the device as it is (dual-source blending) with ICO_RD_BENCH_NODUAL_ONLY=1 and
#          list 0's lean entries on without their self-test (ICO_RD_VU_LEAN=1: their two-pass
#          role builds made too, so the row without them is offered): DUMP OUT.png --bench 1
#          --bench-candidates DIR, the baseline and the nine rows;
#   dual   the device as it is, DUMP dual.png --stats --repeat 2;
#   fplain ICO_VK_FAKE_NO_DUAL=1 (the device without the feature) with the one-pass blend,
#          the fast pixel build and the alpha drop off: --stats --repeat 2;
#   fall   ICO_VK_FAKE_NO_DUAL=1 with the three on without their checks
#          (ICO_RD_ONEPASS=plain ICO_RD_VU_FASTPS=1 ICO_RD_ALPHA_DROP=1): --stats --repeat 2;
#   targets the device as it is and fplain's again, each with --pass-dump: every target the
#          frame leaves (SCENE's alpha among them, which the presented picture shows only
#          where a later pass reads it: the glow's mask on a lamps frame, the aura) the
#          same bytes in both (the two-pass form stores the dual-source form's alpha).
# Each fixture must
#   - bench: exit 0, "bench: done; every variant ran: N of N" with the list's
#     bench_variants (the path ran), a timed line for each of the nine rows, the rows' log
#     line ("bench rows without dual-source blending: the two-pass blend") and each row's
#     counts line ("bench rows without dual-source blending: <row>: N replays, a replay: "),
#     the narrow row's draws between the one-pass row's and the plain row's, the last three rows'
#     draws (each the all row less one form: the lean entries' two-pass builds, code 36's
#     pairs drawn apart, the screen pairs a lean entry's form matches) the all row's for the
#     first and at least the all row's for the other two, the picture after
#     the bench the one before it (every switch put back) or the frame's baseline not
#     reproducing its own, and, where the baseline reproduces its own picture, "differing 0"
#     on each row's picture check (the same bytes as the dual-source picture);
#   - the switch takes: the plain row's draws and passes less the baseline's equal fplain's
#     less dual's ("stats: N draws, M passes"), and the same for the all row against fall;
#   - fplain's and fall's presented pictures the bytes of dual's (the two-pass form on a
#     device without the feature draws the dual-source picture);
#   - where dual draws VU passes without the attribute planes ("vu no-planes N" above 0 in its
#     stats: the scene at a fractional scale), fplain and fall draw some too: a device without
#     the feature makes vu_np_ps in its two-pass build alone (rd_pixel_plan.c rd__vu_np_made);
#     while the pixel plan read the dual-source build alone it kept the planes there, and
#     fx-mali-frame-local's SCENE was two texels a level apart (docs/port/DIVERGENCES.md VD-19);
#   - each run's profile line at the setting ("fx local read on" or "off"), the fake's
#     "no dualSrcBlend (ICO_VK_FAKE_NO_DUAL)".
# Over the list: some draw drawn twice (the plain row above the baseline), some pair in one
# pass (the one-pass row below the plain row), the fast pixel build's modules made for the
# rows (its "for the rc bench's rows" line in some run: a frame without a VU pass asks none)
# and a lean entry's two-pass role build in the all row's module counts ("_col_ps_nodual" or
# "_alp_ps_nodual"; a frame without a list 0 pair asks none).
# No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
# -DSETTING=local|plain
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
if(SETTING STREQUAL "local")
  set(fakes ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_VENDOR=0x1010 ICO_VK_FAKE_NO_INTERLOCK=1)
  set(args --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
  set(profileWord "fx local read on")
elseif(SETTING STREQUAL "plain")
  set(fakes ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_INTERLOCK=1)
  set(args --enhanced --resolution 1612x720 --full-height --present 1612x720)
  set(profileWord "fx local read off")
else()
  message(FATAL_ERROR "rd_nodual_bench_ab: -DSETTING=local|plain, not '${SETTING}'")
endif()
# the rows (rd_nodual_bench.c kName)
set(rows plain onepass adrop fastps all narrow nolean noapart leanold)
set(row_plain "the scene without dual-source blending: two passes, every alpha pass drawn")
set(row_onepass "the scene without dual-source blending, the one-pass blend on")
set(row_adrop "the scene without dual-source blending, the alpha passes not drawn where proven")
set(row_fastps "the scene without dual-source blending, the fast pixel build on")
set(row_all "the scene without dual-source blending, the one-pass blend, alpha drop and fast build on")
set(row_narrow "the scene without dual-source blending, the one-pass blend on without the screen draws' and the fog's pairs")
set(row_nolean "${row_all}, list 0's two-pass passes by vu_np_ps_nodual (not the lean entries' two-pass role builds)")
set(row_noapart "${row_all}, code 36's cuts and kicks drawn apart in two passes")
set(row_leanold "${row_all}, a screen pair a lean entry's form matches in two passes")
set(env_dual "")
set(env_fplain ICO_VK_FAKE_NO_DUAL=1 ICO_RD_ONEPASS=0 ICO_RD_VU_FASTPS=0 ICO_RD_ALPHA_DROP=0)
set(env_fall ICO_VK_FAKE_NO_DUAL=1 ICO_RD_ONEPASS=plain ICO_RD_VU_FASTPS=1 ICO_RD_ALPHA_DROP=1)
set(statsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(timedRe "\\| ([0-9]+) passes, ([0-9]+) draws, ")
set(failures 0)
set(first TRUE)
set(sumTwice 0)
set(sumOne 0)
set(sumScreen 0)
set(sawFast FALSE)
set(sawRole FALSE)
set(i 0)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${name})
  set(tag "${name}-${SETTING}")
  # the bench
  set(pics "${OUT}/${tag}-pics")
  file(MAKE_DIRECTORY "${pics}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${fakes} ICO_RD_BENCH_NODUAL_ONLY=1
                          ICO_RD_VU_LEAN=1
                          "${TOOL}" "${dump}" "${OUT}/${tag}-bench.png" ${args} --bench 1
                          --bench-candidates "${pics}"
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(first AND rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  set(first FALSE)
  file(WRITE "${OUT}/${tag}-bench.txt" "${out}\n--- stderr ---\n${err}")
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "${tag}: the bench's run exited ${rc} (${OUT}/${tag}-bench.txt)")
  endif()
  string(REPLACE ";" "," flat "${out}\n${err}")
  if(NOT flat MATCHES "bench: done, every variant ran: ([0-9]+) of ([0-9]+)")
    message(FATAL_ERROR "${tag}: no \"every variant ran\" line (${OUT}/${tag}-bench.txt)")
  endif()
  if(NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_2)
    message(FATAL_ERROR "${tag}: ${CMAKE_MATCH_1} of ${CMAKE_MATCH_2} variants ran")
  endif()
  rd_fixture_require(${name} "${flat}" bench_variants)
  string(FIND "${flat}" "for the rc bench's rows without dual-source blending (no mark)" atFast)
  if(atFast GREATER -1)
    set(sawFast TRUE)
  endif()
  foreach(said "${profileWord}" "bench rows without dual-source blending: the two-pass blend")
    string(FIND "${flat}" "${said}" at)
    if(at LESS 0)
      message(SEND_ERROR "${tag}: the bench's run does not say \"${said}\" "
                         "(${OUT}/${tag}-bench.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  if(NOT flat MATCHES "bench: the picture after the bench: the same bytes as before it" AND
     NOT flat MATCHES "bench: the frame's picture differs from one baseline replay to the next")
    message(SEND_ERROR "${tag}: the picture after the bench is not the one before it "
                       "(${OUT}/${tag}-bench.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  string(REPLACE "\n" ";" lines "${flat}")
  set(selfSame FALSE)
  set(d_base "")
  foreach(l IN LISTS lines)
    if(l MATCHES "^bench: frame 1 \\| baseline \\| the baseline against itself: compared ([0-9]+), differing 0")
      set(selfSame TRUE)
    endif()
    string(FIND "${l}" "bench: frame 1 | baseline | " atBase)
    if(atBase EQUAL 0 AND l MATCHES "${timedRe}")
      set(p_base "${CMAKE_MATCH_1}")
      set(d_base "${CMAKE_MATCH_2}")
    endif()
  endforeach()
  if(d_base STREQUAL "")
    message(FATAL_ERROR "${tag}: no timed line for the baseline (${OUT}/${tag}-bench.txt)")
  endif()
  foreach(r IN LISTS rows)
    set(d_${r} "")
    set(pic_${r} "")
    foreach(l IN LISTS lines)
      string(FIND "${l}" "bench: frame 1 | ${row_${r}} | " atRow)
      if(NOT atRow EQUAL 0)
        continue()
      endif()
      if(l MATCHES "${timedRe}")
        set(p_${r} "${CMAKE_MATCH_1}")
        set(d_${r} "${CMAKE_MATCH_2}")
      elseif(l MATCHES "\\| pictures compared ([0-9]+), differing ([0-9]+)")
        set(pic_${r} "${CMAKE_MATCH_2}")
        message(STATUS "${tag}: ${r}: pictures compared ${CMAKE_MATCH_1}, differing ${CMAKE_MATCH_2}")
      endif()
    endforeach()
    if(d_${r} STREQUAL "")
      message(SEND_ERROR "${tag}: no timed line for \"${row_${r}}\" (${OUT}/${tag}-bench.txt)")
      math(EXPR failures "${failures} + 1")
      set(d_${r} 0)
      set(p_${r} 0)
    endif()
    if(pic_${r} STREQUAL "")
      message(SEND_ERROR "${tag}: no picture check for \"${row_${r}}\" (${OUT}/${tag}-bench.txt)")
      math(EXPR failures "${failures} + 1")
    elseif(selfSame AND NOT pic_${r} EQUAL 0)
      message(SEND_ERROR "${tag}: the row \"${row_${r}}\" is not the dual-source picture: "
                         "differing ${pic_${r}} (${pics})")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  if(NOT selfSame)
    message(STATUS "${tag}: the baseline does not reproduce its own picture: the rows' checks "
                   "not held to 0")
  endif()
  message(STATUS "${tag}: bench draws/passes: baseline ${d_base}/${p_base}, plain ${d_plain}/${p_plain}, "
                 "onepass ${d_onepass}/${p_onepass}, adrop ${d_adrop}/${p_adrop}, fastps "
                 "${d_fastps}/${p_fastps}, all ${d_all}/${p_all}, narrow ${d_narrow}/${p_narrow}")
  # each row's counts (rd_nodual_count.h), and the narrow row between the one-pass row and
  # the plain row (the screen draws' and the fog's pairs withheld, nothing else)
  foreach(r IN LISTS rows)
    string(FIND "${flat}" "bench rows without dual-source blending: ${row_${r}}: " atCounts)
    if(atCounts LESS 0)
      message(SEND_ERROR "${tag}: no counts line for \"${row_${r}}\" (${OUT}/${tag}-bench.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  if(d_narrow LESS d_onepass OR d_narrow GREATER d_plain)
    message(SEND_ERROR "${tag}: the narrow row draws ${d_narrow}: not between the one-pass row's "
                       "${d_onepass} and the plain row's ${d_plain}")
    math(EXPR failures "${failures} + 1")
  endif()
  math(EXPR sumScreen "${sumScreen} + ${d_narrow} - ${d_onepass}")
  if(NOT d_nolean EQUAL d_all OR d_noapart LESS d_all OR d_leanold LESS d_all)
    message(SEND_ERROR "${tag}: the all row draws ${d_all}, without the lean two-pass builds "
                       "${d_nolean} (want the same), without code 36's pairs drawn apart "
                       "${d_noapart} and with the screen pairs' old rule ${d_leanold} (want at "
                       "least the all row's)")
    math(EXPR failures "${failures} + 1")
  endif()
  foreach(l IN LISTS lines)
    string(FIND "${l}" "bench rows without dual-source blending: ${row_all}: " atAll)
    if(atAll GREATER -1 AND (l MATCHES "_col_ps_nodual" OR l MATCHES "_alp_ps_nodual"))
      set(sawRole TRUE)
    endif()
  endforeach()
  # the plain tool runs: the device as it is and the device without the feature
  foreach(run dual fplain fall)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${fakes} ${env_${run}}
                            "${TOOL}" "${dump}" "${OUT}/${tag}-${run}.png" ${args} --stats
                            --repeat 2
                    RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE e)
    file(WRITE "${OUT}/${tag}-${run}.txt" "${o}\n--- stderr ---\n${e}")
    if(NOT rc EQUAL 0)
      message(FATAL_ERROR "${tag}: the ${run} run exited ${rc} (${OUT}/${tag}-${run}.txt)")
    endif()
    string(REPLACE ";" "," f "${o}\n${e}")
    if(NOT f MATCHES "${statsRe}")
      message(FATAL_ERROR "${tag}: the ${run} run has no stats line (${OUT}/${tag}-${run}.txt)")
    endif()
    set(sd_${run} "${CMAKE_MATCH_1}")
    set(sp_${run} "${CMAKE_MATCH_2}")
    # the VU passes without the planes (--stats: "pixel diet: ... vu no-planes N"), the last
    # replay's
    set(np_${run} 0)
    string(REGEX MATCHALL "pixel diet: [^\n]*vu no-planes [0-9]+" npAll "${f}")
    foreach(m IN LISTS npAll)
      string(REGEX REPLACE ".*vu no-planes ([0-9]+)$" "\\1" np_${run} "${m}")
    endforeach()
    string(FIND "${f}" "${profileWord}" at)
    if(at LESS 0)
      message(SEND_ERROR "${tag}: the ${run} run does not say \"${profileWord}\"")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT run STREQUAL "dual")
      string(FIND "${f}" "no dualSrcBlend (ICO_VK_FAKE_NO_DUAL)" at)
      if(at LESS 0)
        message(SEND_ERROR "${tag}: the ${run} run's fake did not take (no \"no dualSrcBlend\")")
        math(EXPR failures "${failures} + 1")
      endif()
      execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files "${OUT}/${tag}-dual.png"
                              "${OUT}/${tag}-${run}.png"
                      RESULT_VARIABLE same)
      if(NOT same EQUAL 0)
        message(SEND_ERROR "${tag}: the ${run} run's picture is not the dual-source one "
                           "(${OUT}/${tag}-dual.png, ${OUT}/${tag}-${run}.png)")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
  endforeach()
  message(STATUS "${tag}: tool draws/passes: dual ${sd_dual}/${sp_dual}, fplain "
                 "${sd_fplain}/${sp_fplain}, fall ${sd_fall}/${sp_fall}")
  message(STATUS "${tag}: VU passes without the planes: dual ${np_dual}, fplain ${np_fplain}, "
                 "fall ${np_fall}")
  if(np_dual GREATER 0 AND (np_fplain EQUAL 0 OR np_fall EQUAL 0))
    message(SEND_ERROR "${tag}: dual draws ${np_dual} VU passes without the planes, the device "
                       "without the feature ${np_fplain} (fplain) and ${np_fall} (fall): its "
                       "vu_np_ps build not taken (rd_pixel_plan.c rd__vu_np_made)")
    math(EXPR failures "${failures} + 1")
  endif()
  # every target the frame leaves: the dual-source form's and the two-pass form's bytes
  foreach(run dual fplain)
    set(tdir "${OUT}/${tag}-targets-${run}")
    file(REMOVE_RECURSE "${tdir}")
    file(MAKE_DIRECTORY "${tdir}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${fakes} ${env_${run}}
                            "${TOOL}" "${dump}" - ${args} --pass-dump "${tdir}"
                    RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE e)
    if(NOT rc EQUAL 0)
      message(FATAL_ERROR "${tag}: the ${run} --pass-dump run exited ${rc}:\n${o}\n${e}")
    endif()
  endforeach()
  file(GLOB tpngs RELATIVE "${OUT}/${tag}-targets-dual" "${OUT}/${tag}-targets-dual/*.png")
  file(GLOB tpngs2 RELATIVE "${OUT}/${tag}-targets-fplain" "${OUT}/${tag}-targets-fplain/*.png")
  list(SORT tpngs)
  list(SORT tpngs2)
  list(LENGTH tpngs ntp)
  if(ntp EQUAL 0 OR NOT "${tpngs}" STREQUAL "${tpngs2}")
    message(SEND_ERROR "${tag}: the targets written differ or none: ${tpngs} against ${tpngs2}")
    math(EXPR failures "${failures} + 1")
  endif()
  set(tdiffer "")
  foreach(png IN LISTS tpngs)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files
                            "${OUT}/${tag}-targets-dual/${png}" "${OUT}/${tag}-targets-fplain/${png}"
                    RESULT_VARIABLE same)
    if(NOT same EQUAL 0)
      list(APPEND tdiffer "${png}")
    endif()
  endforeach()
  if(tdiffer)
    message(SEND_ERROR "${tag}: targets not the dual-source form's bytes under the two-pass "
                       "blend: ${tdiffer} (${OUT}/${tag}-targets-dual, ${OUT}/${tag}-targets-fplain)")
    math(EXPR failures "${failures} + 1")
  endif()
  message(STATUS "${tag}: ${ntp} targets compared, dual against the two-pass blend")
  # the switch takes: the rows' change from the baseline is the fake device's from dual
  foreach(pair "plain@fplain" "all@fall")
    string(REPLACE "@" ";" pr "${pair}")
    list(GET pr 0 r)
    list(GET pr 1 run)
    math(EXPR benchD "${d_${r}} - ${d_base}")
    math(EXPR benchP "${p_${r}} - ${p_base}")
    math(EXPR fakeD "${sd_${run}} - ${sd_dual}")
    math(EXPR fakeP "${sp_${run}} - ${sp_dual}")
    if(NOT benchD EQUAL fakeD OR NOT benchP EQUAL fakeP)
      message(SEND_ERROR "${tag}: the ${r} row changes the draws by ${benchD} and the passes by "
                         "${benchP} against the baseline, the device without the feature (${run}) "
                         "by ${fakeD} and ${fakeP} against dual")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  math(EXPR sumTwice "${sumTwice} + ${d_plain} - ${d_base}")
  math(EXPR sumOne "${sumOne} + ${d_plain} - ${d_onepass}")
  math(EXPR i "${i} + 1")
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_nodual_bench_ab: no fixture in ${LIST}")
endif()
message(STATUS "rd_nodual_bench_ab ${SETTING}: over the list the plain row draws ${sumTwice} more "
               "than the baseline, the one-pass row ${sumOne} fewer than the plain row, the "
               "narrow row ${sumScreen} more than the one-pass row")
if(NOT sumTwice GREATER 0)
  message(SEND_ERROR "rd_nodual_bench_ab ${SETTING}: no draw drawn twice by the plain row over "
                     "the list (the two-pass blend did not take)")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT sumOne GREATER 0)
  message(SEND_ERROR "rd_nodual_bench_ab ${SETTING}: no pair in one pass under the one-pass row "
                     "over the list")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT sawFast)
  message(SEND_ERROR "rd_nodual_bench_ab ${SETTING}: the fast pixel build's modules were never "
                     "made for the rows (no \"for the rc bench's rows\" line over the list)")
  math(EXPR failures "${failures} + 1")
endif()
if(NOT sawRole)
  message(SEND_ERROR "rd_nodual_bench_ab ${SETTING}: no lean entry's two-pass role build in the "
                     "all row's module counts over the list")
  math(EXPR failures "${failures} + 1")
endif()
if(failures GREATER 0 OR RDFX_FAILURES GREATER 0)
  message(FATAL_ERROR "rd_nodual_bench_ab ${SETTING}: ${failures} failures, ${RDFX_FAILURES} "
                      "fixtures' declared properties did not hold")
endif()
