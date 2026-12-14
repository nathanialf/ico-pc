# rd_gl43.cmake: the OpenGL backend on a 4.3 driver that lists no
# GL_ARB_buffer_storage (port/rhi/gl/gl_device.c gl_check_version: the
# buffers' CPU copies of gl_es_fall.c instead of a refused start;
# docs/port/BACKENDS.md, "OpenGL 4.3 without buffer storage"), included from
# port/render/CMakeLists.txt after the OpenGL twins.
#
# The driver stood in for is Mesa's virgl in a virtual machine whose host
# renders with OpenGL ES (ChromeOS's Linux environment): it offers a guest
# OpenGL 4.3 core at most, and persistent buffers only where the host can
# share their memory.  llvmpipe offers 4.5, where the storage is core:
# MESA_GL_VERSION_OVERRIDE=4.3 with MESA_GLSL_VERSION_OVERRIDE=430 makes the
# context and its GLSL 4.3 (the first request, not refused:
# ICO_GL_EXPECT_CONTEXT=4.3 ends the process with exit code 3 on anything
# else) and ICO_GL_FAKE_NO_EXT hides the extension from the backend's list,
# the one list the backend judges by.  Each twin runs through
# port/rhi/test/rhi_gles_fall_run.cmake: exit 0 (the twin's own picture
# checks, the same references as on 4.5) and the line that says a buffer's
# copy was sent; nothing skips.
set(ICO_GL43_ENV "MESA_GL_VERSION_OVERRIDE=4.3" "MESA_GLSL_VERSION_OVERRIDE=430"
    "ICO_GL_EXPECT_CONTEXT=4.3" "ICO_GL_FAKE_NO_EXT=GL_ARB_buffer_storage")

# <name>_gl43_buffer_copies from <name>_gl (ico_rd_gl_twin): its command and
# environment with ICO_GL43_ENV, its own folder <build>/gl43, three times
# its timeout, the labels gl and gl43
function(ico_rd_gl43_twin name)
    get_property(_cmd GLOBAL PROPERTY "ICO_TEST_COMMAND_${name}_gl")
    if(NOT _cmd)
        message(WARNING "ico: ${name}_gl is not a test, no 4.3 twin")
        return()
    endif()
    get_test_property(${name}_gl ENVIRONMENT _genv)
    list(APPEND _genv ${ICO_GL43_ENV})
    set(_bin "${CMAKE_CURRENT_BINARY_DIR}")
    get_property(_wd GLOBAL PROPERTY "ICO_TEST_WORKING_DIRECTORY_${name}_gl")
    if(NOT _wd)
        set(_wd "${_bin}/gl")
    endif()
    string(REPLACE "${_bin}/gl/" "${_bin}/gl43/" _wd "${_wd}/")
    string(REGEX REPLACE "/$" "" _wd "${_wd}")
    set(_dirs "${_wd}")
    set(_c)
    foreach(_a IN LISTS _cmd)
        string(FIND "${_a}/" "${_bin}/gl/" _at)
        if(_at EQUAL 0)
            set(_dirArg FALSE)
            if(IS_DIRECTORY "${_a}")
                set(_dirArg TRUE)
            endif()
            string(REPLACE "${_bin}/gl/" "${_bin}/gl43/" _a "${_a}/")
            string(REGEX REPLACE "/$" "" _a "${_a}")
            if(_dirArg)
                list(APPEND _dirs "${_a}")
            endif()
        endif()
        if(TARGET "${_a}")
            set(_a "$<TARGET_FILE:${_a}>")
        endif()
        list(APPEND _c "${_a}")
    endforeach()
    set(_t ${name}_gl43_buffer_copies)
    string(REPLACE ";" "$<SEMICOLON>" _cs "${_c}")
    string(REPLACE ";" "$<SEMICOLON>" _ms "${_dirs}")
    add_test(NAME ${_t}
             COMMAND "${CMAKE_COMMAND}" -DNAME=${_t} "-DCMD=${_cs}"
                     "-DREGEX=OpenGL replacement ran: the first written range sent from a buffer's copy"
                     "-DWD=${_wd}" "-DMKDIRS=${_ms}"
                     -P "${CMAKE_SOURCE_DIR}/port/rhi/test/rhi_gles_fall_run.cmake"
             WORKING_DIRECTORY "${_bin}")
    set_tests_properties(${_t} PROPERTIES ENVIRONMENT "${_genv}")
    get_test_property(${name}_gl TIMEOUT _to)
    if(NOT _to OR _to STREQUAL "NOTFOUND")
        set(_to 1500)
    endif()
    math(EXPR _to "${_to} * 3")
    get_test_property(${name}_gl LABELS _labels)
    set_tests_properties(${_t} PROPERTIES TIMEOUT ${_to} LABELS "${_labels};gl43")
endfunction()

if(ICO_RUN_TESTS AND ICO_RHI_OPENGL AND ICO_SHADERS_GLSL AND TARGET ico_rhi_opengl)
    # the layout's, the interpolation's and the fog's cells: uploads, the VU
    # stream and record, read-backs
    foreach(_n rd_layout rd_interp rd_fog)
        if(TEST ${_n}_gl)
            ico_rd_gl43_twin(${_n})
        endif()
    endforeach()
endif()
