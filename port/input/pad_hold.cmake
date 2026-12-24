# pad_hold.cmake: a controller's press that came and went between two reads of
# the pad (pad_hold.h), included at the end of port/input/CMakeLists.txt.

# pad_hold_test: CPU only: made-up events, samples and the pad host's real
# reads: taps, a held button, press-release-press, triggers and their stages,
# stick directions, the bounds; the presses' line; the pad recording
add_executable(pad_hold_test test/pad_hold_test.c ../platform/host_config.c)
target_include_directories(pad_hold_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${ICO_COMPAT_DIR}"
                           "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(pad_hold_test PRIVATE ico_input)
target_compile_options(pad_hold_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME pad_hold COMMAND pad_hold_test "${CMAKE_CURRENT_BINARY_DIR}")
endif()

# pad_tap_sdl_test: the same through SDL and the device layer (input_sdl.c)
# with SDL's virtual controllers; the window build only
if(NOT ICO_HEADLESS AND TARGET SDL3::SDL3 AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
    add_executable(pad_tap_sdl_test test/pad_tap_sdl_test.c ../platform/host_config.c)
    target_include_directories(pad_tap_sdl_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                               "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
    target_link_libraries(pad_tap_sdl_test PRIVATE ico_input SDL3::SDL3 m)
    target_compile_options(pad_tap_sdl_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_compile_definitions(pad_tap_sdl_test PRIVATE ICO_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    if(ICO_RUN_TESTS)
        add_test(NAME pad_tap_sdl COMMAND pad_tap_sdl_test)
    endif()
endif()
