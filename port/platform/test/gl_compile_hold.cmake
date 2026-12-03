# port/platform/test/gl_compile_hold.cmake: the gl_compile_hold_busy and
# gl_compile_hold_blocked tests (issue 233), run as
#   cmake -DICO_PC=<window-build ico_pc> -DISO=<disc image> -DDIR=<work folder>
#         -DMODE=busy|blocked [-DLVP=<lavapipe ICD json>] [-DXVFB=<xvfb-run>]
#         -P gl_compile_hold.cmake
# The window build of the program is copied into an empty folder (portable,
# as test/backend_switch.cmake) and started on Vulkan (lavapipe) in an X
# server of its own (xvfb-run, SDL's x11 video driver: the OpenGL compile
# thread's hidden window and its context are the real GLX ones, which SDL's
# offscreen driver does not make); [dev] backend_switch_test switches it to
# OpenGL (Mesa's llvmpipe) through Options > Graphics > Apply's own path,
# with ICO_GL_COMPILE_TEST_HOLD holding the compile of sprite_world_vs (the
# start-up set's second shader) on the compile thread before the driver's
# compile: watchdog = 60, so the GPU hang limit, the compile's limit without
# progress, is 30 s.
#  - busy: 40 s using the CPU (as a slow driver compiling): past the limit
#    in time, never without progress, so OpenGL starts: the hold's line, a
#    "compiling for" line past 30 s whose last progress is the compile
#    thread's CPU, the switch applied and kept, then back to Vulkan, no
#    "no progress" line;
#  - blocked: 50 s asleep (a driver that does not answer): abandoned at 30 s,
#    the switch failed and back on Vulkan (the box the player would see not
#    shown), the abandoned compile's return at about 50 s with its link
#    status, and its thread's context, window and library load released
#    (the "has ended" line, from the window's pump on Vulkan).
# Both: no WATCHDOG or CRASH block, the run to its last tick, exit 0.
# Without the disc image or xvfb-run the test is skipped.

cmake_policy(VERSION 3.10) # a -P script: every CMake reads it alike (tools/check_cmake_policy.py)
set(_name "gl_compile_hold_${MODE}")
if(NOT EXISTS "${ISO}")
    message("${_name}: skipped (no disc image at ${ISO})")
    return()
endif()
if(NOT XVFB)
    find_program(XVFB xvfb-run)
endif()
if(NOT XVFB)
    message("${_name}: skipped (no xvfb-run)")
    return()
endif()
if(MODE STREQUAL "busy")
    set(_hold "sprite_world_vs:busy:40000")
    set(_list "opengl,vulkan")
elseif(MODE STREQUAL "blocked")
    set(_hold "sprite_world_vs:blocked:50000")
    set(_list "opengl")
else()
    message(FATAL_ERROR "gl_compile_hold: MODE is busy or blocked, not \"${MODE}\"")
endif()

file(REMOVE_RECURSE "${DIR}")
file(MAKE_DIRECTORY "${DIR}")
file(COPY "${ICO_PC}" DESTINATION "${DIR}")
get_filename_component(_exe "${ICO_PC}" NAME)
file(WRITE "${DIR}/ico-pc.ini"
     "iso=${ISO}\nverify=0\nuse_iso=1\naudio=0\nticks=2400\nwatchdog=60\ntrace=0\n"
     "portable=1\ninput_record=0\nbackend=vulkan\nbackend_switch_test=${_list}\n")
set(_env "LIBGL_ALWAYS_SOFTWARE=1" "SDL_VIDEO_DRIVER=x11" "ICO_GL_COMPILE_TEST_HOLD=${_hold}")
if(LVP AND EXISTS "${LVP}")
    list(APPEND _env "VK_ICD_FILENAMES=${LVP}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E env ${_env} "${XVFB}" -a -s "-screen 0 1280x720x24"
                        "${DIR}/${_exe}"
                WORKING_DIRECTORY "${DIR}" TIMEOUT 1450
                RESULT_VARIABLE _rc OUTPUT_QUIET ERROR_QUIET)
set(_log "${DIR}/logs/ico-pc.log")
if(NOT EXISTS "${_log}")
    message(FATAL_ERROR "${_name}: no log (exit ${_rc})")
endif()
file(READ "${_log}" _text)

set(_want "rhi_gl: ICO_GL_COMPILE_TEST_HOLD: the compile of sprite_world_vs held"
          "rhi_gl: shaders: compiled on a thread of their own"
          "window: switch: vulkan -> opengl begins" "ico_pc: exit: ticks= reached")
set(_never "ico_pc: WATCHDOG" "ico_pc: CRASH")
if(MODE STREQUAL "busy")
    list(APPEND _want "window: backend switch test: vulkan -> opengl: applied and kept in"
         "window: backend switch test: opengl -> vulkan: applied and kept in"
         "window: backend switch test: done, 2 switches, 0 failed"
         "the last progress: the compile thread used the CPU")
    list(APPEND _never "rhi_gl: shader sprite_world_vs: no progress for" "FAILED (")
else()
    list(APPEND _want
         "window: backend switch test: vulkan -> opengl: FAILED (did not start; running vulkan)"
         "window: backend switch test: done, 1 switch, 1 failed"
         "window: backend switch test: the box not shown"
         "rhi_gl: shader sprite_world_vs: no progress for "
         "rhi_gl: the abandoned compile of sprite_world_vs returned after "
         "rhi_gl: the compile thread left in the compile of sprite_world_vs has ended")
endif()
set(_bad "")
foreach(_line ${_want})
    string(FIND "${_text}" "${_line}" _at)
    if(_at LESS 0)
        string(APPEND _bad "\n  no \"${_line}\" line")
    endif()
endforeach()
foreach(_line ${_never})
    string(FIND "${_text}" "${_line}" _at)
    if(NOT _at LESS 0)
        string(SUBSTRING "${_text}" ${_at} 200 _hit)
        string(REGEX REPLACE "\n.*" "" _hit "${_hit}")
        string(APPEND _bad "\n  ${_hit}")
    endif()
endforeach()
if(MODE STREQUAL "busy")
    # the compile went on past the limit (30 s): the CPU rule, not the time,
    # kept it
    if(NOT _text MATCHES "rhi_gl: shader sprite_world_vs: compiling for (3[1-9]|4[0-9])\\.[0-9] s")
        string(APPEND _bad "\n  no \"compiling for\" line past the 30 s limit")
    endif()
endif()
if(NOT _rc EQUAL 0)
    string(APPEND _bad "\n  exit ${_rc}")
endif()
if(_bad)
    message(FATAL_ERROR "${_name}: ${_bad}\n(log: ${_log})")
endif()
string(REGEX MATCHALL "rhi_gl: (the abandoned compile|the compile thread left)[^\n]*" _lines
       "${_text}")
message("${_name}: passed ${_lines}")
