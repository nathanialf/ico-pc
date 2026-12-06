# rd_cost_split_ab, rd_cost_split_glow_ab and rd_cost_split_lamps_ab: the rc bench's rows that split list 3, list 0 and
# the glow, and the baseline's traffic by piece (port/render/rd_cost_split.h;
# docs/port/ANDROID_DIAGNOSTICS_BENCH.md "The cost split's rows") on the fixtures of -DLIST
# (port/render/test/fixtures/lists/cost_split.txt: list 3's and list 0's rows;
# cost_split_glow.txt: the glow's; cost_split_lamps.txt: a lamps frame's; three tests for the
# time budget) at the Pixel 4 XL's setting without the local read (ICO_VK_FAKE_LIMITS=moltenvk
# ICO_VK_FAKE_NO_DST=1; Enhanced 3040x1440 Full height), rd_replay_tool DUMP OUT.png --bench 1
# --bench-candidates DIR.  Each run must
#   exit 0 and say "bench: done; every variant ran: N of N" (bench_variants: the path ran),
#   offer a row of each family its list line names (list3, list0, glow: rows whose names begin
#   "list 3: ", "list 0: ", "the glow: "),
#   for each row that leaves commands out ("not drawn", but the glow blur's two passes) show
#   them removed ("removed N", N above 0: the knock-out or the row's NOPs took commands),
#   for each row of a mode hold its "cost split: NAME" line (the mode changed something: the
#   path ran): the textures' rows, list 0's extra break, its alpha test off, its failing pass
#   not drawn and its blending off (list 0's state commands changed), the DATE snapshots held, list
#   3's count's pass, levels' passes and volumes' stencil draws left out at their sites; the glow
#   blur's two passes where the run drew the blur as two passes ("glow blur: the glow's");
#   list 3's row "the DATE snapshot's pass not drawn" (a setting row: it removes no command)
#   count the snapshots it left out in every timed replay ("replaced N ... in K of K"),
#   list 0's break's attachment rows ("SCENE's pass broken at its middle, ...") count the ops they
#   made DONT_CARE in every timed replay ("replaced N ... in K of K"),
#   list 3's extra break said when taken (not required: it takes the first draw on SCENE in
#   SCENE's open pass after the composites, which a frame may not have),
#   on a fixture with the word glowpin (a LAMPS frame) say that a glow row kept the frame's light
#   plan ("the rc bench's glow row keeps frame": the lamps' meshes not drawn would have made it
#   DARK) and offer "the glow: none of it drawn (priced)", and its row "the glow: its draws into
#   WORK3 from WORK0 not drawn (priced)" draw no more passes than the baseline,
#   with the word dateheld offer and take the DATE snapshots' row, with nodateheld not offer it
#   and say why ("the DATE snapshots' copies row not offered": its base replay copied no
#   snapshot, rd_cost_split.c),
#   print the baseline's traffic by piece once ("bench: frame 1 | traffic a picture by piece",
#   with its " all: loaded " total),
#   and give the picture after the bench the bytes of the one before it (or say that the frame's
#   picture differs from one baseline replay to the next).
# No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<the list> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
rd_fixture_list("${LIST}" names)
# the rows a fixture's words ask for alone (ICO_RD_BENCH_ROWS, the remote's bench-run ROWS,
# built per fixture below): list3 list 3's, list0 list 0's, glow the glow's, by their names'
# starts; glowpin without glow the whole glow's row and the eye blur's (WORK3) rows; nodateheld
# the DATE snapshots' row's name (not offered: the line saying why must be there); the baseline
# always run (its traffic line).  Every other row of the bench is held by its own test, and
# timing them here cost the most (the time budget: 120 s a test on lavapipe)
set(envs ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1)
set(args --enhanced --resolution 3040x1440 --full-height --present 3040x1440)
set(failures 0)
set(first TRUE)
set(i 0)
foreach(name IN LISTS names)
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  rd_fixture_list_props(${name})
  set(rows "")
  foreach(w list3 list0 glow glowpin nodateheld)
    rd_fixture_list_word(${name} ${w} has_${w})
  endforeach()
  if(has_list3)
    list(APPEND rows "list_3:")
  endif()
  if(has_list0)
    list(APPEND rows "list_0:")
  endif()
  if(has_glow)
    list(APPEND rows "the_glow:")
  elseif(has_glowpin)
    list(APPEND rows "the_glow:_none" "the_glow:_its_draws_into_work3")
  endif()
  if(has_nodateheld AND NOT has_list3)
    list(APPEND rows "list_3:_the_date_snapshots'")
  endif()
  string(REPLACE ";" "+" rows "${rows}")
  set(pics "${OUT}/pics${i}")
  file(MAKE_DIRECTORY "${pics}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${envs} "ICO_RD_BENCH_ROWS=${rows}"
                          "${TOOL}" "${dump}" "${OUT}/d${i}.png" ${args} --bench 1
                          --bench-candidates "${pics}"
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(first AND rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    return()
  endif()
  set(first FALSE)
  file(WRITE "${OUT}/d${i}.txt" "${out}\n--- stderr ---\n${err}")
  if(NOT rc EQUAL 0)
    # with the renderer's shadow lines from stderr (rd_aura_cost_ab.cmake says why)
    string(REPLACE ";" "," errFlat "${err}")
    string(REGEX MATCHALL "rd: shadow (count|levels)[^\n]*" shadowSaid "${errFlat}")
    string(REPLACE ";" "\n" shadowSaid "${shadowSaid}")
    message(FATAL_ERROR "${name}: the bench's run exited ${rc} (${OUT}/d${i}.txt):\n${out}\n"
                        "--- its shadow lines (stderr) ---\n${shadowSaid}")
  endif()
  # semicolons in the output would split a CMake list: the text flattened first
  string(REPLACE ";" "," flat "${out}")
  string(REPLACE ";" "," flatErr "${err}")
  if(NOT flat MATCHES "bench: done, every variant ran: ([0-9]+) of ([0-9]+)")
    message(FATAL_ERROR "${name}: no \"every variant ran\" line (${OUT}/d${i}.txt)")
  endif()
  if(NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_2)
    message(FATAL_ERROR "${name}: ${CMAKE_MATCH_1} of ${CMAKE_MATCH_2} variants ran")
  endif()
  rd_fixture_require(${name} "${flat}" bench_variants)
  if(NOT flat MATCHES "bench: the picture after the bench: the same bytes as before it" AND
     NOT flat MATCHES "bench: the frame's picture differs from one baseline replay to the next")
    message(SEND_ERROR "${name}: the picture after the bench is not the one before it "
                       "(${OUT}/d${i}.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  # the traffic by piece, once
  string(FIND "${flat}" "bench: frame 1 | traffic a picture by piece" atTraffic)
  string(FIND "${flat}" " all: loaded " atAll)
  if(atTraffic LESS 0 OR atAll LESS atTraffic)
    message(SEND_ERROR "${name}: no traffic line with its total (${OUT}/d${i}.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  # the rows: each its timed line "bench: frame 1 | NAME | P passes, ..." (a name holds no "|";
  # the same name's verdict line, "| candidate: ...", is not a row's line and holds no counts)
  string(REGEX MATCHALL
               "bench: frame 1 \\| (list [03]: |the glow: )[^|\n]*\\| [0-9]+ passes, [^\n]*" lines
               "${flat}")
  set(fam3 0)
  set(fam0 0)
  set(famGlow 0)
  set(blurDrawn FALSE)
  string(FIND "${flatErr}" "glow blur: the glow's " atBlur)
  if(atBlur GREATER_EQUAL 0)
    set(blurDrawn TRUE)
  endif()
  foreach(line IN LISTS lines)
    string(REGEX REPLACE "^bench: frame 1 \\| ([^|\n]*) \\| .*$" "\\1" row "${line}")
    if(row MATCHES "^list 3: ")
      math(EXPR fam3 "${fam3} + 1")
    elseif(row MATCHES "^list 0: ")
      math(EXPR fam0 "${fam0} + 1")
    else()
      math(EXPR famGlow "${famGlow} + 1")
    endif()
    set(mode "")
    if(row MATCHES "blur's (across|down) pass")
      if(blurDrawn)
        set(mode required)
      else()
        set(mode said)
      endif()
    elseif(row MATCHES "^list 3: SCENE's pass ended")
      set(mode said)
    elseif(row MATCHES "^list 0: the Hi-Z test ")
      # the Hi-Z rows (rd_vis.h rd__vis_bench_row) begin "list 0: " but are no cost split row:
      # exact rows that replace draws, held by their own tests (none to replace on a frame the
      # culler leaves whole)
      set(mode skip)
    elseif(row MATCHES "^list 0: SCENE's pass broken at its middle")
      # the break's attachment rows: the ops they made DONT_CARE are their replaced count, in
      # every timed replay (rd__cost_split_break_ops)
      set(mode ops)
    elseif(row MATCHES "^list 3: the DATE snapshot's pass not drawn")
      # a setting row, no command removed: the snapshots it left out are its replaced count
      set(mode replaced)
    elseif(row MATCHES "^list 0: textures " OR row MATCHES "^list 0: SCENE's pass ended" OR
           row MATCHES "DATE snapshots" OR row MATCHES "^list 0: its alpha test( off|'s failing)" OR
           row MATCHES "^list 0: its blending off" OR
           row MATCHES "^list 3: the shadow (count's pass|levels' passes|volumes' stencil)")
      set(mode required)
    endif()
    if(mode STREQUAL "replaced")
      if(NOT line MATCHES "\\| replaced [1-9][0-9]* draws by its own body in ([0-9]+) of ([0-9]+) " OR
         NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_2)
        message(SEND_ERROR "${name}: \"${row}\" did not leave a snapshot out in every timed "
                           "replay (${OUT}/d${i}.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(mode STREQUAL "skip")
    elseif(mode STREQUAL "ops")
      if(NOT line MATCHES "\\| replaced [1-9][0-9]* draws by its own body in ([0-9]+) of ([0-9]+) " OR
         NOT CMAKE_MATCH_1 EQUAL CMAKE_MATCH_2)
        message(SEND_ERROR "${name}: \"${row}\" made no attachment op DONT_CARE in every timed "
                           "replay (${OUT}/d${i}.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    elseif(mode STREQUAL "")
      # a row that leaves commands out: some removed
      if(NOT line MATCHES "\\| removed [1-9][0-9]* \\|")
        message(SEND_ERROR "${name}: \"${row}\" removed nothing (${OUT}/d${i}.txt)")
        math(EXPR failures "${failures} + 1")
      endif()
    else()
      string(FIND "${flatErr}" "cost split: ${row}" atSaid)
      if(atSaid LESS 0 AND mode STREQUAL "required")
        message(SEND_ERROR "${name}: \"${row}\" changed nothing (no \"cost split: ${row}\" "
                           "line, ${OUT}/d${i}.txt)")
        math(EXPR failures "${failures} + 1")
      elseif(atSaid LESS 0)
        message(STATUS "${name}: \"${row}\" not taken on this frame")
      else()
        message(STATUS "${name}: \"${row}\" taken")
      endif()
    endif()
  endforeach()
  foreach(fam list3 list0 glow)
    rd_fixture_list_word(${name} ${fam} want)
    if(fam STREQUAL "list3")
      set(have ${fam3})
    elseif(fam STREQUAL "list0")
      set(have ${fam0})
    else()
      set(have ${famGlow})
    endif()
    if(want AND have EQUAL 0)
      message(SEND_ERROR "${name}: no row of the family ${fam} offered (${OUT}/d${i}.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
  endforeach()
  # the DATE snapshots' row: offered (and so held to its line above) where the frame copies
  # the snapshot, not offered where its base replay copied none
  set(dateRow "list 3: the DATE snapshots' copies not drawn, the one held read (priced)")
  string(FIND "${flat}" "bench: frame 1 | ${dateRow} | " atDate)
  string(FIND "${flatErr}" "the DATE snapshots' copies row not offered" atNoDate)
  rd_fixture_list_word(${name} dateheld wantDate)
  rd_fixture_list_word(${name} nodateheld wantNoDate)
  if(wantDate AND atDate LESS 0)
    message(SEND_ERROR "${name}: the DATE snapshots' row not offered (${OUT}/d${i}.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  if(wantNoDate AND (atDate GREATER_EQUAL 0 OR atNoDate LESS 0))
    message(SEND_ERROR "${name}: the DATE snapshots' row offered, or no line saying why not "
                       "(${OUT}/d${i}.txt)")
    math(EXPR failures "${failures} + 1")
  endif()
  rd_fixture_list_word(${name} glowpin wantPin)
  if(wantPin)
    string(FIND "${flatErr}" "the rc bench's glow row keeps frame" atPin)
    if(atPin LESS 0)
      message(SEND_ERROR "${name}: no glow row kept the frame's light plan (${OUT}/d${i}.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
    string(FIND "${flat}" "| the glow: none of it drawn (priced) | " atNone)
    if(atNone LESS 0)
      message(SEND_ERROR "${name}: no row of the whole glow (${OUT}/d${i}.txt)")
      math(EXPR failures "${failures} + 1")
    endif()
    # the eye blur's row leaves the eye blur out alone: the glow blur's two passes stay (the
    # chain's end taken at the eye blur's NOP while the row is in force), so no more passes than
    # the baseline's (rc38: 31 against 23, the chain drawn as recorded)
    if(flat MATCHES "bench: frame 1 \\| baseline \\| ([0-9]+) passes")
      set(basePasses ${CMAKE_MATCH_1})
      if(flat MATCHES "bench: frame 1 \\| the glow: its draws into WORK3 from WORK0 not drawn \\(priced\\) \\| ([0-9]+) passes")
        if(CMAKE_MATCH_1 GREATER basePasses)
          message(SEND_ERROR "${name}: the eye blur's row drew ${CMAKE_MATCH_1} passes against the baseline's ${basePasses} (${OUT}/d${i}.txt)")
          math(EXPR failures "${failures} + 1")
        endif()
      endif()
    endif()
  endif()
  message(STATUS "${name}: rows offered and ran: list 3 ${fam3}, list 0 ${fam0}, the glow "
                 "${famGlow}")
  math(EXPR i "${i} + 1")
endforeach()
if(i EQUAL 0)
  message(FATAL_ERROR "rd_cost_split_ab: no fixture in ${LIST}")
endif()
if(failures GREATER 0 OR RDFX_FAILURES GREATER 0)
  message(FATAL_ERROR "rd_cost_split_ab: ${failures} failures, ${RDFX_FAILURES} fixtures' "
                      "declared properties did not hold")
endif()
