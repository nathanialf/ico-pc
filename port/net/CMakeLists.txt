# port/net: the port's one network path, HTTPS to RetroAchievements only
# (net.h, docs/port/RA.md "The network layer"). The program links it
# through port/ra's ico_ra_host, which makes a queue only once someone signs
# in or an account is kept.
#
# One backend per platform, each the system's own HTTPS: WinHTTP on Windows
# (winhttp.dll, mingw-w64's libwinhttp.a import library), the system's
# libcurl loaded at run time on Linux (dlopen: the program gains no NEEDED
# entry), HttpsURLConnection through JNI on Android (the app's
# com.defnf.icopc.IcoNet class; SDL3 gives the Java environment), and
# Foundation's NSURLSession on macOS and iOS (Objective-C: the top
# CMakeLists.txt enables OBJC on Apple). net_stub.c (every request
# "unavailable") is for any other system.
if(WIN32)
    set(ICO_NET_BACKEND_SRC net_winhttp.c)
elseif(ANDROID)
    set(ICO_NET_BACKEND_SRC net_android.c)
elseif(APPLE)
    set(ICO_NET_BACKEND_SRC net_apple.m)
elseif(UNIX)
    set(ICO_NET_BACKEND_SRC net_curl.c)
else()
    set(ICO_NET_BACKEND_SRC net_stub.c)
endif()

function(ico_net_library name)
    add_library(${name} STATIC net_queue.c os_text.c ${ICO_NET_BACKEND_SRC})
    target_include_directories(${name} PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(${name} PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(${name} PRIVATE ico_thread)
    if(WIN32)
        target_link_libraries(${name} PUBLIC winhttp)
    elseif(ANDROID)
        # SDL_GetAndroidJNIEnv / SDL_GetAndroidActivity (the window build's
        # libSDL3.so; port/rhi finds it, GLOBAL)
        if(NOT TARGET SDL3::SDL3)
            message(FATAL_ERROR "port/net's Android backend needs SDL3 (tools/fetch_android.sh)")
        endif()
        target_link_libraries(${name} PRIVATE SDL3::SDL3)
    elseif(APPLE)
        # NSURLSession; libobjc for the Objective-C runtime when a C program
        # (a test) links the library
        target_link_libraries(${name} PUBLIC "-framework Foundation" objc)
    elseif(UNIX)
        target_link_libraries(${name} PUBLIC ${CMAKE_DL_LIBS})
    endif()
endfunction()

# the program's: https to retroachievements.org and nothing else
ico_net_library(ico_net)

# The test seam: the same sources with ICO_NET_TEST_LOOPBACK, which also
# lets plain http to 127.0.0.1 through, for the loopback server inside
# net_queue_test. Only that test links it; the program's library has no
# such path compiled in.
if(ICO_RUN_TESTS AND NOT WIN32 AND NOT ANDROID AND NOT APPLE)
    ico_net_library(ico_net_loopback)
    target_compile_definitions(ico_net_loopback PRIVATE ICO_NET_TEST_LOOPBACK=1)
    set_target_properties(ico_net_loopback PROPERTIES EXCLUDE_FROM_ALL ON)

    # A loopback HTTP server on 127.0.0.1 inside the test, the system's
    # libcurl: POST body and headers as received, the User-Agent, a large
    # reply, the size ceiling, a refused connection (retryable), the URL
    # rule (no connection for anything but https to RetroAchievements'
    # host), shutdown with requests queued and on the wire, every callback
    # exactly once. Skips (77) without libcurl. No request leaves the machine.
    add_executable(net_queue_test test/net_queue_test.c)
    target_compile_options(net_queue_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(net_queue_test PRIVATE ico_net_loopback ico_thread)
    add_test(NAME net_queue COMMAND net_queue_test)
    set_tests_properties(net_queue PROPERTIES SKIP_RETURN_CODE 77)
endif()
