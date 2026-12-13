# rd_flat_hw_gles_probe: the flat entry's failed self-test's probe (port/render/rd_flat_hw.c
# fhProbe) on OpenGL ES with the Adreno 640's fault faked on every sprite_ps draw
# (ICO_GL_FAKE_DUAL_LOST=sprite_ps, port/rhi/gl/gl_resource.c): one play fixture (fx-phone-4657)
# through rd_replay_tool --stats at Original 1x.  It asserts: the self-test fails by its bytes;
# the probe's four lines (the twins' arm first, every band with a depth, each arm twice, after a
# list not waited for), each with the arms apart, since the fake faults sprite_ps whatever the
# order, the pass or the draw's turn, and its verdict (not the first pass's: refused); the entry off with no draw by it; the dual-source audit's line naming the fragment module
# and the pass's depth.  No device: SKIP (77).
# -DTOOL=<rd_replay_tool> -DFIXTURE_TOOL=<rd_fixture_tool> -DFIXTURES=<the fixtures' folder>
# -DFIXTURE_HELPERS=<rd_fixture_helpers.cmake> -DOUT=<a folder>; the test's environment chooses
# OpenGL ES and sets the fake
cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
include("${FIXTURE_HELPERS}")
set(failures 0)
set(index fx-phone-4657)
rd_fixture_expand(${index} "${OUT}/fixtures" dump)
execute_process(COMMAND "${TOOL}" "${dump}" - --stats --aspect 4:3
                RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(rc EQUAL 77)
  message(STATUS "SKIP: no device: ${err}")
  return()
endif()
string(REPLACE ";" "," text "${out}\n${err}")
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "exit ${rc}:\n${out}\n${err}")
endif()
set(apart "bands 0 to 2 apart at [1-9][0-9]*, [1-9][0-9]* and [1-9][0-9]* texels")
foreach(re
        "flat: self-test failed at texel 0 "
        "flat: self-test probe, the twins' arm drawn first: ${apart}"
        "flat: self-test probe, every band with a depth attached: ${apart}"
        "flat: self-test probe, each arm drawn twice, the second read: ${apart}"
        "flat: self-test probe, after a list of its own not waited for: ${apart}"
        "flat: self-test probe: not the first pass's fault alone: the entry stays refused"
        "stats: flat hw off \\(self-test failed at texel[^\n]*\\): 0 untextured screen draws by sprite_flat_ps of [1-9]"
        "state audit: a dual-source blend's first draw [^\n]*its fragment module sprite_ps, its pass with(out)? a depth")
  if(NOT text MATCHES "${re}")
    message(SEND_ERROR "no line matching ${re}")
    math(EXPR failures "${failures} + 1")
  endif()
endforeach()
if(failures GREATER 0)
  message(FATAL_ERROR "rd_flat_hw_gles_probe: ${failures} failures; the output:\n${text}")
endif()
message(STATUS "rd_flat_hw_gles_probe: the failed self-test's four probe lines, each apart, refused")
