# rd_diag179.cmake: issue 179's test build on the host (ICO_DIAG179_HOST_TEST
# builds alone; port/render/rd_bench.cmake), rd_replay_tool --diag179 over the
# fixture LIST names (port/render/test/fixtures/lists/bench_pic.txt: the
# PowerVR phone's F12 frame) at the phone's setting, on lavapipe.  MODE:
#   forces  every force the build has, each on the fixture in the part's
#           settings as the phone starts it (diag179_plan.c
#           ico_d179_group_env, written out below) under the Mali-G52's
#           limits: the step ran ("done"), the switch applies on the frame
#           and was in force at some replays (read between the replays); an
#           exact one's pictures byte for byte ("differing 0"); the judge's
#           subjects changed something in a replay; every compaction filter
#           compacted exactly its set (counted by the tool from the planned
#           draws alone); the start-time forms' pictures said (one-pass's
#           whole form may differ: its line is printed, not failed)
#   crumbs  the breadcrumbs: fills recorded, the words name the pass ring's
#           last pass, the read after a faked loss names a pass; VALIDATE 1:
#           under the validation layer with synchronisation validation (no
#           validation error, and the layer must load: no vacuous run)
#   live    200 pictures with one at a time turned off and on every 10,
#           under the render and submit threads: no deadlock (the timeout),
#           both orders in force at some toggle
#   seq     the whole run over simulated process starts: SEQENV
#           (diag179_seq_env) makes each start and prints its part's
#           settings, the tool runs the part (--diag179 seq:DIR); planted
#           (ICO_D179_PLANT): a loss in G1's scopes_narrow, a loss in the
#           compaction's c_aligned, a kill (no handler) in G1's cut_skip, a
#           picture fault in G1's occlusion; the results file's answers must
#           be the planted ones
# -DTOOL= -DSEQENV= -DFIXTURE_TOOL= -DFIXTURES= -DFIXTURE_HELPERS= -DLIST= -DOUT=
# -DMODE= [-DVALIDATE=1].  No device (77): SKIP.
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
# the reporter's own frames (issue 179's Mali-G52), at the reporter's setting
# (1x, the PS2's size: the cull's self-test needs the 1x lattice, and the
# replays are a fifth of the phone's 2364x1080 ones on lavapipe):
#   fx-mali-frame          the default
#   fx-mali-loss           v0.11.6's lost frame (the compaction's filters: its
#                          draws start both on and off a multiple of 4)
#   fx-mali-slow541        the zero-area cull draws something (lists/vu_zero.txt)
#   fx-pattern-mali-frame  pairs the one-pass blend takes (lists/onepass.txt)
#   fx-mali-17008          the frame ROOT179 counted the shape on (955 of 1274
#                          compacted draws starting off a multiple of 4)
#   fx-mali-loss-before    opaque textures: the twins take passes on it (the
#                          other fixtures' blank-rule textures leave an alpha
#                          test in every VU pass: fixtures/lists/nodiscard.txt)
foreach(n fx-mali-frame fx-mali-loss fx-mali-17008 fx-mali-slow541 fx-pattern-mali-frame
          fx-mali-loss-before)
  rd_fixture_expand(${n} "${OUT}/fixtures" d_${n})
endforeach()
set(dump "${d_fx-mali-frame}")
set(args --present 640x448)
# the Mali-G52's limits and features (issue 179's recipe: no dual-source
# blend, no dynamic state, no vertex stores, the compute record)
set(mali ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_NO_DUAL=1
         ICO_VK_FAKE_NO_DYNAMIC=1 ICO_VK_FAKE_NO_VERTEX_STORES=1)
# the parts' settings (diag179_plan.c ico_d179_group_env), as env words
set(g1 ICO_RD_AB=off ICO_LOSS_ROW=2 ICO_RD_VU_COMPACT=0 ICO_RD_VU_ZERO=0 ICO_RD_VU_NODISCARD=0
       ICO_RD_VU_FASTPS=0 ICO_RD_ONEPASS=0 ICO_GPU_ROBUST=1)
set(g2 ICO_RD_AB=off ICO_LOSS_ROW= ICO_RD_VU_RECORD=compute ICO_RD_VU_COMPACT=0
       ICO_RD_ONEPASS=plain ICO_GPU_ROBUST=1)
set(g2b ICO_RD_AB=off ICO_LOSS_ROW= ICO_RD_VU_RECORD=compute ICO_RD_VU_COMPACT=0
        ICO_RD_ONEPASS=full ICO_RD_VU_FLAT0=0 ICO_GPU_ROBUST=1)
set(g3 ICO_RD_AB=off ICO_LOSS_ROW= ICO_RD_VU_RECORD=compute ICO_RD_VU_COMPACT_ARM=form
       ICO_RD_VU_ZERO=0 ICO_RD_VU_NODISCARD=0 ICO_RD_VU_FASTPS=0 ICO_RD_ONEPASS=0
       ICO_GPU_ROBUST=1)
set(failures 0)

# run(name spec envs out [dump] [tests]): tests 1 the start-up self-tests too
# (the parts after the first: the judge's subjects and the compaction need
# them)
function(run name spec envs outVar)
  set(d "${dump}")
  if(ARGC GREATER 4 AND NOT "${ARGV4}" STREQUAL "")
    set(d "${ARGV4}")
  endif()
  set(st --game-selftests)
  if(ARGC GREATER 5 AND "${ARGV5}" STREQUAL "0")
    set(st "")
  endif()
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${envs} "${TOOL}" "${d}"
                          "${OUT}/${name}.png" ${args} ${st} --diag179 "${spec}"
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(rc EQUAL 77)
    message(STATUS "SKIP: no device: ${err}")
    set(${outVar} "SKIP" PARENT_SCOPE)
    return()
  endif()
  file(WRITE "${OUT}/${name}.txt" "${out}\n--- stderr ---\n${err}")
  set(${outVar} "${rc}\n${out}\n${err}" PARENT_SCOPE)
endfunction()

macro(fail msg)
  message(SEND_ERROR "${msg}")
  math(EXPR failures "${failures} + 1")
endmacro()

if(MODE STREQUAL "forces")
  # step id | the part's settings | exact (1: differing 0 required) | fixture | self-tests
  set(cells "passes|g1|1|fx-mali-frame|0" "occlusion|g1|1|fx-mali-frame|0"
            "cut_carry|g1|1|fx-mali-frame|0" "cut_skip|g1|1|fx-mali-frame|0"
            "cut_last|g1|1|fx-mali-frame|0" "scopes_narrow|g1w|1|fx-mali-frame|0"
            "ab_zero|g2|1|fx-mali-slow541|1" "ab_nodiscard|g2c|1|fx-mali-loss-before|1"
            "ab_nd_camera|g2c|0|fx-mali-loss-before|1" "ab_fastps|g2|1|fx-mali-frame|1"
            "ab_onepass|g2|1|fx-pattern-mali-frame|1" "base_self3|g2b|1|fx-mali-frame|1"
            "ab_onepass_full|g2b|0|fx-pattern-mali-frame|1")
  set(cmpFrames fx-mali-frame fx-mali-loss fx-mali-17008)
  foreach(f IN LISTS cmpFrames)
    foreach(c c_none c_one c_aligned c_unaligned c_list0 c_other c_low c_high c_all c_half1:0:3
              c_half2:3:7)
      list(APPEND cells "${c}|g3|1|${f}|1")
    endforeach()
  endforeach()
  set(g1w ${g1} ICO_VK_FAKE_SCOPES=wide)
  # lavapipe's clipper is not clean (the twins' camera class stays off on
  # it): the tests' fake takes the check as clean so the force can be seen;
  # its pictures may then differ (lavapipe's clipper), printed, not failed
  set(g2c ${g2} ICO_RD_VU_NODISCARD_CLIPPER=clean)
  set(proper "")
  foreach(cell IN LISTS cells)
    string(REPLACE "|" ";" parts "${cell}")
    list(GET parts 0 spec)
    list(GET parts 1 grp)
    list(GET parts 2 exact)
    list(GET parts 3 fx)
    list(GET parts 4 tests)
    string(REGEX REPLACE ":.*" "" id "${spec}")
    string(REPLACE ":" "_" name "${spec}_${fx}")
    run(${name} "step:${spec}" "${mali};${${grp}}" res "${d_${fx}}" ${tests})
    if(res STREQUAL "SKIP")
      return()
    endif()
    if(NOT res MATCHES "^0\n")
      fail("${spec} on ${fx}: the tool failed (${OUT}/${name}.txt)")
      continue()
    endif()
    if(NOT res MATCHES "diag179 tool: step ${id}: done; variants ([0-9]+) \\(([^)]*)\\), pictures compared ([0-9]+), differing ([0-9]+)[^\n]*the switch in force at ([0-9]+) of ([0-9]+) replays")
      fail("${spec} on ${fx}: no step line (${OUT}/${name}.txt)")
      continue()
    endif()
    set(variants ${CMAKE_MATCH_1})
    set(compared ${CMAKE_MATCH_3})
    set(differing ${CMAKE_MATCH_4})
    set(inForce ${CMAKE_MATCH_5})
    if(id STREQUAL "base_self3")
      message(STATUS "${spec}: every corner read: the base against itself ${differing} of ${compared}")
      if(NOT differing EQUAL 0)
        fail("${spec}: the base does not reproduce itself (${differing} of ${compared})")
      endif()
      continue()
    endif()
    if(NOT variants EQUAL 2)
      fail("${spec} on ${fx}: the switch does not apply on the fixture (${OUT}/${name}.txt)")
      continue()
    endif()
    if(inForce EQUAL 0)
      fail("${spec} on ${fx}: the switch never in force between the replays")
    endif()
    if(exact AND NOT differing EQUAL 0)
      fail("${spec} on ${fx}: ${differing} of ${compared} pictures differ from the base")
    elseif(NOT exact)
      message(STATUS "${spec} on ${fx}: lavapipe shows ${differing} of ${compared} pictures differing")
    endif()
    if(id MATCHES "^ab_")
      # the proof is the subject's counter (the replays that drew through
      # it), its run line beside it for the reason when it is 0
      if(NOT res MATCHES "the subject changed something in ([1-9][0-9]*) replays")
        string(REGEX MATCH "its run line after the step: [^\n]*" why "${res}")
        fail("${spec} on ${fx}: the forced subject changed nothing in a replay (${why})")
      endif()
    endif()
    if(id MATCHES "^c_")
      if(NOT res MATCHES "compaction state 0")
        fail("${spec} on ${fx}: the compaction is not on in this start (${OUT}/${name}.txt)")
      endif()
      if(NOT res MATCHES "compaction [^\n]*: planned ([0-9]+), of the kind ([0-9]+), compacted ([0-9]+) [^\n]*expected ([0-9]+): the filter's set")
        fail("${spec} on ${fx}: the draws compacted are not the filter's set (${OUT}/${name}.txt)")
      else()
        set(planned ${CMAKE_MATCH_1})
        set(took ${CMAKE_MATCH_3})
        set(t_${fx}_${id} ${took})
        set(p_${fx} ${planned})
        message(STATUS "${spec} on ${fx}: planned ${planned}, of the kind ${CMAKE_MATCH_2}, compacted ${took}")
        # a filter proves something only where it takes a part: some, not all
        if(took GREATER 0 AND took LESS planned)
          list(APPEND proper "${id}")
        endif()
        if(id STREQUAL "c_one" AND NOT took EQUAL 1)
          fail("${spec} on ${fx}: the passing shape compacted ${took} draws, not 1")
        endif()
        # the lists made, none drawn: the plan's work alone
        if(id STREQUAL "c_none" AND (NOT took EQUAL 0 OR planned EQUAL 0))
          fail("${spec} on ${fx}: the lists-alone step compacted ${took} of ${planned} (want 0 of some)")
        endif()
        if(id STREQUAL "c_all" AND (took EQUAL 0 OR NOT took EQUAL planned))
          fail("${spec} on ${fx}: every draw's filter compacted ${took} of ${planned}")
        endif()
      endif()
    endif()
  endforeach()
  # a frame where the twins take no pass says why, per frame (the device's
  # answer "the twins take no draw here"): fx-mali-frame's passes all keep
  # an alpha test (its blank-rule textures)
  run(ab_nodiscard_none "step:ab_nodiscard" "${mali};${g2c}" res "${d_fx-mali-frame}" 1)
  if(NOT res STREQUAL "SKIP" AND
     NOT res MATCHES "step ab_nodiscard: the fixture: not run on this frame: [1-9][0-9]* passes refused for alpha \\(")
    fail("ab_nodiscard on fx-mali-frame: no per-frame refusal line (${OUT}/ab_nodiscard_none.txt)")
  endif()
  # the filters are partitions of the planned draws, on every frame (the
  # same frame plans alike in every start): each pair sums to every draw,
  # and the two halves to their parent's first 7
  foreach(f IN LISTS cmpFrames)
    if(NOT DEFINED p_${f})
      fail("${f}: no compaction count read")
      continue()
    endif()
    foreach(pair "c_aligned;c_unaligned" "c_list0;c_other" "c_low;c_high")
      list(GET pair 0 a)
      list(GET pair 1 b)
      if(NOT DEFINED t_${f}_${a} OR NOT DEFINED t_${f}_${b} OR NOT DEFINED t_${f}_c_all)
        fail("${f}: ${a} or ${b} or c_all not counted")
        continue()
      endif()
      math(EXPR sum "${t_${f}_${a}} + ${t_${f}_${b}}")
      if(NOT sum EQUAL t_${f}_c_all)
        fail("${f}: ${a} ${t_${f}_${a}} + ${b} ${t_${f}_${b}} is not every draw's ${t_${f}_c_all}")
      endif()
    endforeach()
    set(seven 7)
    if(p_${f} LESS 7)
      set(seven ${p_${f}})
    endif()
    math(EXPR halves "${t_${f}_c_half1} + ${t_${f}_c_half2}")
    if(NOT halves EQUAL seven)
      fail("${f}: the halves [0, 3) and [3, 7) compacted ${halves}, not their parent's ${seven}")
    endif()
  endforeach()
  # each splitting filter a non-empty proper part on at least one frame
  foreach(id c_aligned c_unaligned c_list0 c_other c_low c_high c_half1 c_half2)
    list(FIND proper "${id}" at)
    if(at LESS 0)
      fail("${id}: on no frame did it compact a non-empty part of the planned draws (untested)")
    endif()
  endforeach()
elseif(MODE STREQUAL "crumbs")
  set(envs ${mali} ${g2})
  run(crumbs "crumbs" "${envs}" res)
  if(res STREQUAL "SKIP")
    return()
  endif()
  if(VALIDATE AND res MATCHES "VK_LAYER_KHRONOS_validation not installed")
    message(FATAL_ERROR "rd_diag179_crumbs: the validation layer did not load: the cell proves nothing")
  endif()
  if(NOT res MATCHES "crumbs: armed 1, ([1-9][0-9]*) fills recorded, [^\n]*the words name the last pass")
    fail("the breadcrumbs: no fill or the words do not name the last pass (${OUT}/crumbs.txt)")
  endif()
  if(NOT res MATCHES "after the faked loss \\(a post refused\\): the graphics chip began pass #[1-9]")
    fail("the breadcrumbs after the faked loss name no pass (${OUT}/crumbs.txt)")
  endif()
  if(VALIDATE)
    string(REGEX MATCHALL "rhi_vk validation error: [^\n]*" errs "${res}")
    list(LENGTH errs n)
    if(n GREATER 0)
      fail("the breadcrumbs under synchronisation validation: ${n} validation errors (${OUT}/crumbs.txt)")
    endif()
  endif()
elseif(MODE STREQUAL "blank")
  # the first screen's check by the phone's read (the DISPLAY target): the
  # build's marker seen, its absence found, failed reads not checked; the
  # run goes on in every case (window_diag179.c blank_check)
  run(blank "blank" "${mali}" res)
  if(res STREQUAL "SKIP")
    return()
  endif()
  if(NOT res MATCHES "diag179 blank: the reads made and made \\([1-9][0-9]*x[1-9][0-9]*\\); with the marker seen: the run goes on; the marker planted away missing: the warning, the run goes on; the failed reads not checked: the run goes on")
    fail("the first screen's check: the marker not seen, its absence not found, or the failed reads not decided as they must be (${OUT}/blank.txt)")
  endif()
elseif(MODE STREQUAL "live")
  set(args ${args} --render-thread on)
  run(live "live:200" "${mali};${g2};ICO_RD_SUBMIT_THREAD=1" res)
  if(res STREQUAL "SKIP")
    return()
  endif()
  if(NOT res MATCHES "live: 200 pictures posted of 200, [^\n]*toggles: one at a time in force at ([1-9][0-9]*), not at ([1-9][0-9]*)[^\n]*no deadlock")
    fail("the live toggles: not both orders in force, or not every picture posted (${OUT}/live.txt)")
  endif()
  # two at a time is the release's own form: the ahead order not held off
  # for one at a time there, held with it, the start's own after
  if(NOT res MATCHES "the ahead order: open at ([1-9][0-9]*) of the two-at-a-time toggles \\(held at 0\\), held at ([1-9][0-9]*) of the one-at-a-time toggles \\(open at 0\\); at the start (-?[0-9]+), after (-?[0-9]+)")
    fail("the live phase's two at a time does not open the ahead order (${OUT}/live.txt)")
  elseif(NOT CMAKE_MATCH_3 STREQUAL CMAKE_MATCH_4)
    fail("the ahead order not the start's own after the live phase (${CMAKE_MATCH_3} then ${CMAKE_MATCH_4})")
  endif()
elseif(MODE STREQUAL "seq")
  set(dir "${OUT}/run")
  file(MAKE_DIRECTORY "${dir}")
  set(plant "scopes_narrow=loss,cut_skip=kill,occlusion=differ,c_aligned=loss,ab_fastps=noforce")
  set(starts 0)
  set(done FALSE)
  set(log "")
  set(gates 0)
  set(killed "")
  set(stage2 FALSE)
  while(NOT done AND starts LESS 40)
    math(EXPR starts "${starts} + 1")
    execute_process(COMMAND "${SEQENV}" "${dir}" RESULT_VARIABLE rc OUTPUT_VARIABLE envOut)
    if(NOT rc EQUAL 0)
      message(FATAL_ERROR "the start ${starts}: diag179_seq_env exited ${rc}")
    endif()
    # a start with nothing left ("finished") is the end screen's: the tool
    # still runs, as the window does, and writes the answers
    set(envs ${mali} ICO_D179_PLANT=${plant} ICO_RD_WHY_FAKE=state ICO_GPU_ROBUST=1
             ICO_VK_FAKE_SCOPES=wide)
    set(unsets "")
    string(REPLACE "\n" ";" envLines "${envOut}")
    foreach(l IN LISTS envLines)
      if(l MATCHES "^set ([A-Z0-9_]+) ?(.*)$")
        list(APPEND envs "${CMAKE_MATCH_1}=${CMAKE_MATCH_2}")
      elseif(l MATCHES "^unset ([A-Z0-9_]+)$")
        list(APPEND unsets "--unset=${CMAKE_MATCH_1}")
      endif()
    endforeach()
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${unsets} ${envs} "${TOOL}" "${dump}"
                            "${OUT}/s${starts}.png" ${args} --game-selftests
                            --diag179 "seq:${dir}"
                    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(rc EQUAL 77)
      message(STATUS "SKIP: no device: ${err}")
      return()
    endif()
    file(WRITE "${OUT}/s${starts}.txt" "${envOut}\n${out}\n--- stderr ---\n${err}")
    string(APPEND log "start ${starts}: exit ${rc}: ${envOut}\n")
    # the start after a death without its end asks first, naming the step
    # (the stopped-unexpectedly screen); after a loss it goes on unasked
    if(NOT killed STREQUAL "")
      if(NOT envOut MATCHES "(^|\n)ask ${killed}\n")
        fail("the start after the kill inside ${killed} did not ask first (${OUT}/s${starts}.txt)")
      endif()
    elseif(envOut MATCHES "(^|\n)ask ")
      fail("a start asked after a start that reached its end (${OUT}/s${starts}.txt)")
    endif()
    set(killed "")
    # stage 2 begins only once stage 1's results were shared: the gate
    # once, at the first start past stage 1's parts (groups 0 and 1: the
    # safe base, the lean pre-pass)
    if(envOut MATCHES "(^|\n)gate\n")
      math(EXPR gates "${gates} + 1")
      if(stage2 OR envOut MATCHES "group [01] ")
        fail("the share gate not at stage 2's first start (${OUT}/s${starts}.txt)")
      endif()
    endif()
    if(envOut MATCHES "(^|\n)group ([0-9]+) ")
      if(NOT CMAKE_MATCH_2 STREQUAL "0" AND NOT CMAKE_MATCH_2 STREQUAL "1")
        if(NOT stage2 AND NOT envOut MATCHES "(^|\n)gate\n")
          fail("a stage 2 part began without the share gate (${OUT}/s${starts}.txt)")
        endif()
        set(stage2 TRUE)
      endif()
    endif()
    # every step's answer on the disc at once: a start killed inside a step
    # leaves the results naming it
    # (two ifs: a MATCHES that fails in one if() clears CMAKE_MATCH_1 of
    # the other, even after it matched)
    set(killedNow "")
    if(out MATCHES "diag179 seq: the planted kill inside ([a-z_0-9]+)")
      set(killedNow "${CMAKE_MATCH_1}")
    elseif(out MATCHES "diag179 seq: dry run: ([a-z_0-9]+): the process ends itself")
      set(killedNow "${CMAKE_MATCH_1}")
    endif()
    if(NOT killedNow STREQUAL "")
      set(killed "${killedNow}")
      if(NOT EXISTS "${dir}/diag179-results.txt")
        fail("no results file after the kill inside ${killed}")
      else()
        file(READ "${dir}/diag179-results.txt" now)
        if(NOT now MATCHES "about to run ${killed} ")
          fail("the results after the kill do not name ${killed} (${dir}/diag179-results.txt)")
        endif()
      endif()
    endif()
    if(out MATCHES "diag179 seq: finished \\(the results written: yes\\)")
      set(done TRUE)
    elseif(out MATCHES "diag179 seq: finished")
      fail("the run ended without its results written (${OUT}/s${starts}.txt)")
      set(done TRUE)
    endif()
  endwhile()
  file(WRITE "${OUT}/starts.txt" "${log}")
  if(NOT gates EQUAL 1)
    fail("the share gate came ${gates} times, not once (${OUT}/starts.txt)")
  endif()
  if(NOT done)
    message(FATAL_ERROR "the run did not finish in ${starts} starts (${OUT}/starts.txt)")
  endif()
  if(NOT EXISTS "${dir}/diag179-results.txt")
    message(FATAL_ERROR "no results file (${dir})")
  endif()
  file(READ "${dir}/diag179-results.txt" r)
  set(dryWants "")
  list(APPEND dryWants
    "  cut_skip \\([^\n]*\\): the app ended during it \\(the device was lost, the graphics chip hung or the app was closed\\): the fixture, the step's replays")
  if(DRY)
    list(APPEND dryWants
      "\\(dry run\\) the loss recovery:\n"
      "  dry run: dry_fake_loss: lost the device: lost the device on picture 1 of 1; the graphics chip began pass #[1-9]"
      "  dry run: dry_kill: lost the device: the app ended during it")
  endif()
  foreach(want ${dryWants}
      "\\(a\\) what loses the device and where:\n"
      "  scopes_narrow \\([^\n]*\\): lost the device in the run without the breadcrumbs \\(the true timing\\): lost the device on picture 1 of 1; no breadcrumb \\(the run without them: the true timing\\)[^\n]*; the run with the breadcrumbs \\(a different timing\\): lost the device on picture 1 of 1; the graphics chip began pass #[1-9]"
      "  c_aligned \\([^\n]*\\): lost the device"
      "  the answer: the index compaction loses the device with the draws whose smallest drawn index value is a multiple of 4 compacted"
      "\\(b\\) what changes the picture and why:\n  occlusion \\([^\n]*\\): differs on 1 of 1 pictures"
      "\\(c\\) what each switch costs or saves"
      "\\(d\\) pacing[^\n]*\n  live_base \\([^\n]*\n  live_orig_one \\([^\n]*\\): [0-9.]+ pictures a second over [0-9.]+ s \\([1-9][0-9]* pictures"
      "  ab_fastps: not applicable: the switch did not take effect: in force at 0 of [1-9][0-9]* replays"
      "  ab_nd_camera: not applicable: not run: refused by its start-up test: the clipper check: not clean"
      "\\(e\\) the vertex against the pixel cost:\n"
      "[0-9.]+ ms a picture with the vertex pre-pass, [0-9.]+ without")
    if(NOT r MATCHES "${want}")
      fail("the results lack: ${want} (${dir}/diag179-results.txt)")
    endif()
  endforeach()
  # G4, the release's own start (the twins' test with the compaction): ran
  file(READ "${dir}/progress.txt" prog)
  if(NOT prog MATCHES "\nstep g4_start [23] ")
    fail("the start of v0.11.16 itself (g4_start) neither done nor lost (${dir}/progress.txt)")
  endif()
  if(r MATCHES "  cut_carry [^\n]*lost" OR r MATCHES "  passes [^\n]*lost")
    fail("a step not planted is lost (${dir}/diag179-results.txt)")
  endif()
  message(STATUS "rd_diag179_seq: ${starts} starts")
else()
  message(FATAL_ERROR "MODE ${MODE}?")
endif()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_diag179 ${MODE}: ${failures} failures")
endif()
