# rd_gl42.cmake: the OpenGL backend held to a 4.2 driver (port/rhi/gl/
# gl_device.c: the 4.2 core context when 4.3 is refused, with every 4.3
# feature it uses from an extension; gl_glsl.c: the shaders' #version line;
# docs/port/BACKENDS.md, "OpenGL 4.2"), included from port/render/
# CMakeLists.txt after the OpenGL twins (a file of its own: that file is
# near the 256 KiB cap, tools/check_no_rom.sh).
#
# Mesa's llvmpipe offers OpenGL 4.5; MESA_GL_VERSION_OVERRIDE=4.2 with
# MESA_GLSL_VERSION_OVERRIDE=420 makes it a 4.2 driver that refuses the
# backend's 4.3 core request and #version 430 text, and keeps the
# extensions (Mesa offers them below their core version).  Every test here
# also sets ICO_GL_EXPECT_CONTEXT=4.2: the backend ends the process with
# exit code 3 unless the context it made is OpenGL 4.2 reached after the
# 4.3 request was refused, so a Mesa that ignored the override fails these
# tests instead of passing them on 4.5; and none takes its twin's skip
# switches (a skip here would be a run that proved nothing).
set(ICO_GL42_ENV "MESA_GL_VERSION_OVERRIDE=4.2" "MESA_GLSL_VERSION_OVERRIDE=420"
    "ICO_GL_EXPECT_CONTEXT=4.2")

# <name>_gl42 from <name>_gl (ico_rd_gl_twin): its command and environment
# with ICO_GL42_ENV, its own folder <build>/gl42 for the files it writes,
# its timeout, the labels gl and gl42
function(ico_rd_gl42_twin name)
    get_property(_cmd GLOBAL PROPERTY "ICO_TEST_COMMAND_${name}_gl")
    if(NOT _cmd)
        message(WARNING "ico: ${name}_gl is not a test, no 4.2 twin")
        return()
    endif()
    get_test_property(${name}_gl ENVIRONMENT _genv)
    list(APPEND _genv ${ICO_GL42_ENV})
    set(_bin "${CMAKE_CURRENT_BINARY_DIR}")
    get_property(_wd GLOBAL PROPERTY "ICO_TEST_WORKING_DIRECTORY_${name}_gl")
    if(NOT _wd)
        set(_wd "${_bin}/gl")
    endif()
    string(REPLACE "${_bin}/gl/" "${_bin}/gl42/" _wd "${_wd}/")
    string(REGEX REPLACE "/$" "" _wd "${_wd}")
    file(MAKE_DIRECTORY "${_wd}")
    set(_c)
    foreach(_a IN LISTS _cmd)
        # an argument in the twin's folder moves to this one's (a folder
        # the twin made is made here too)
        string(FIND "${_a}/" "${_bin}/gl/" _at)
        if(_at EQUAL 0)
            set(_dirArg FALSE)
            if(IS_DIRECTORY "${_a}")
                set(_dirArg TRUE)
            endif()
            string(REPLACE "${_bin}/gl/" "${_bin}/gl42/" _a "${_a}/")
            string(REGEX REPLACE "/$" "" _a "${_a}")
            if(_dirArg)
                file(MAKE_DIRECTORY "${_a}")
            endif()
        endif()
        list(APPEND _c "${_a}")
    endforeach()
    add_test(NAME ${name}_gl42 COMMAND ${_c} WORKING_DIRECTORY "${_wd}")
    set_tests_properties(${name}_gl42 PROPERTIES ENVIRONMENT "${_genv}")
    get_test_property(${name}_gl TIMEOUT _to)
    if(_to AND NOT _to STREQUAL "NOTFOUND")
        set_tests_properties(${name}_gl42 PROPERTIES TIMEOUT ${_to})
    endif()
    get_test_property(${name}_gl LABELS _labels)
    set_tests_properties(${name}_gl42 PROPERTIES LABELS "${_labels};gl42")
endfunction()

if(ICO_RUN_TESTS AND ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl)
    # rd_interp_gl42, rd_layout_gl42: the interpolation's and the layout's
    # cells on the 4.2 context (their pictures checked as on 4.3)
    foreach(_n rd_interp rd_layout)
        if(TEST ${_n}_gl)
            ico_rd_gl42_twin(${_n})
        endif()
    endforeach()
    # rd_gl42_ab (test/rd_gl42_ab.cmake): the fixtures of lists/gl42.txt
    # replayed on OpenGL at the driver's own version and held to 4.2, every
    # target byte for byte, each run's context line checked
    if(TARGET rd_replay_tool)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/gl42/ab")
        add_test(NAME rd_gl42_ab
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/gl42.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/gl42/ab"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_gl42_ab.cmake")
        set_tests_properties(rd_gl42_ab PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:" TIMEOUT 3600
                             LABELS "gl;gl42"
                             ENVIRONMENT "ICO_RHI_BACKEND=opengl;LIBGL_ALWAYS_SOFTWARE=1;SDL_VIDEO_DRIVER=offscreen")
    endif()
endif()
