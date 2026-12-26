# window_pictures.cmake: F12's files written on a worker (shot_work.c,
# shot_write.c; issue 243), included by the
# top CMakeLists.txt after port/rhi, which brings SDL (as window_events.cmake).
if(NOT ICO_HEADLESS AND TARGET SDL3::SDL3)
    # window_pictures_test: CPU only, no window: the real window_pictures.c,
    # window_blended.c, zip and PNG code with a made-up frame: the press
    # returns while another thread makes the zip, the zip's entries and bytes
    # and the PNG's, one dump a press, what comes later added after it, the
    # notice once and after both, a frame too large to copy, a zip that
    # cannot be written
    add_executable(window_pictures_test
                   port/platform/test/window_pictures_test.c port/platform/window_pictures.c
                   port/platform/window_blended.c port/platform/shot_work.c
                   port/platform/shot_write.c port/platform/dump_zip.c port/platform/dump_auto.c
                   port/platform/upscale_pictures.c port/platform/hotkeys.c
                   port/render/rd_png.c)
    target_include_directories(
        window_pictures_test
        PRIVATE "${CMAKE_SOURCE_DIR}/port/platform" "${CMAKE_SOURCE_DIR}/port/render"
                "${CMAKE_SOURCE_DIR}/port/game" "${CMAKE_SOURCE_DIR}/port/ui"
                "${CMAKE_SOURCE_DIR}/port/input" "${ICO_COMPAT_DIR}")
    target_compile_options(window_pictures_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                                                        ${ICO_PORT_WARNINGS})
    target_link_libraries(window_pictures_test PRIVATE ico_host_fs ico_miniz ico_thread
                                                       SDL3::SDL3)
    ico_copy_sdl3_dll(window_pictures_test)
    if(ICO_RUN_TESTS)
        add_test(NAME window_pictures COMMAND window_pictures_test
                                              "${CMAKE_CURRENT_BINARY_DIR}/window_pictures_out")
    endif()
endif()
