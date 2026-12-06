# rd_native_modes: the native draw (port/render/rd_native.h, ICO_RD_NATIVE_DRAW=1)
# against the reference path (=count) in the modes rd_native_ab's single
# replays do not draw, every target held to the native draw's gate
# (rd_native.h RD_NATIVE_GATE_*: the shown targets with no wide pixel, the
# work targets with the wide allowance; tools/png_dirs_diff.py --gate) under
# the Arm fakes, the record by compute dispatches:
#   interp  in-between pictures (rd_interp.c rd__interp_frame: the blended
#           VuCBs, bones, grid streams and scratch meshes the presenter
#           builds between two ticks) of the two-tick fixture pairs
#           (fx-gate-prev then fx-gate, fx-adreno-prev then fx-adreno) at
#           alpha 0.25 and 0.75 (rd_replay_tool --interp T PREV);
#   blur    the motion blur after the tick before (--prev PREV): Original
#           (the previous picture, DISPLAY_HELD) and Smooth (its
#           accumulator, --motion-blur smooth);
#   vel     the velocity pass on (ICO_RD_VELOCITY=1, as the upscaler turns it
#           on: rd_velocity.c), after the tick before;
#   scale   the Enhanced preset at 2x (--enhanced --resolution 2x) and
#           Full pixel (--full-pixel) on fx-mali-17008;
#   nodual  under the Mali-G52's blend (ICO_VK_FAKE_NO_DUAL=1): fx-gate's
#           in-between picture at 0.5 and its motion blur Original and
#           Smooth, fx-mali-17008 at 4:3 and at Enhanced 2x;
#   uber    GS state as shader data (ICO_RD_UBER=on) on fx-mali-17008,
#           fx-gate and fx-adreno: no late refusal, the textured TEXA passes
#           through vu_texa_np_ps_dstatt printed.
# The glow is drawn in every run (fx-adreno's chain of lamps: lists/
# glow_hold.txt).  For each run both paths' targets (--pass-dump, and
# PRESENT through --present) within the gate; the native run drew at least
# one native draw and refused none late (the line's "| 0 late refusals").
# No device (77): SKIP.
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<dir>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DHEADER=<rd_native.h>
# -DPYTHON=<python3> -DDIFF=<tools/png_dirs_diff.py> -DOUT=<a folder>
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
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
    message(FATAL_ERROR "rd_native_modes: ${HEADER} has no RD_NATIVE_GATE_${word}")
  endif()
  list(APPEND gate "${v}")
endforeach()
# no start-up check of the table (ICO_RD_CHECKS_ONLY=none: the native draw's check is bracketed
# outside it and runs, the volumes' entry's is the tool's own; the others cost about 25 s a run
# and leave their units off in both arms alike)
set(env ICO_VK_FAKE_LIMITS=mali ICO_VK_FAKE_VENDOR=0x13B5 ICO_RD_VU_RECORD=compute
        ICO_RD_VOLUME_FS=1 ICO_RD_CHECKS_ONLY=none)
foreach(fx fx-gate fx-gate-prev fx-adreno fx-adreno-prev fx-mali-17008)
  rd_fixture_expand(${fx} "${OUT}/fixtures" dump_${fx})
endforeach()
set(failures 0)
set(index 0)

# one comparison: NAME, the fixture, the extra env words (";"-joined, or
# "-"), the tool's extra arguments
macro(native_mode name fx words)
  math(EXPR index "${index} + 1")
  set(args ${ARGN})
  set(extra "")
  if(NOT "${words}" STREQUAL "-")
    set(extra ${words})
  endif()
  set(dirA "${OUT}/${index}-${name}-reference")
  set(dirB "${OUT}/${index}-${name}-native")
  set(skip FALSE)
  foreach(side A B)
    if(side STREQUAL "A")
      set(word ICO_RD_NATIVE_DRAW=count)
    else()
      set(word ICO_RD_NATIVE_DRAW=1)
    endif()
    file(REMOVE_RECURSE "${dir${side}}")
    file(MAKE_DIRECTORY "${dir${side}}")
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${env} ${extra} ${word} "${TOOL}"
                            "${dump_${fx}}" - --pass-dump "${dir${side}}" --present 960x720
                            --stats ${args}
                    RESULT_VARIABLE rc OUTPUT_VARIABLE o ERROR_VARIABLE e)
    string(REPLACE ";" "," all${side} "${o}\n${e}")
    file(WRITE "${OUT}/${index}-${name}-${side}.log" "${all${side}}")
    if(rc EQUAL 77)
      message(STATUS "SKIP: no device: ${e}")
      return()
    endif()
    if(NOT rc EQUAL 0)
      message(SEND_ERROR "rd_native_modes: ${name}: the ${side} run exited ${rc}: ${OUT}/${index}-${name}-${side}.log")
      math(EXPR failures "${failures} + 1")
      set(skip TRUE)
    endif()
  endforeach()
  if(NOT skip)
    set(drawn 0)
    if(allB MATCHES "native draw: on: ([0-9]+) draws of mesh commands")
      set(drawn "${CMAKE_MATCH_1}")
    endif()
    if(drawn LESS 1)
      message(SEND_ERROR "rd_native_modes: ${name}: the native run drew no native draw")
      math(EXPR failures "${failures} + 1")
    endif()
    if(NOT allB MATCHES "native draw: on: [^\n]*\\| 0 late refusals \\(")
      message(SEND_ERROR "rd_native_modes: ${name}: a late refusal (or no late part on the line)")
      math(EXPR failures "${failures} + 1")
    endif()
    set(cov "?")
    if(allB MATCHES "native draw: on: [^\n]*\\| (kept on the reference path:[^|\n]*)")
      set(cov "${CMAKE_MATCH_1}")
    endif()
    execute_process(COMMAND "${PYTHON}" -I "${DIFF}" --gate ${gate} "${dirA}" "${dirB}"
                    RESULT_VARIABLE held OUTPUT_VARIABLE diff ERROR_VARIABLE derr)
    string(REGEX MATCH "png_dirs_diff: gate [^\n]*" diffLine "${diff}")
    message(STATUS "rd_native_modes: ${name} (${fx} ${args}): ${drawn} native draws, ${cov} | ${diffLine}\n${diff}")
    if(NOT held EQUAL 0)
      message(SEND_ERROR "rd_native_modes: ${name}: the pictures fail the gate (${gate}):\n${diff}${derr}")
      math(EXPR failures "${failures} + 1")
    else()
      file(REMOVE_RECURSE "${dirA}" "${dirB}")
    endif()
  endif()
endmacro()

foreach(pair "fx-gate;fx-gate-prev" "fx-adreno;fx-adreno-prev")
  list(GET pair 0 cur)
  list(GET pair 1 prev)
  # two alphas a pair, either side of the middle (0.5 is fx-gate's under the
  # Mali-G52's blend below)
  foreach(t 0.25 0.75)
    native_mode(interp-${cur}-${t} ${cur} - --interp ${t} "${dump_${prev}}")
  endforeach()
  native_mode(blur-original-${cur} ${cur} - --prev "${dump_${prev}}")
  native_mode(blur-smooth-${cur} ${cur} - --prev "${dump_${prev}}" --motion-blur smooth)
  native_mode(velocity-${cur} ${cur} "ICO_RD_VELOCITY=1" --prev "${dump_${prev}}")
endforeach()
# one scale above 1x (2x) and one fractional (Full pixel): the native draw's
# vertices are the same at every scale, the rasteriser's arithmetic per pixel
native_mode(enhanced-2x fx-mali-17008 - --enhanced --resolution 2x --aspect 21:9)
native_mode(full-pixel fx-mali-17008 - --full-pixel --aspect 21:9)
# the same modes under the Mali-G52's blend (ICO_VK_FAKE_NO_DUAL=1: no
# dual-source blending, each blended pass its colour pass and alpha pass,
# as the reporter's phone): fx-gate's in-between picture and its motion blur
# Original and Smooth, fx-mali-17008 at 4:3 (the Original preset at 1x)
native_mode(nodual-interp-fx-gate-0.5 fx-gate "ICO_VK_FAKE_NO_DUAL=1" --interp 0.5
            "${dump_fx-gate-prev}")
native_mode(nodual-blur-original-fx-gate fx-gate "ICO_VK_FAKE_NO_DUAL=1" --prev
            "${dump_fx-gate-prev}")
native_mode(nodual-blur-smooth-fx-gate fx-gate "ICO_VK_FAKE_NO_DUAL=1" --prev
            "${dump_fx-gate-prev}" --motion-blur smooth)
native_mode(nodual-4x3-fx-mali-17008 fx-mali-17008 "ICO_VK_FAKE_NO_DUAL=1" --aspect 4:3)
native_mode(nodual-enhanced-2x fx-mali-17008 "ICO_VK_FAKE_NO_DUAL=1" --enhanced --resolution 2x
            --aspect 21:9)
# GS state as shader data (ICO_RD_UBER=on, rd_uber.c: lavapipe orders the
# colour read, rd_blend_selftest_uber): the native keys keep the reference
# pass's attachment read, through vu_np_ps_dstatt and vu_texa_np_ps_dstatt
# (second review M1: the latter was built and never loaded, so every
# textured TEXA pass refused late); both runs under it, the attachment read
# on, no late refusal (the macro's), the textured TEXA passes drawn natively
# through the read printed (the line's "(N textured TEXA)")
set(uberTexa 0)
# (each at its dump's own aspect: fx-gate was drawn at 2.189 and fx-adreno
# at 1.5, which the tool refuses to show at 21:9)
foreach(fx fx-mali-17008 fx-gate fx-adreno)
  set(uberView "")
  if(fx STREQUAL "fx-mali-17008")
    set(uberView --aspect 21:9)
  endif()
  native_mode(uber-${fx} ${fx} "ICO_RD_UBER=on" ${uberView})
  if(NOT allB MATCHES "GS state as shader data: on")
    message(SEND_ERROR "rd_native_modes: uber-${fx}: GS state as shader data is not on")
    math(EXPR failures "${failures} + 1")
  endif()
  if(allB MATCHES "native passes through the attachment read \\(([0-9]+) textured TEXA\\)")
    math(EXPR uberTexa "${uberTexa} + ${CMAKE_MATCH_1}")
  endif()
endforeach()
# (printed, not required: the refused run measured 0 on fx-mali-17008, and
# no list names a fixture known to draw a textured TEXA pass; the late
# refusals' 0 is the requirement)
message(STATUS "rd_native_modes: GS state as shader data: ${uberTexa} textured TEXA native passes through the attachment read")

math(EXPR failures "${failures} + ${RDFX_FAILURES}")
if(failures GREATER 0)
  message(FATAL_ERROR "rd_native_modes: ${failures} failures")
endif()
message(STATUS "rd_native_modes: ${index} comparisons, every picture within the gate (${gate})")
