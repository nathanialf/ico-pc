# port/config: the port's settings (config.c: config.toml and ico-pc.ini as
# one store) and libscf's system configuration (sysconf.c: the language from
# [game] language or the host's locale). The parsing, writing and ini layering
# are port/platform/host_config.c, which ico_pc and the tests compile
# themselves; the clocks (platform/clock.c) are ico_platform's.
# sim_keys.c (port/platform/sim_keys.h): the config keys that change the
# simulation, read through config.c
add_library(ico_config STATIC config.c sysconf.c "${CMAKE_SOURCE_DIR}/port/platform/sim_keys.c")
target_include_directories(ico_config
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(ico_config PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
# sysconf.c attaches the EE timers (platform/clock.c)
target_link_libraries(ico_config PUBLIC ico_platform ico_region)

# the window build: SDL's preferred locales and preference folder
# (SDL3 is found by port/render, which comes first)
if(NOT ICO_HEADLESS AND TARGET SDL3::SDL3)
    target_compile_definitions(ico_config PRIVATE ICO_CONFIG_SDL=1)
    target_link_libraries(ico_config PUBLIC SDL3::SDL3)
    if(TARGET ico_pc)
        target_compile_definitions(ico_pc PRIVATE ICO_HOST_SDL_PREFPATH=1)
    endif()
endif()

if(TARGET ico_pc)
    target_link_libraries(ico_pc PRIVATE ico_config)
endif()

# parse, write, round trip, precedence, the language, the clocks and timers
add_executable(config_test test/config_test.c ../platform/host_config.c)
target_include_directories(config_test PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(config_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(config_test PRIVATE ico_config ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME config COMMAND config_test "${CMAKE_CURRENT_BINARY_DIR}")
endif()

# issue 179's test build writes nothing of the player's (host_fs.h
# ico_fs_diag179_root, config.c's save, host_config.c's logs folder): those
# sources compiled here with ICO_DIAG179=1 over a planted per-user folder
# (the program's objects are the release's in every other build)
# (the test is POSIX's: mkdtemp, mkdir's mode; it runs nowhere on Windows, so it is not built there)
if(NOT WIN32)
    add_executable(diag179_fs_test test/diag179_fs_test.c config.c ../platform/host_config.c
                                   ../platform/host_fs.c ../platform/diag179_plan.c)
    target_compile_definitions(diag179_fs_test PRIVATE ICO_DIAG179=1)
    target_include_directories(diag179_fs_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${ICO_COMPAT_DIR}"
                                                       "${CMAKE_SOURCE_DIR}/port/platform")
    target_compile_options(diag179_fs_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(diag179_fs_test PRIVATE ico_platform ico_region)
    if(ICO_RUN_TESTS)
        add_test(NAME diag179_fs COMMAND diag179_fs_test "${CMAKE_CURRENT_BINARY_DIR}")
    endif()
endif()

# the simulation keys (sim_keys.c): the hash follows every key's value, the
# text lists them in order, the first differing key is named
add_executable(sim_keys_test test/sim_keys_test.c ../platform/host_config.c)
target_include_directories(sim_keys_test PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(sim_keys_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(sim_keys_test PRIVATE ico_config ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME sim_keys COMMAND sim_keys_test "${CMAKE_CURRENT_BINARY_DIR}")
endif()
