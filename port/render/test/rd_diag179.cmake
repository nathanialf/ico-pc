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
rd_fixture_list("${LIST}" fxNames)
list(GET fxNames 0 fx)
rd_fixture_expand(${fx} "${OUT}/fixtures" dump)
set(args --enhanced --resolution 2364x1080 --full-height --full-pixel --present 2364x1080)
# the Mali-G52's limits and features (issue 179's recipe: no dual-source
# blend, no dynamic state, no vertex stores, the compute record)
set(mali ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_VK_FAKE_NO_DUAL=1
         ICO_VK_FAKE_NO_DYNAMIC=1 ICO_VK_FAKE_NO_VERTEX_STORES=1)
# the parts' settings (diag179_plan.c ico_d179_group_env), as env words
set(g1 ICO_RD_AB=off ICO_LOSS_ROW=1 ICO_RD_VU_COMPACT=0 ICO_RD_VU_ZERO=0 ICO_RD_VU_NODISCARD=0
       ICO_RD_VU_FASTPS=0 ICO_RD_ONEPASS=0 ICO_GPU_ROBUST=1)
set(g2 ICO_RD_AB=off ICO_LOSS_ROW= ICO_RD_VU_RECORD=compute ICO_RD_VU_COMPACT=0
       ICO_RD_ONEPASS=plain ICO_GPU_ROBUST=1)
set(g2b ICO_RD_AB=off ICO_LOSS_ROW= ICO_RD_VU_RECORD=compute ICO_RD_VU_COMPACT=0
        ICO_RD_ONEPASS=full ICO_RD_VU_FLAT0=0 ICO_GPU_ROBUST=1)
set(g3 ICO_RD_AB=off ICO_LOSS_ROW= ICO_RD_VU_RECORD=compute ICO_RD_VU_COMPACT_ARM=form
       ICO_RD_VU_ZERO=0 ICO_RD_VU_NODISCARD=0 ICO_RD_VU_FASTPS=0 ICO_RD_ONEPASS=0
       ICO_GPU_ROBUST=1)
set(failures 0)

function(run name spec envs outVar)
  execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${envs} "${TOOL}" "${dump}"
                          "${OUT}/${name}.png" ${args} --game-selftests --diag179 "${spec}"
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
  # step id, the part's settings, exact (1: differing 0 required)
  set(cells "passes|g1|1" "occlusion|g1|1" "cut_carry|g1|1" "cut_skip|g1|1" "cut_last|g1|1"
            "scopes_narrow|g1w|1" "ab_zero|g2|1" "ab_nodiscard|g2|1" "ab_nd_camera|g2|1"
            "ab_fastps|g2|1" "ab_onepass|g2|1" "base_self3|g2b|1" "ab_onepass_full|g2b|0"
            "c_one|g3|1" "c_aligned|g3|1" "c_unaligned|g3|1" "c_list0|g3|1" "c_other|g3|1"
            "c_low|g3|1" "c_high|g3|1" "c_all|g3|1" "c_half1:0:3|g3|1" "c_half2:3:7|g3|1")
  set(g1w ${g1} ICO_VK_FAKE_SCOPES=wide)
  foreach(cell IN LISTS cells)
    string(REPLACE "|" ";" parts "${cell}")
    list(GET parts 0 spec)
    list(GET parts 1 grp)
    list(GET parts 2 exact)
    string(REGEX REPLACE ":.*" "" id "${spec}")
    string(REPLACE ":" "_" name "${spec}")
    run(${name} "step:${spec}" "${mali};${${grp}}" res)
    if(res STREQUAL "SKIP")
      return()
    endif()
    if(NOT res MATCHES "^0\n")
      fail("${spec}: the tool failed (${OUT}/${name}.txt)")
      continue()
    endif()
    if(NOT res MATCHES "diag179 tool: step ${id}: done; variants ([0-9]+) \\(([^)]*)\\), pictures compared ([0-9]+), differing ([0-9]+)[^\n]*the switch in force at ([0-9]+) of ([0-9]+) replays")
      fail("${spec}: no step line (${OUT}/${name}.txt)")
      continue()
    endif()
    set(variants ${CMAKE_MATCH_1})
    set(compared ${CMAKE_MATCH_3})
    set(differing ${CMAKE_MATCH_4})
    set(inForce ${CMAKE_MATCH_5})
    if(id STREQUAL "base_self3")
      # the baseline against itself with every corner read (the flat
      # outputs off at the start)
      message(STATUS "${spec}: every corner read: the base against itself ${differing} of ${compared}")
      if(NOT differing EQUAL 0)
        fail("${spec}: the base does not reproduce itself (${differing} of ${compared})")
      endif()
      continue()
    endif()
    if(NOT variants EQUAL 2)
      fail("${spec}: the switch does not apply on the fixture (${OUT}/${name}.txt)")
      continue()
    endif()
    if(inForce EQUAL 0)
      fail("${spec}: the switch never in force between the replays")
    endif()
    if(exact AND NOT differing EQUAL 0)
      fail("${spec}: ${differing} of ${compared} pictures differ from the base")
    elseif(NOT exact)
      message(STATUS "${spec}: lavapipe shows ${differing} of ${compared} pictures differing")
    endif()
    if(id MATCHES "^ab_")
      if(NOT res MATCHES "the subject changed something in ([1-9][0-9]*) replays")
        fail("${spec}: the forced subject changed nothing in a replay")
      endif()
    endif()
    if(id MATCHES "^c_")
      if(NOT res MATCHES "compaction state 0")
        fail("${spec}: the compaction is not on in this start (${OUT}/${name}.txt)")
      endif()
      if(NOT res MATCHES "compaction [^\n]*: planned ([0-9]+), of the kind ([0-9]+), compacted ([0-9]+) [^\n]*expected ([0-9]+): the filter's set")
        fail("${spec}: the draws compacted are not the filter's set (${OUT}/${name}.txt)")
      else()
        message(STATUS "${spec}: planned ${CMAKE_MATCH_1}, of the kind ${CMAKE_MATCH_2}, compacted ${CMAKE_MATCH_3}")
        if(id STREQUAL "c_all" AND CMAKE_MATCH_3 EQUAL 0)
          fail("${spec}: every draw's filter compacted none: the fixture plans no draw")
        endif()
      endif()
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
elseif(MODE STREQUAL "live")
  set(args ${args} --render-thread on)
  run(live "live:200" "${mali};${g2};ICO_RD_SUBMIT_THREAD=1" res)
  if(res STREQUAL "SKIP")
    return()
  endif()
  if(NOT res MATCHES "live: 200 pictures posted of 200, [^\n]*toggles: one at a time in force at ([1-9][0-9]*), not at ([1-9][0-9]*)[^\n]*no deadlock")
    fail("the live toggles: not both orders in force, or not every picture posted (${OUT}/live.txt)")
  endif()
elseif(MODE STREQUAL "seq")
  set(dir "${OUT}/run")
  file(MAKE_DIRECTORY "${dir}")
  set(plant "scopes_narrow=loss,cut_skip=kill,occlusion=differ,c_aligned=loss")
  set(starts 0)
  set(done FALSE)
  set(log "")
  while(NOT done AND starts LESS 40)
    math(EXPR starts "${starts} + 1")
    execute_process(COMMAND "${SEQENV}" "${dir}" RESULT_VARIABLE rc OUTPUT_VARIABLE envOut)
    if(NOT rc EQUAL 0)
      message(FATAL_ERROR "the start ${starts}: diag179_seq_env exited ${rc}")
    endif()
    if(envOut MATCHES "^finished")
      set(done TRUE)
      break()
    endif()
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
    if(out MATCHES "diag179 seq: finished")
      set(done TRUE)
    endif()
  endwhile()
  file(WRITE "${OUT}/starts.txt" "${log}")
  if(NOT done)
    message(FATAL_ERROR "the run did not finish in ${starts} starts (${OUT}/starts.txt)")
  endif()
  if(NOT EXISTS "${dir}/diag179-results.txt")
    message(FATAL_ERROR "no results file (${dir})")
  endif()
  file(READ "${dir}/diag179-results.txt" r)
  foreach(want
      "\\(a\\) what loses the device and where:\n"
      "  scopes_narrow \\([^\n]*\\): lost the device on picture 1 of 1; the graphics chip began pass #[1-9]"
      "  cut_skip \\([^\n]*\\): the app ended during it \\(the device was lost, the graphics chip hung or the app was closed\\): the fixture, the step's replays"
      "  c_aligned \\([^\n]*\\): lost the device"
      "  the answer: the index compaction loses the device with the draws whose first index value is a multiple of 4 compacted"
      "\\(b\\) what changes the picture and why:\n  occlusion \\([^\n]*\\): differs on 1 of 1 pictures"
      "\\(c\\) what each switch costs or saves"
      "\\(d\\) pacing[^\n]*\n  live_orig_one \\([^\n]*\\): [0-9.]+ pictures a second"
      "\\(e\\) the vertex against the pixel cost:\n"
      "[0-9.]+ ms a picture with the vertex pre-pass, [0-9.]+ without")
    if(NOT r MATCHES "${want}")
      fail("the results lack: ${want} (${dir}/diag179-results.txt)")
    endif()
  endforeach()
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
