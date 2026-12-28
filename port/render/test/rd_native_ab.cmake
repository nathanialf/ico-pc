# rd_native_ab: the native draw (port/render/rd_native.h: a prelit mesh
# command's draws from the mesh's own stream and list through
# vu_native_prelit_vs and the pixel shaders' no-planes builds,
# ICO_RD_NATIVE_DRAW=1) against the reference path's draw of the same frame
# (ICO_RD_NATIVE_DRAW=count: every draw as it is, the same draws counted),
# every target held to the native draw's "looks the same" gate
# (rd_native.h RD_NATIVE_GATE_*, read from the header: tools/png_dirs_diff.py
# --gate), over issue 179's Mali-G52 frames and the plain path's other
# fixtures (lists/native_draw.txt) under the Arm fakes, the record by compute
# dispatches, the volumes' stencil-only entry, at 21:9 (or the aspect a line
# names after the fixture; one at 4:3 under the Original preset at 1x, where
# no state is extended).  For each fixture, rd_replay_tool --pass-dump
# --present 960x720 (PRESENT.png, a shown target) --stats twice:
#   - both runs exit 0; the =1 run's line "native draw: on: N draws ..."
#     shows the fixture's declared native_draws (the path ran);
#   - every target within the gate: per image the pixels that differ, the
#     largest channel difference, the wide pixels (beyond the gate's levels)
#     and whether any 2 x 2 block of them is wide;
#   - printed for both paths: the GPU draws and passes (the stats line); the
#     draws, triangles submitted, index values and vertex invocations at most
#     of the draws the native path takes, the varying bytes a vertex; for the
#     native run its uniform bytes a picture, the shared lists made for it,
#     the vertex shader's SPIR-V words against the reference's, the draws it
#     kept on the reference path by why, and the render thread's time in its
#     decisions a replay.
# The reference side (=count) builds the shared lists the native path would
# take (codes 32 and 36, the lit meshes) where they save nothing; the record
# path keeps its own list for those (rd__vu_share_draw's RD_VU_SHARE_CLIP),
# so its picture is the shipped off path's (review L9).
# When a fixture fails the gate, the first native draw that makes it fail is
# found by bisection over ICO_RD_NATIVE_DRAW_MAX (the first N such draws
# native, the rest the reference) and its place printed (the tool's "native
# draw: draw N" line: replay, pass, list, mesh, triangles and the vertex
# shader, which names the form), with the gate's lines at it.  When it holds
# with a wide pixel (beyond the gate's levels: an alpha test flipped, a texel
# picked across a filter edge, an order changed), the first native draw that
# brings one is found the same way against a strict gate (no wide pixel)
# and printed with the wide pixel's place and both values: which draw, which
# form (that second bisection only with ICO_TEST_BISECT_WIDE=1 in the
# environment: it asserts nothing and cost the merge check a dozen replays a
# fixture).  No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<dir>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DLIST=<lists/native_draw.txt>
# -DHEADER=<rd_native.h> -DPYTHON=<python3> -DDIFF=<tools/png_dirs_diff.py>
# -DOUT=<a folder the test may write>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
include("${CMAKE_CURRENT_LIST_DIR}/rd_fixture_list_props.cmake")
rd_fixture_list("${LIST}" names)
# the gate's numbers, from the header the device's check will read too
file(STRINGS "${HEADER}" gateLines REGEX "^#define RD_NATIVE_GATE_[A-Z_]+ [0-9]+u$")
set(gate "")
foreach(word LEVELS WIDE_PPM WIDE_MIN ANY_PPM SHOWN_WIDE)
  set(v "")
  foreach(line IN LISTS gateLines)
    if(line MATCHES "^#define RD_NATIVE_GATE_${word} ([0-9]+)u$")
      set(v "${CMAKE_MATCH_1}")
    endif()
  endforeach()
  if(v STREQUAL "")
    message(FATAL_ERROR "rd_native_ab: ${HEADER} has no RD_NATIVE_GATE_${word}")
  endif()
  list(APPEND gate "${v}")
endforeach()
# no start-up check of the table (ICO_RD_CHECKS_ONLY=none: the native draw's check is bracketed
# outside it and runs, the volumes' entry's is the tool's own; the others cost about 25 s a run
# and leave their units off in both arms alike)
# Every batch of a kept command is drawn in both runs (ICO_RD_CULL_BATCH=0): rd_batch_cull.h tests
# a code 32 command only where the native draw is off or refuses it, so the reference would count
# fewer triangles than the native run, and the fixtures' generated positions put most code 36
# batches past a clip plane.  The two together: rd_batch_cull_room, native draw on
set(env ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_RD_VU_RECORD=compute
        ICO_RD_VOLUME_FS=1 ICO_RD_CHECKS_ONLY=none ICO_RD_CULL_BATCH=0)
set(onRe "native draw: on: ([0-9]+) draws of mesh commands over ([0-9]+) replays from the meshes' own streams: ([0-9]+) triangles submitted, ([0-9]+) index values, ([0-9]+) vertex invocations at most, ([0-9]+) varying bytes a vertex")
set(joinRe "native draw: on: [^\n]*\\| ([0-9]+) code 36 commands drawn once")
set(preRe "native draw: [a-z]+: [^\n]*\\| the pre-pass ([0-9]+) entries, ([0-9]+) vertices, ([0-9]+) record bytes, ([0-9]+) dispatches of ([0-9]+) points a replay")
set(leftRe "native draw: on: [^\n]*, ([0-9]+) commands and ([0-9]+) vertices left out for the native draw")
set(onRe2 "native draw: on: [^\n]*\\(([0-9]+) bytes of VuCB\\), ([0-9]+) shared lists made for it \\(([0-9]+) bytes once\\) \\| vu_native_prelit_vs ([0-9]+) SPIR-V words \\(vu_main_vs ([0-9]+), vu_merge_main_vs ([0-9]+), vu_prelit_vs ([0-9]+)\\)")
# (a CMake match keeps nine groups; the line has no semicolon, which the
# run's text would turn into a comma)
set(keptRe "native draw: on: [^\n]*\\| ([0-9]+) draws kept on the reference path \\(([^)]*)\\) \\| the decisions ([0-9.]+) ms of the render thread a replay, ([0-9]+) ns a draw \\| its pipeline lookups ([0-9.]+) ms")
set(countRe "native draw: counted: ([0-9]+) draws of mesh commands over [0-9]+ replays through the reference path: ([0-9]+) triangles submitted, ([0-9]+) index values, ([0-9]+) vertex invocations at most, ([0-9]+) varying bytes a vertex \\| ([0-9]+) code 36 batches the native path draws once")
set(drawsRe "stats: ([0-9]+) draws, ([0-9]+) passes")
set(kindRe "native draw: [a-z]+: [^\n]*\\| by kind \\(draws, triangles, vertex invocations\\): prelit ([0-9]+) ([0-9]+) ([0-9]+), lit ([0-9]+) ([0-9]+) ([0-9]+), skinned ([0-9]+) [0-9]+ [0-9]+, grid ([0-9]+) [0-9]+ [0-9]+ \\| the lit kind: ([0-9]+) vertex invocations in the marks form")
set(litWordsRe "native draw: on: [^\n]*\\| the lit kind: [0-9]+ vertex invocations in the marks form, vu_native_lit_vs ([0-9]+) SPIR-V words, vu_native_lit_marks_vs ([0-9]+), vu_lit_vs ([0-9]+)")
set(covRe "native draw: [a-z]+: [^\n]*\\| (the pre-pass left a replay:[^|\n]*) \\| (kept on the reference path:[^|\n]*)")
set(seenRe "native draw: [a-z]+: [^\n]*\\| commands seen by kind: prelit ([0-9]+), lit ([0-9]+), skinned ([0-9]+), grid ([0-9]+)")
set(marksRe "native draw: on: [^\n]*\\| ([0-9]+) draws in the marks form \\(([0-9]+) triangles, ([0-9]+) vertex invocations, each reading its hide and later marks: vu_native_prelit_marks_vs ([0-9]+) SPIR-V words\\)")
# the exact cut form's part (code 36: the reference's cut and kick draws of
# every batch drawn natively, and the commands proved uncut)
set(cutRe "native draw: on: [^\n]*\\| ([0-9]+ code 36 commands in the exact cut form \\([^)]*\\), [0-9]+ proved uncut)")
# code 36 by form: commands, batches, triangles, vertex invocations once by
# proof, once within the gate, once fused, twice (the two-draw form); kept
set(formRe "native draw: on: [^\n]*\\| (code 36 by form \\(commands, batches, triangles, vertex invocations\\): once by proof [0-9 ]+, once within the gate [0-9 ]+, once fused [0-9 ]+, twice [0-9 ]+, kept [0-9]+ commands)")
# the one fused draw's verdicts on the exact cut form's commands
set(fuseRe "native draw: on: [^\n]*\\| (the one fused draw's verdicts \\(commands\\): [^|\n]*[0-9])")
set(failures 0)
foreach(k RANGE 3)
  set(seenTotal${k} 0)
  set(nativeTotal${k} 0)
  set(kindFixtures${k} "")
endforeach()
set(index 0)
set(total 0)

# one run: the tool under the env words, the targets into dir; its exit,
# stdout and stderr in rc, all
macro(native_run words dir)
  file(REMOVE_RECURSE "${dir}")
  file(MAKE_DIRECTORY "${dir}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ${modeEnv} ${words} "${TOOL}" "${dump}" -
                          --pass-dump "${dir}" --present 960x720 --stats ${view}
                  RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE e)
  string(REPLACE ";" "," all "${o}\n${e}")
endmacro()

# one --keys run (rd_replay_tool --keys: the replay's pipelines against the
# start-up set) under the env word, its text in var and its exit in
# keysRc<A or B, the var's last letter>
macro(native_keys word var)
  string(REGEX REPLACE "^keys" "" side "${var}")
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ${modeEnv} ${word} "${TOOL}" "${dump}" -
                          --keys ${view}
                  RESULT_VARIABLE keysRc${side} OUTPUT_VARIABLE ko ERROR_VARIABLE ke)
  string(REPLACE ";" "," ${var} "${ko}\n${ke}")
  file(WRITE "${OUT}/${index}-${name}-keys-${side}.log" "${${var}}")
endmacro()

# the runs: a fixture whose line has the word nodual runs under the
# Mali-G52's blend (ICO_VK_FAKE_NO_DUAL=1: no dual-source blending, every
# lerp and Cd*FIX + Cs pass its colour pass and its alpha pass, as the
# reporter's phone); with dualtoo also under dual-source blending (the
# Pixel's mode); every other line under dual-source blending (the Arm fakes
# on lavapipe have it).  Both runs of a pair in the same mode.
set(runs "")
foreach(name IN LISTS names)
  if(RDFX_FIELDS_${name} MATCHES "(^|[ \t])nodual([ \t]|$)")
    list(APPEND runs "${name}|nodual")
    if(RDFX_FIELDS_${name} MATCHES "(^|[ \t])dualtoo([ \t]|$)")
      list(APPEND runs "${name}|dual")
    endif()
  else()
    list(APPEND runs "${name}|dual")
  endif()
endforeach()
set(propsDone "")
foreach(run IN LISTS runs)
  string(REPLACE "|" ";" runParts "${run}")
  list(GET runParts 0 name)
  list(GET runParts 1 blendMode)
  list(FIND propsDone "${name}" seenAt)
  if(seenAt LESS 0)
    rd_fixture_list_props(${name})
    list(APPEND propsDone "${name}")
  endif()
  set(modeEnv "")
  if(blendMode STREQUAL "nodual")
    set(modeEnv ICO_VK_FAKE_NO_DUAL=1)
  endif()
  message(STATUS "rd_native_ab: ${name}: blend mode ${blendMode} (${modeEnv})")
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  math(EXPR index "${index} + 1")
  set(view --aspect 21:9)
  if(RDFX_FIELDS_${name} MATCHES "^([0-9.]+(:[0-9]+)?)([ \t]|$)")
    set(view --aspect ${CMAKE_MATCH_1})
  endif()
  set(dirA "${OUT}/${index}-${name}-reference")
  set(dirB "${OUT}/${index}-${name}-native")
  native_run(ICO_RD_NATIVE_DRAW=count "${dirA}")
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${e}")
    return()
  endif()
  set(allA "${all}")
  set(rcA ${rc})
  file(WRITE "${OUT}/${index}-${name}-reference.log" "${o}\n${e}")
  native_run(ICO_RD_NATIVE_DRAW=1 "${dirB}")
  set(allB "${all}")
  set(rcB ${rc})
  file(WRITE "${OUT}/${index}-${name}-native.log" "${o}\n${e}")
  if(NOT rcA EQUAL 0 OR NOT rcB EQUAL 0)
    message(SEND_ERROR "rd_native_ab: ${name}: the tool exited ${rcA} (reference) and ${rcB} (native): ${OUT}/${index}-${name}-*.log")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  if(NOT allA MATCHES "${countRe}")
    message(SEND_ERROR "rd_native_ab: ${name}: the reference run has no counted line")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  set(aDraws "${CMAKE_MATCH_1}")
  set(aTris "${CMAKE_MATCH_2}")
  set(aValues "${CMAKE_MATCH_3}")
  set(aInv "${CMAKE_MATCH_4}")
  set(aBytes "${CMAKE_MATCH_5}")
  set(aPre "?")
  if(allA MATCHES "${preRe}")
    set(aPre "${CMAKE_MATCH_1} entries, ${CMAKE_MATCH_2} vertices, ${CMAKE_MATCH_3} record bytes, ${CMAKE_MATCH_4} dispatches of ${CMAKE_MATCH_5} points")
  endif()
  if(NOT allB MATCHES "${onRe}")
    message(SEND_ERROR "rd_native_ab: ${name}: the native run has no line of the native draw")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  set(bDraws "${CMAKE_MATCH_1}")
  set(bReplays "${CMAKE_MATCH_2}")
  set(bTris "${CMAKE_MATCH_3}")
  set(bValues "${CMAKE_MATCH_4}")
  set(bInv "${CMAKE_MATCH_5}")
  set(bBytes "${CMAKE_MATCH_6}")
  set(bJoined "?")
  if(allB MATCHES "${joinRe}")
    set(bJoined "${CMAKE_MATCH_1}")
  endif()
  set(bPre "?")
  if(allB MATCHES "${preRe}")
    set(bPre "${CMAKE_MATCH_1} entries, ${CMAKE_MATCH_2} vertices, ${CMAKE_MATCH_3} record bytes, ${CMAKE_MATCH_4} dispatches of ${CMAKE_MATCH_5} points")
  endif()
  set(bLeft "?")
  if(allB MATCHES "${leftRe}")
    set(bLeft "${CMAKE_MATCH_1} commands, ${CMAKE_MATCH_2} vertices")
  endif()
  if(NOT allB MATCHES "${onRe2}")
    message(SEND_ERROR "rd_native_ab: ${name}: the native run's line has no upload or shader part")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  set(bUniform "${CMAKE_MATCH_1}")
  set(bLists "${CMAKE_MATCH_2}")
  set(bListBytes "${CMAKE_MATCH_3}")
  set(wNative "${CMAKE_MATCH_4}")
  set(wMain "${CMAKE_MATCH_5}")
  set(wMerge "${CMAKE_MATCH_6}")
  set(wPrelit "${CMAKE_MATCH_7}")
  if(NOT allB MATCHES "${keptRe}")
    message(SEND_ERROR "rd_native_ab: ${name}: the native run's line has no kept or CPU part")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  set(bKept "${CMAKE_MATCH_1}")
  set(bWhy "${CMAKE_MATCH_2}")
  set(bCpu "${CMAKE_MATCH_3}")
  set(bNs "${CMAKE_MATCH_4}")
  set(bPipe "${CMAKE_MATCH_5}")
  # the marks form (the hide and later marks read per triangle: the
  # railings' later triangles, the content table's sheets)
  if(NOT allB MATCHES "${marksRe}")
    message(SEND_ERROR "rd_native_ab: ${name}: the native run's line has no marks form part")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  set(bMarks "${CMAKE_MATCH_1}")
  set(bMarksTris "${CMAKE_MATCH_2}")
  set(bMarksInv "${CMAKE_MATCH_3}")
  set(wMarks "${CMAKE_MATCH_4}")
  set(bCut "no exact cut form part")
  if(allB MATCHES "${cutRe}")
    set(bCut "${CMAKE_MATCH_1}")
  endif()
  if(allB MATCHES "${formRe}")
    set(bCut "${bCut}, ${CMAKE_MATCH_1}")
    if(allB MATCHES "${fuseRe}")
      set(bCut "${bCut}, ${CMAKE_MATCH_1}")
    endif()
  else()
    message(SEND_ERROR "rd_native_ab: ${name}: the native run's line has no code 36 by form part")
    math(EXPR failures "${failures} + 1")
  endif()
  # by kind (prelit, lit, skinned, grid): the native run's draws and the
  # reference run's counted ones, the commands each kind has in the frame,
  # the lit shaders' words
  unset(AKindDraws)
  unset(BKindDraws)
  unset(ASeen)
  unset(BSeen)
  foreach(run A B)
    if(NOT all${run} MATCHES "${kindRe}")
      message(SEND_ERROR "rd_native_ab: ${name}: the ${run} run's line has no part by kind")
      math(EXPR failures "${failures} + 1")
      break()
    endif()
    set(${run}Kinds "prelit ${CMAKE_MATCH_1} draws (${CMAKE_MATCH_2} triangles, ${CMAKE_MATCH_3} invocations), lit ${CMAKE_MATCH_4} (${CMAKE_MATCH_5}, ${CMAKE_MATCH_6}), skinned ${CMAKE_MATCH_7}, grid ${CMAKE_MATCH_8}")
    set(${run}KindDraws ${CMAKE_MATCH_1} ${CMAKE_MATCH_4} ${CMAKE_MATCH_7} ${CMAKE_MATCH_8})
    if(run STREQUAL "B")
      set(litInv "${CMAKE_MATCH_6}")
      set(litMarksInv "${CMAKE_MATCH_9}")
    endif()
    if(NOT all${run} MATCHES "${seenRe}")
      message(SEND_ERROR "rd_native_ab: ${name}: the ${run} run's line has no commands seen by kind")
      math(EXPR failures "${failures} + 1")
      break()
    endif()
    set(${run}Seen ${CMAKE_MATCH_1} ${CMAKE_MATCH_2} ${CMAKE_MATCH_3} ${CMAKE_MATCH_4})
  endforeach()
  if(NOT DEFINED BKindDraws OR NOT DEFINED BSeen OR NOT DEFINED AKindDraws)
    continue()
  endif()
  # the list's totals by kind: the commands seen, the native draws
  foreach(k RANGE 3)
    list(GET BSeen ${k} sk)
    list(GET BKindDraws ${k} dk)
    math(EXPR seenTotal${k} "${seenTotal${k}} + ${sk}")
    math(EXPR nativeTotal${k} "${nativeTotal${k}} + ${dk}")
    if(sk GREATER 0)
      list(APPEND kindFixtures${k} "${name} (${dk} native of ${sk} commands)")
    endif()
  endforeach()
  if(NOT allB MATCHES "${litWordsRe}")
    message(SEND_ERROR "rd_native_ab: ${name}: the native run's line has no lit shaders' words")
    math(EXPR failures "${failures} + 1")
    continue()
  endif()
  set(wLit "${CMAKE_MATCH_1}")
  set(wLitMarks "${CMAKE_MATCH_2}")
  set(wLitRef "${CMAKE_MATCH_3}")
  list(GET BSeen 0 s0)
  list(GET BSeen 1 s1)
  list(GET BSeen 2 s2)
  list(GET BSeen 3 s3)
  # what is left: the pre-pass's entries and the reference path's draws by
  # kind and why, both runs
  set(covA "?")
  set(covB "?")
  if(allA MATCHES "${covRe}")
    set(covA "${CMAKE_MATCH_1}, ${CMAKE_MATCH_2}")
  endif()
  if(allB MATCHES "${covRe}")
    set(covB "${CMAKE_MATCH_1}, ${CMAKE_MATCH_2}")
  else()
    message(SEND_ERROR "rd_native_ab: ${name}: the native run's line has no coverage part")
    math(EXPR failures "${failures} + 1")
  endif()
  message(STATUS "rd_native_ab: ${name}: coverage: native run: ${covB} | reference run: ${covA}")
  # no draw refused after its command left the pre-pass (a late refusal
  # draws through the program's own entry: a first-use stall in play)
  if(allB MATCHES "native draw: on: [^\n]*\\| ([0-9]+) late refusals \\(([^)]*)\\)")
    if(NOT CMAKE_MATCH_1 EQUAL 0)
      message(SEND_ERROR "rd_native_ab: ${name}: ${CMAKE_MATCH_1} late refusals (${CMAKE_MATCH_2})")
      math(EXPR failures "${failures} + 1")
    endif()
  else()
    message(SEND_ERROR "rd_native_ab: ${name}: the native run's line has no late refusals part")
    math(EXPR failures "${failures} + 1")
  endif()
  set(bKinds "${BKinds} (the reference counted ${AKinds}), commands seen: prelit ${s0}, lit ${s1}, skinned ${s2}, grid ${s3}, vu_native_lit_vs ${wLit} SPIR-V words, its marks form ${wLitMarks}, vu_lit_vs ${wLitRef}")
  # the same triangles asked of both paths (code 36's batches joined into
  # one draw a command under =1, so not the same draws): the native path
  # takes what the reference counted, less a draw whose pipeline it could
  # not make (which =count does not ask for: "pipe" among the kept)
  if(bTris GREATER aTris OR (NOT bTris EQUAL aTris AND NOT bWhy MATCHES "pipe"))
    message(SEND_ERROR "rd_native_ab: ${name}: the native path took ${bDraws} draws (${bTris} triangles, ${bValues} values) where the reference counted ${aDraws} (${aTris}, ${aValues})")
    math(EXPR failures "${failures} + 1")
  endif()
  set(gpuA "?")
  set(gpuB "?")
  set(nGpuA "")
  set(nGpuB "")
  if(allA MATCHES "${drawsRe}")
    set(gpuA "${CMAKE_MATCH_1} draws, ${CMAKE_MATCH_2} passes")
    set(nGpuA "${CMAKE_MATCH_1}")
  endif()
  if(allB MATCHES "${drawsRe}")
    set(gpuB "${CMAKE_MATCH_1} draws, ${CMAKE_MATCH_2} passes")
    set(nGpuB "${CMAKE_MATCH_1}")
  endif()
  # the vertex shaders' SPIR-V words weighted by their invocations (the
  # reference's merge build of vu_main_vs, the native path's own)
  set(wAInv "?")
  set(wBInv "?")
  if(aInv MATCHES "^[0-9]+$" AND wMerge MATCHES "^[0-9]+$")
    math(EXPR wAInv "${aInv} * ${wMerge}")
  endif()
  if(bInv MATCHES "^[0-9]+$" AND wNative MATCHES "^[0-9]+$")
    # the marks form's invocations by its own shader's words
    # each form and kind by its own shader's words
    math(EXPR wBInv "(${bInv} - ${bMarksInv} - ${litInv} + ${litMarksInv}) * ${wNative} + (${bMarksInv} - ${litMarksInv}) * ${wMarks} + (${litInv} - ${litMarksInv}) * ${wLit} + ${litMarksInv} * ${wLitMarks}")
  endif()
  # native_le_ref (the Mali fixtures): the native run's GPU draws and its
  # vertex shaders' SPIR-V words x invocations at most the reference run's
  # (the two things a Mali-G52 pays for in the vertex stage), so a form that
  # gives the saving back fails
  if(RDFX_FIELDS_${name} MATCHES "native_le_ref")
    if(nGpuA STREQUAL "" OR nGpuB STREQUAL "" OR NOT wAInv MATCHES "^[0-9]+$" OR
       NOT wBInv MATCHES "^[0-9]+$")
      message(SEND_ERROR "rd_native_ab: ${name}: native_le_ref: the runs' GPU draws or words x invocations not read")
      math(EXPR failures "${failures} + 1")
    elseif(nGpuB GREATER nGpuA OR wBInv GREATER wAInv)
      message(SEND_ERROR "rd_native_ab: ${name}: native_le_ref: the native run's ${nGpuB} GPU draws and ${wBInv} SPIR-V words x invocations against the reference's ${nGpuA} and ${wAInv}")
      math(EXPR failures "${failures} + 1")
    endif()
  endif()
  rd_fixture_require(${name} "${allB}" native_draws)
  # the coverage's floors and ceilings where the list line states them
  if(RDFX_FIELDS_${name} MATCHES "native_tris")
    rd_fixture_require(${name} "${allB}" native_tris native_kept native_prepass)
  endif()
  # the native run's GPU draws' ceiling where the line states one (draws<=;
  # draws_dual<= the dual-source run's of a nodual dualtoo line: second
  # review L2)
  if(blendMode STREQUAL "dual" AND RDFX_FIELDS_${name} MATCHES "(^|[ \t])draws_dual<=")
    rd_fixture_require(${name} "${allB}" draws_dual)
  elseif(RDFX_FIELDS_${name} MATCHES "(^|[ \t])draws<=")
    rd_fixture_require(${name} "${allB}" draws)
  endif()
  # keys (second review H1 and M5): the frame's pipelines against the
  # start-up set (rd_replay_tool --keys: the replay gathers the keys its
  # draws ask for, the set enumerated as rd_precreate_pipelines makes it,
  # the native keys in it), both runs in the run's blend mode: the native run
  # asks for no key the reference run's set lacks that the reference run
  # does not lack too (a native draw makes no pipeline in play: not the
  # program's own entry of a command left out of the pre-pass, not a native
  # key the set lacks, not a later family pushed out of a full set), and its
  # set carries the native keys (the line "native draw: K keys in the
  # start-up set ..., the set N keys of M at most")
  if(RDFX_FIELDS_${name} MATCHES "(^|[ \t])keys([ \t]|$)")
    native_keys(ICO_RD_NATIVE_DRAW=count keysA)
    native_keys(ICO_RD_NATIVE_DRAW=1 keysB)
    if(NOT keysRcA MATCHES "^[01]$" OR NOT keysRcB MATCHES "^[01]$" OR
       NOT keysA MATCHES "keys: [0-9]+ asked" OR NOT keysB MATCHES "keys: [0-9]+ asked")
      message(SEND_ERROR "rd_native_ab: ${name}: --keys exited ${keysRcA} (reference) and ${keysRcB} (native), or printed no keys line: ${OUT}/${index}-${name}-keys-*.log")
      math(EXPR failures "${failures} + 1")
    else()
      string(REGEX MATCHALL "key: MISSING [^\n]*" missA "${keysA}")
      string(REGEX MATCHALL "key: MISSING [^\n]*" missB "${keysB}")
      set(extra "")
      foreach(m IN LISTS missB)
        list(FIND missA "${m}" at)
        if(at LESS 0)
          list(APPEND extra "${m}")
        endif()
      endforeach()
      list(LENGTH missA nMissA)
      list(LENGTH missB nMissB)
      list(LENGTH extra nExtra)
      string(REGEX MATCH "keys: [0-9]+ asked in [0-9]+ rounds, [0-9]+ in the set of [0-9]+, [0-9]+ missing" sumA "${keysA}")
      string(REGEX MATCH "keys: [0-9]+ asked in [0-9]+ rounds, [0-9]+ in the set of [0-9]+, [0-9]+ missing" sumB "${keysB}")
      string(REGEX MATCH "native draw: [0-9]+ keys in the start-up set [^\n]*" setLine "${keysB}")
      message(STATUS "rd_native_ab: ${name}: keys (${blendMode}): reference ${sumA}; native ${sumB}; ${nExtra} missing in the native run alone; ${setLine}")
      if(nExtra GREATER 0)
        string(REPLACE ";" "\n" extraText "${extra}")
        message(SEND_ERROR "rd_native_ab: ${name}: the native run asks for ${nExtra} keys the start-up set lacks (made in play):\n${extraText}")
        math(EXPR failures "${failures} + 1")
      endif()
      if(setLine STREQUAL "")
        message(SEND_ERROR "rd_native_ab: ${name}: the native run's set has no native keys line")
        math(EXPR failures "${failures} + 1")
      elseif(setLine MATCHES "the set ([0-9]+) keys of ([0-9]+) at most" AND NOT CMAKE_MATCH_1 LESS CMAKE_MATCH_2)
        message(SEND_ERROR "rd_native_ab: ${name}: the start-up set is full with the native keys (${CMAKE_MATCH_1} of ${CMAKE_MATCH_2}): the families after them are pushed out")
        math(EXPR failures "${failures} + 1")
      endif()
    endif()
  endif()
  math(EXPR total "${total} + ${bDraws}")
  execute_process(COMMAND "${PYTHON}" -I "${DIFF}" --gate ${gate} "${dirA}" "${dirB}"
                  RESULT_VARIABLE held OUTPUT_VARIABLE diff ERROR_VARIABLE derr)
  string(REGEX MATCH "png_dirs_diff: gate [^\n]*" diffLine "${diff}")
  message(STATUS "rd_native_ab: ${name} (${view}): reference: ${gpuA} on the GPU; "
                 "${aDraws} prelit draws the native path takes, ${aTris} triangles submitted, "
                 "${aValues} index values, ${aInv} vertex invocations at most (${wAInv} SPIR-V "
                 "words x invocations), ${aBytes} varying bytes a vertex, the pre-pass ${aPre} | native: ${gpuB} on the GPU; ${bDraws} draws over ${bReplays} "
                 "replays, ${bTris} triangles submitted, ${bValues} index values, ${bInv} vertex "
                 "invocations at most, ${bBytes} varying bytes a vertex, ${bJoined} code 36 batches "
                 "drawn once, ${bCut}, by kind ${bKinds}, ${bMarks} draws in the marks form (${bMarksTris} triangles, "
                 "${bMarksInv} invocations, vu_native_prelit_marks_vs ${wMarks} SPIR-V words) "
                 "(${wBInv} SPIR-V words x invocations), the pre-pass ${bPre}, left out "
                 "of it ${bLeft}, ${bUniform} bytes of VuCB "
                 "a picture and no stream or index bytes, ${bLists} shared lists made for it "
                 "(${bListBytes} bytes once), vu_native_prelit_vs ${wNative} SPIR-V words "
                 "(vu_main_vs ${wMain}, vu_merge_main_vs ${wMerge}, vu_prelit_vs ${wPrelit}), ${bKept} draws kept on the reference path "
                 "(${bWhy}), ${bCpu} ms of the render thread a replay in its decisions (${bNs} ns "
                 "a draw), ${bPipe} ms a replay in its pipeline lookups | ${diffLine}\n${diff}")
  # the gate against which the bisection runs: the gate itself where it
  # fails, else (a wide pixel within it) a strict one: the same levels, no
  # wide pixel, any share of pixels differing
  set(bisectGate "")
  set(bisectWhat "")
  if(NOT held EQUAL 0)
    message(SEND_ERROR "rd_native_ab: ${name}: the pictures fail the gate (${gate}):\n${diff}${derr}")
    math(EXPR failures "${failures} + 1")
    set(bisectGate ${gate})
    set(bisectWhat "fails the gate")
  elseif(diffLine MATCHES "the most wide pixels in an image ([0-9]+)" AND NOT CMAKE_MATCH_1 EQUAL 0)
    # within the gate: the wide pixels are in the gate's lines above; the bisection to the
    # first native draw that brings one runs only with ICO_TEST_BISECT_WIDE=1 in the test's
    # environment (a dozen replays a fixture, which made the merge check's longest wait)
    if("$ENV{ICO_TEST_BISECT_WIDE}" STREQUAL "1")
      list(GET gate 0 levels)
      set(bisectGate ${levels} 0 0 1000000 0)
      set(bisectWhat "brings a wide pixel (within the gate)")
    else()
      message(STATUS "rd_native_ab: ${name}: ${CMAKE_MATCH_1} wide pixels within the gate (the "
                     "first native draw that brings one: ICO_TEST_BISECT_WIDE=1)")
    endif()
  endif()
  if(bisectGate STREQUAL "")
    file(REMOVE_RECURSE "${dirA}" "${dirB}")
    continue()
  endif()
  # the first native draw that makes it: N in (lo, hi], the first N draws
  # native
  set(lo 0)
  set(hi ${bDraws})
  while(1)
    math(EXPR span "${hi} - ${lo}")
    if(span LESS_EQUAL 1)
      break()
    endif()
    math(EXPR mid "(${lo} + ${hi}) / 2")
    native_run("ICO_RD_NATIVE_DRAW=1;ICO_RD_NATIVE_DRAW_MAX=${mid}" "${OUT}/${index}-${name}-bisect")
    execute_process(COMMAND "${PYTHON}" -I "${DIFF}" --gate ${bisectGate} "${dirA}"
                            "${OUT}/${index}-${name}-bisect"
                    RESULT_VARIABLE s OUTPUT_QUIET ERROR_QUIET)
    if(s EQUAL 0)
      set(lo ${mid})
    else()
      set(hi ${mid})
    endif()
  endwhile()
  native_run("ICO_RD_NATIVE_DRAW=1;ICO_RD_NATIVE_DRAW_MAX=${hi}" "${OUT}/${index}-${name}-first")
  string(REGEX MATCH "native draw: draw [0-9]+ [^\n]*" place "${all}")
  execute_process(COMMAND "${PYTHON}" -I "${DIFF}" --gate ${bisectGate} "${dirA}"
                          "${OUT}/${index}-${name}-first"
                  OUTPUT_VARIABLE firstDiff ERROR_QUIET)
  message(STATUS "rd_native_ab: ${name}: the first native draw that ${bisectWhat} is number "
                 "${hi} of ${bDraws}: ${place}\n${firstDiff}")
endforeach()
# twice (second review M4): the two-draw form and its uncut runs drawn: a
# line with the word twice replayed again under the tests'
# ICO_RD_NATIVE_TWICE=1 (the one fused draw refused, "forced" among its
# verdicts) in both blend modes, both runs under it, held to the gate; the
# native run drew code 36 commands twice, cut draws and kick draws
set(twiceRe "native draw: on: [^\n]*\\| ([0-9]+) code 36 commands in the exact cut form \\(([0-9]+) cut draws and ([0-9]+) kick draws")
set(twiceFormRe "native draw: on: [^\n]*, twice ([0-9]+) ([0-9]+) [0-9]+ [0-9]+, kept")
set(twiceRuns 0)
foreach(name IN LISTS names)
  if(NOT RDFX_FIELDS_${name} MATCHES "(^|[ \t])twice([ \t]|$)")
    continue()
  endif()
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  set(view --aspect 21:9)
  if(RDFX_FIELDS_${name} MATCHES "^([0-9.]+(:[0-9]+)?)([ \t]|$)")
    set(view --aspect ${CMAKE_MATCH_1})
  endif()
  foreach(blendMode nodual dual)
    set(modeEnv "")
    if(blendMode STREQUAL "nodual")
      set(modeEnv ICO_VK_FAKE_NO_DUAL=1)
    endif()
    math(EXPR index "${index} + 1")
    set(dirA "${OUT}/${index}-${name}-twice-reference")
    set(dirB "${OUT}/${index}-${name}-twice-native")
    native_run("ICO_RD_NATIVE_DRAW=count;ICO_RD_NATIVE_TWICE=1" "${dirA}")
    set(rcA ${rc})
    file(WRITE "${OUT}/${index}-${name}-twice-reference.log" "${o}\n${e}")
    native_run("ICO_RD_NATIVE_DRAW=1;ICO_RD_NATIVE_TWICE=1" "${dirB}")
    set(allB "${all}")
    file(WRITE "${OUT}/${index}-${name}-twice-native.log" "${o}\n${e}")
    if(NOT rcA EQUAL 0 OR NOT rc EQUAL 0)
      message(SEND_ERROR "rd_native_ab: ${name} twice (${blendMode}): the tool exited ${rcA} and ${rc}")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    math(EXPR twiceRuns "${twiceRuns} + 1")
    set(cmds 0)
    set(cuts 0)
    set(kicks 0)
    set(twiceCmds 0)
    if(allB MATCHES "${twiceRe}")
      set(cmds "${CMAKE_MATCH_1}")
      set(cuts "${CMAKE_MATCH_2}")
      set(kicks "${CMAKE_MATCH_3}")
    endif()
    if(allB MATCHES "${twiceFormRe}")
      set(twiceCmds "${CMAKE_MATCH_1}")
    endif()
    string(REGEX MATCH "the one fused draw's verdicts \\(commands\\): [^|\n]*[0-9]" verdicts "${allB}")
    if(NOT allB MATCHES "native draw: on: [^\n]*\\| 0 late refusals \\(")
      message(SEND_ERROR "rd_native_ab: ${name} twice (${blendMode}): a late refusal (or no late part)")
      math(EXPR failures "${failures} + 1")
    endif()
    execute_process(COMMAND "${PYTHON}" -I "${DIFF}" --gate ${gate} "${dirA}" "${dirB}"
                    RESULT_VARIABLE held OUTPUT_VARIABLE diff ERROR_VARIABLE derr)
    string(REGEX MATCH "png_dirs_diff: gate [^\n]*" diffLine "${diff}")
    message(STATUS "rd_native_ab: ${name} twice (${blendMode}): ${cmds} commands in the exact cut form, ${twiceCmds} drawn twice, ${cuts} cut draws, ${kicks} kick draws; ${verdicts} | ${diffLine}")
    if(twiceCmds LESS 1 OR cuts LESS 1 OR kicks LESS 1)
      message(SEND_ERROR "rd_native_ab: ${name} twice (${blendMode}): the two-draw form did not draw (${twiceCmds} commands, ${cuts} cut and ${kicks} kick draws)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT held EQUAL 0)
      message(SEND_ERROR "rd_native_ab: ${name} twice (${blendMode}): the pictures fail the gate (${gate}):\n${diff}${derr}")
      math(EXPR failures "${failures} + 1")
    else()
      file(REMOVE_RECURSE "${dirA}" "${dirB}")
    endif()
  endforeach()
endforeach()
# splitexact (second review M2, the owner's other choice): a line with the
# word replayed again under the tests' ICO_RD_NATIVE_SPLIT_EXACT=1 (code 36
# of an alpha-test split drawn a batch at a time, the reference's pass
# order) in both blend modes, both runs under it, held to the gate; the
# native run's "split plans (commands): ..., a batch at a time P" P above 0
set(splitRe "native draw: on: [^\n]*\\| split plans \\(commands\\): joined exact by proof ([0-9]+), joined within the gate ([0-9]+), a batch at a time ([0-9]+)")
set(splitRuns 0)
foreach(name IN LISTS names)
  if(NOT RDFX_FIELDS_${name} MATCHES "(^|[ \t])splitexact([ \t]|$)")
    continue()
  endif()
  rd_fixture_expand(${name} "${OUT}/fixtures" dump)
  set(view --aspect 21:9)
  if(RDFX_FIELDS_${name} MATCHES "^([0-9.]+(:[0-9]+)?)([ \t]|$)")
    set(view --aspect ${CMAKE_MATCH_1})
  endif()
  foreach(blendMode nodual dual)
    set(modeEnv "")
    if(blendMode STREQUAL "nodual")
      set(modeEnv ICO_VK_FAKE_NO_DUAL=1)
    endif()
    math(EXPR index "${index} + 1")
    set(dirA "${OUT}/${index}-${name}-split-reference")
    set(dirB "${OUT}/${index}-${name}-split-native")
    native_run("ICO_RD_NATIVE_DRAW=count;ICO_RD_NATIVE_SPLIT_EXACT=1" "${dirA}")
    set(rcA ${rc})
    native_run("ICO_RD_NATIVE_DRAW=1;ICO_RD_NATIVE_SPLIT_EXACT=1" "${dirB}")
    set(allB "${all}")
    file(WRITE "${OUT}/${index}-${name}-split-native.log" "${o}\n${e}")
    if(NOT rcA EQUAL 0 OR NOT rc EQUAL 0)
      message(SEND_ERROR "rd_native_ab: ${name} splitexact (${blendMode}): the tool exited ${rcA} and ${rc}")
      math(EXPR failures "${failures} + 1")
      continue()
    endif()
    math(EXPR splitRuns "${splitRuns} + 1")
    set(perBatch 0)
    set(splitPart "no split part")
    if(allB MATCHES "${splitRe}")
      set(perBatch "${CMAKE_MATCH_3}")
      set(splitPart "split plans: ${CMAKE_MATCH_1} joined exact by proof, ${CMAKE_MATCH_2} joined, ${CMAKE_MATCH_3} a batch at a time")
    endif()
    string(REGEX MATCH "stats: [0-9]+ draws, [0-9]+ passes" gpuLine "${allB}")
    execute_process(COMMAND "${PYTHON}" -I "${DIFF}" --gate ${gate} "${dirA}" "${dirB}"
                    RESULT_VARIABLE held OUTPUT_VARIABLE diff ERROR_VARIABLE derr)
    string(REGEX MATCH "png_dirs_diff: gate [^\n]*" diffLine "${diff}")
    message(STATUS "rd_native_ab: ${name} splitexact (${blendMode}): ${splitPart}; ${gpuLine} | ${diffLine}")
    if(perBatch LESS 1)
      message(SEND_ERROR "rd_native_ab: ${name} splitexact (${blendMode}): no split command drawn a batch at a time (${splitPart})")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT allB MATCHES "native draw: on: [^\n]*\\| 0 late refusals \\(")
      message(SEND_ERROR "rd_native_ab: ${name} splitexact (${blendMode}): a late refusal (or no late part)")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT held EQUAL 0)
      message(SEND_ERROR "rd_native_ab: ${name} splitexact (${blendMode}): the pictures fail the gate (${gate}):\n${diff}${derr}")
      math(EXPR failures "${failures} + 1")
    else()
      file(REMOVE_RECURSE "${dirA}" "${dirB}")
    endif()
  endforeach()
endforeach()
if(splitRuns EQUAL 0)
  message(SEND_ERROR "rd_native_ab: no line of the list has the word splitexact")
  math(EXPR failures "${failures} + 1")
endif()
if(twiceRuns EQUAL 0)
  message(SEND_ERROR "rd_native_ab: no line of the list has the word twice (the two-draw form drawn)")
  math(EXPR failures "${failures} + 1")
endif()
if(total EQUAL 0)
  message(SEND_ERROR "rd_native_ab: no draw was drawn by the native path over the list")
  math(EXPR failures "${failures} + 1")
endif()
# by kind over the list: which fixtures have each kind and how many of its
# commands the native path drew; a kind the path takes (every one) that a
# fixture has must be drawn natively somewhere, and the list must have it
set(kindNames prelit lit skinned grid)
set(kindTaken 1 1 1 1)
foreach(k RANGE 3)
  list(GET kindNames ${k} kn)
  list(GET kindTaken ${k} taken)
  string(REPLACE ";" ", " where "${kindFixtures${k}}")
  if(NOT where STREQUAL "")
    set(where ": ${where}")
  endif()
  message(STATUS "rd_native_ab: the ${kn} kind: ${seenTotal${k}} commands seen over the list, ${nativeTotal${k}} native draws${where}")
  if(taken AND seenTotal${k} EQUAL 0)
    message(SEND_ERROR "rd_native_ab: no fixture of the list has the ${kn} kind, which the native path takes")
    math(EXPR failures "${failures} + 1")
  elseif(taken AND nativeTotal${k} EQUAL 0)
    message(SEND_ERROR "rd_native_ab: the ${kn} kind is in the list (${seenTotal${k}} commands) but drew no native draw")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_native_ab: ${failures} failures")
endif()
message(STATUS "rd_native_ab: ${total} prelit draws drawn by the native path, every picture within the gate (${gate})")
