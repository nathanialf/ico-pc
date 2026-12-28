# The port's host build: compiles the game for Linux, Windows, Android (libmain.so), iOS and macOS
# hosts. Presets are in CMakePresets.json; docs/BUILDING.md describes them. (The PS2 ELF build
# is the decompilation's, not this repository's.)
cmake_minimum_required(VERSION 3.25)

# The presets name the pinned ccache (tools/fetch_toolchain.sh) as the compiler
# launcher. Where it is not there (an arm64 host, a checkout that has not
# fetched the toolchain) the build runs without it, never fails on it.
if(CMAKE_C_COMPILER_LAUNCHER AND NOT EXISTS "${CMAKE_C_COMPILER_LAUNCHER}"
   AND CMAKE_C_COMPILER_LAUNCHER MATCHES "/tools/toolchain/ccache/")
    message(STATUS "ico: ${CMAKE_C_COMPILER_LAUNCHER} not found (tools/fetch_toolchain.sh): no ccache")
    unset(CMAKE_C_COMPILER_LAUNCHER CACHE)
    unset(CMAKE_C_COMPILER_LAUNCHER)
endif()

project(ico_pc LANGUAGES C)
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_compile_definitions(ICO_IOS=1)
endif()
if(APPLE)
    # Objective-C on macOS and iOS: the network layer's NSURLSession backend
    # (port/net/net_apple.m), which every program and test linking port/net
    # carries, so the language is enabled here, above them all; macOS's Dock
    # icon file (below) too
    enable_language(OBJC)
endif()

include(cmake/IcoFlags.cmake)

# The Android library's file names read from the checkout's top (port/...,
# tools/toolchain/deps/...) wherever the checkout lies: a full path in a
# text (__FILE__ in an assert or a log line) would put the checkout's path
# into the read-only data, whose layout the save states' package gate
# judges against the newest release (port/state_legacy/README.md), so the
# gate's verdict would hold for one checkout path alone.  The game's own
# files keep their period names (the longer -fmacro-prefix-map below wins).
if(ANDROID)
    add_compile_options("-ffile-prefix-map=${CMAKE_SOURCE_DIR}/=")
endif()

# The Linux packages' glibc floor (port/platform/glibc_floor.h; the gate is
# tools/check_elf_floor.py, run by tools/package_linux.sh on every shipped
# ELF).  ICO_PACKAGE_GLIBC_FLOOR is a property of the PACKAGE build and of no other:
# OFF by default, in every preset, and turned ON by tools/package_linux.sh
# alone (x86-64 and arm64).  ON force-includes the header into every C and
# C++ file, the vendored libraries' too, so a newer build host binds no
# function to a symbol version above the floor, and gives the program its
# own arc4random and C23 strtol twins (glibc_floor.c, below).  Test,
# sanitizer and fptrap builds do not take it: the bindings are .symver
# directives, and a sanitizer's interceptors of the same functions do not
# link against a reference bound to an old version (gcc 14 with
# -fsanitize=address: "unresolvable R_X86_64_PLT32 relocation against symbol
# strtol"), so the two together are refused here.  The binding itself is
# tested in every plain Linux build by a probe that asks for the header
# explicitly (port/platform/CMakeLists.txt, glibc_floor_probe).
# (Named ICO_PACKAGE_GLIBC_FLOOR, not the ICO_GLIBC_FLOOR an earlier form of
# this had ON by default: a build folder configured then keeps that cache
# entry, and must not keep the binding with it.)
option(ICO_PACKAGE_GLIBC_FLOOR "Package builds: bind glibc functions to the versions of the packages' floor" OFF)
if(ICO_PACKAGE_GLIBC_FLOOR)
    if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR ANDROID)
        message(FATAL_ERROR "ICO_PACKAGE_GLIBC_FLOOR is for the Linux packages (tools/package_linux.sh)")
    endif()
    if(ICO_SANITIZE)
        message(FATAL_ERROR "ICO_PACKAGE_GLIBC_FLOOR and ICO_SANITIZE=${ICO_SANITIZE} together: the "
                            "floor's symbol bindings do not link with a sanitizer's "
                            "interceptors; the floor is for package builds only")
    endif()
    add_compile_options(
        "SHELL:$<$<COMPILE_LANGUAGE:C,CXX>:-include ${CMAKE_SOURCE_DIR}/port/platform/glibc_floor.h>")
endif()
include(cmake/IcoSources.cmake)
include(cmake/IcoExclusions.cmake)
include(cmake/IcoStateSections.cmake)

# ICO_HEADLESS=OFF (the default) is the windowed ico_pc: the seki layer
# draws through port/render (ICO_RD) into an SDL3 window. ON is the headless
# build of the trace and test runs: the original packet code, no window, no
# Vulkan. In CMakePresets.json the window presets (ICO_HEADLESS OFF) are
# linux-arm64, win-x64, android-arm64, ios-moltenvk, macos-moltenvk, ios-app
# and macos-app; the others (linux-x64, asan, fptrap, linux-x64-clang,
# win-x64-clang) are headless.
option(ICO_HEADLESS "Build the headless ico_pc (no window, no renderer)" OFF)
option(ICO_FPTRAP "Unmask float divide-by-zero and invalid in simulation mode" OFF)
option(ICO_BUILD_BLOCKED "Also compile the sources cmake/IcoExclusions.cmake blocks" OFF)
option(ICO_LINK_EXE "Link the ico_pc executable (fails while symbols are unresolved)" OFF)
# ICO_RC_TOOLS: a release candidate's own tooling, compiled in an rc build
# alone (docs/BUILDING.md, "Release candidate tools"): today the Android Main
# row "Share a bug report" (port/ui/settings.h). tools/package_*.sh turn it on
# for a label ending in -rc<N> and nothing else, and check every package's
# program for the row's text (tools/check_rc_text.py); a release label with
# it on is refused below. OFF: ICO_RC_TOOLS is 0 in every source (the
# headers' default), and none of it is compiled.
option(ICO_RC_TOOLS "Compile the release candidates' tooling (rc packages only)" OFF)
if(ICO_RC_TOOLS)
    add_compile_definitions(ICO_RC_TOOLS=1)
endif()
# ICO_DIAG179: issue 179's test build (docs/port/ANDROID_DIAGNOSTICS.md, "The
# test build for one report"), a variant of an Android release candidate:
# the game plays its opening by itself and measures its steps, nothing else.
# Only with ICO_RC_TOOLS (a -rc<N> label: refused with a release's label
# below) and on Android (refused elsewhere: its window, share and pad
# script are the phone's); tools/package_android.sh turns it on through
# Gradle (-PicoDiag179=true) for ICO_PKG_VARIANT=diag179 alone. OFF:
# ICO_DIAG179 is 0 in every source and none of it is compiled.
option(ICO_DIAG179 "Compile issue 179's test build (an Android rc variant only)" OFF)
# ICO_DIAG179_HOST_TEST: ICO_DIAG179 on Linux in a build folder of its own,
# for its host tests alone (rd_diag179_*, port/render/rd_bench.cmake: the
# forces, the breadcrumbs, the live toggles and the whole run on lavapipe).
# Never a package: refused with a version label, on Android, Windows and
# Apple; no packaging script passes it (tools/check_rc_text.py --selftest).
option(ICO_DIAG179_HOST_TEST "Allow ICO_DIAG179 in a Linux test build folder (never a package)" OFF)
if(ICO_DIAG179)
    if(ICO_DIAG179_HOST_TEST)
        if(ANDROID OR WIN32 OR APPLE OR NOT "${ICO_VERSION_LABEL}" STREQUAL "")
            message(FATAL_ERROR "ICO_DIAG179_HOST_TEST is for a Linux test build folder alone "
                                "(no version label, not Android, Windows or Apple)")
        endif()
    elseif(NOT ICO_RC_TOOLS OR NOT ANDROID)
        message(FATAL_ERROR "ICO_DIAG179=ON needs ICO_RC_TOOLS=ON on Android (an rc variant)")
    endif()
    add_compile_definitions(ICO_DIAG179=1)
endif()
# ICO_DIAG179_DRYLOSS: the owner's dry-run variant of the test build
# (ICO_PKG_VARIANT=diag179-dry, Gradle -PicoDiag179Dry=true): three more
# steps that lose the device on purpose (a faked loss, a real one from a
# graphics program that never ends, the process ended outright), so the
# loss recovery is seen on a phone that loses nothing by itself. Only with
# ICO_DIAG179; never in the reporter's package (tools/check_rc_text.py --dry)
option(ICO_DIAG179_DRYLOSS "Add the dry run's loss steps to issue 179's test build (the owner's package only)" OFF)
if(ICO_DIAG179_DRYLOSS)
    if(NOT ICO_DIAG179)
        message(FATAL_ERROR "ICO_DIAG179_DRYLOSS=ON needs ICO_DIAG179=ON")
    endif()
    add_compile_definitions(ICO_DIAG179_DRYLOSS=1)
endif()
# ICO_SANITIZE on Android: the AddressSanitizer test build
# (docs/port/ANDROID_DIAGNOSTICS_ASAN.md, "The AddressSanitizer build";
# ICO_PKG_VARIANT=asan, Gradle -PicoAsan=true), an rc variant alone
if(ANDROID AND ICO_SANITIZE AND NOT ICO_RC_TOOLS)
    message(FATAL_ERROR "ICO_SANITIZE=${ICO_SANITIZE} on Android needs ICO_RC_TOOLS=ON (an rc variant)")
endif()
# ICO_STATE_FIXED_IMAGE: the program loads at the address it was linked at
# (no address randomisation for the image itself), so a save state's code
# and data pointers are the same in the next process and a load restores
# the saved bytes as they are (docs/BUILDING.md, "Fixed image"). ON in the
# linux-x64, linux-x64-clang, win-x64 and win-x64-clang presets (and those
# inheriting them); Android, Apple and arm64 Linux keep their randomised
# image and relocate (port/platform/state_reloc.h). Linux: the code is
# compiled -fno-pie (targets that ask for position-independent code keep
# it) and the programs link -no-pie; Windows (GNU ld and lld through the
# mingw drivers): -Wl,--disable-dynamicbase. ICO_STATE_FIXED_IMAGE=1 in
# every source, for the save state log.
option(ICO_STATE_FIXED_IMAGE "Link the program at a fixed image address (save states restore without moving code pointers)" OFF)
if(ICO_STATE_FIXED_IMAGE)
    set(_ico_exe "$<STREQUAL:$<TARGET_PROPERTY:TYPE>,EXECUTABLE>")
    if(WIN32)
        add_link_options("$<${_ico_exe}:-Wl,--disable-dynamicbase>")
    elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
        add_compile_options(
            "$<$<AND:$<COMPILE_LANGUAGE:C,CXX>,$<NOT:$<BOOL:$<TARGET_PROPERTY:POSITION_INDEPENDENT_CODE>>>,$<NOT:$<STREQUAL:$<TARGET_PROPERTY:TYPE>,SHARED_LIBRARY>>>:-fno-pie>")
        add_link_options("$<${_ico_exe}:-no-pie>")
    else()
        message(FATAL_ERROR "ICO_STATE_FIXED_IMAGE is for the Linux and Windows PC builds")
    endif()
    add_compile_definitions(ICO_STATE_FIXED_IMAGE=1)
endif()

# The retail game ran with its asserts live (the reconstruction calls
# __assert where the macro expanded), so no configuration defines NDEBUG:
# an assert's expression is evaluated as on the PS2.
foreach(cfg RELEASE RELWITHDEBINFO MINSIZEREL)
    string(REGEX REPLACE "(^| )[-/]DNDEBUG( |$)" " " CMAKE_C_FLAGS_${cfg} "${CMAKE_C_FLAGS_${cfg}}")
endforeach()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON) # gnu11
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# The source lists must match the union of config/link_order.*.txt.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
    execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/tools/gen_sources.py" --check
                    RESULT_VARIABLE _ico_gen_rc)
    if(NOT _ico_gen_rc EQUAL 0)
        message(WARNING "cmake/IcoSources.cmake is out of date: run tools/gen_sources.py")
    endif()
endif()
file(GLOB _ico_link_orders CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/config/link_order.*.txt")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${_ico_link_orders})

set(ICO_COMPAT_DIR "${CMAKE_SOURCE_DIR}/port/compat")
set(ICO_GAME_DEFINITIONS ICO_HOST=1)
if(ICO_HEADLESS)
    list(APPEND ICO_GAME_DEFINITIONS ICO_HEADLESS=1)
else()
    # the seki layer's host path onto rd.h
    list(APPEND ICO_GAME_DEFINITIONS ICO_RD=1)
endif()
if(ICO_FPTRAP)
    set(ICO_FPTRAP_DEFINITION ICO_FPTRAP=1)
endif()

# The include path of a programmer's sources, as the period build gave it:
# its own include directory first, then the others in the order the period
# build searched them, then the SDK headers (here port/compat).
function(ico_include_dirs prog out)
    set(dirs "")
    foreach(p ${prog} sugipon omori common ito fumi seki script)
        set(d "${CMAKE_SOURCE_DIR}/ico2/${p}/include")
        if(IS_DIRECTORY "${d}" AND NOT "${d}" IN_LIST dirs)
            list(APPEND dirs "${d}")
        endif()
    endforeach()
    list(APPEND dirs "${ICO_COMPAT_DIR}")
    set(${out} "${dirs}" PARENT_SCOPE)
endfunction()

# --- The game: one object library per programmer directory -----------------
set(ICO_GAME_OBJECT_LIBS "")
set(ICO_COMPILED_COUNT 0)
foreach(prog ${ICO_PROGRAMMERS})
    set(srcs ${ICO_SOURCES_${prog}})
    # One host source list: every game source
    # but ICO_EE_ONLY_SOURCES (ito/mpeg, replaced by port/fmv) is compiled
    # in both the headless and the window build.
    if(NOT ICO_BUILD_BLOCKED)
        list(REMOVE_ITEM srcs ${ICO_BLOCKED_SOURCES})
    endif()
    if(NOT srcs)
        continue()
    endif()
    list(LENGTH srcs n)
    math(EXPR ICO_COMPILED_COUNT "${ICO_COMPILED_COUNT} + ${n}")
    list(TRANSFORM srcs PREPEND "${CMAKE_SOURCE_DIR}/")
    add_library(ico_${prog} OBJECT ${srcs})
    ico_include_dirs(${prog} incs)
    target_include_directories(ico_${prog} PRIVATE ${incs})
    if(NOT ICO_HEADLESS)
        target_include_directories(ico_${prog} PRIVATE "${CMAKE_SOURCE_DIR}/port/render")
    endif()
    target_compile_definitions(ico_${prog} PRIVATE ${ICO_GAME_DEFINITIONS})
    # __FILE__ reads as the period build spelled it (src/main.c, ios/pad.c):
    # the period build compiled from inside the programmer's directory.
    target_compile_options(ico_${prog} PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                           ${ICO_GAME_WARNINGS}
                           "-fmacro-prefix-map=${CMAKE_SOURCE_DIR}/ico2/${prog}/=")
    list(APPEND ICO_GAME_OBJECT_LIBS ico_${prog})
endforeach()
message(STATUS "ico: ${ICO_COMPILED_COUNT} game sources in the build")

# The game's main becomes ico_game_main; port/platform/main_host.c is the
# program's main.
set_source_files_properties("${CMAKE_SOURCE_DIR}/ico2/common/src/main.c" TARGET_DIRECTORY ico_common
                            PROPERTIES COMPILE_DEFINITIONS "main=ico_game_main")

# --- The data tables --------------------------------------------------------
# The binary holds no disc data (docs/LEGAL.md). The 73 data-only members
# the PS2 build compiles from the user's ELF (tools/gen_data_c.py) are, here,
# uninitialised arrays in PAL's layout (port/data/gen/table_defs.c) that
# port/data/tables.c fills at boot from the boot ELF on the user's disc,
# decoding each record field by field through the disc's generated
# descriptor set (port/data/gen/<slug>/table_desc.c, one per row of
# config/regions.txt) and resolving pointer words through that set's address
# registry (port/data/gen/<slug>/ee_symbols.c). Those files hold only types,
# offsets, sizes, names and the CRCs of the manifests
# (config/tables_manifest*.txt); tools/gen_data_desc.py writes them and the
# data_desc_fresh test keeps them current. port/data/gen/tables.cmake lists
# them (ICO_TABLE_SOURCES) for every program that loads the tables.
# Configuring and building need no ELF.
#
# No table is const on the host: the loader writes them all, and the game
# writes three of the PS2 build's const .rodata tables (stageTable,
# motionLimitDef, seDef) which worked on the EE (no page
# protection). The generated definitions rename a header's `extern const`
# declaration around the #includes. A table the game writes must not be
# declared const where it is written either: clang deletes stores to an
# object declared const (motionLimitDef's header declares it without const
# for that; tools/check_const_writes.py looks for others).
set(ICO_DATA_GEN_DIR "${CMAKE_SOURCE_DIR}/port/data/gen")
include("${ICO_DATA_GEN_DIR}/tables.cmake")
# port/data/reserved/tables.c holds, in the game's data sections, the room the
# loader's statics took there (the loader's object name and footprint), so
# the game's variables after it keep their offsets for save states of
# earlier versions; it stands last, where the loader stood.
add_library(ico_data OBJECT ${ICO_TABLE_SOURCES} "${CMAKE_SOURCE_DIR}/port/data/reserved/tables.c")
ico_include_dirs(sugipon incs)
# the generated files spell the record headers repo-relative ("ico2/...")
target_include_directories(ico_data PRIVATE ${incs} "${CMAKE_SOURCE_DIR}/port/data"
                           "${CMAKE_SOURCE_DIR}")
target_compile_definitions(ico_data PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(ico_data PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
list(APPEND ICO_GAME_OBJECT_LIBS ico_data)
# The loader (port/data/tables.c) is port code with port state (the loaded
# counts, the set, the CRC table, set once at start-up): outside the game
# library, so its statics stay out of the game's data sections and a save
# state neither holds nor restores them (cmake/IcoStateSections.cmake;
# tools/android_syms_lines.py checks the sections' objects). The program
# links its objects itself.
add_library(ico_tables_loader OBJECT "${CMAKE_SOURCE_DIR}/port/data/tables.c")
target_include_directories(ico_tables_loader PRIVATE ${incs} "${CMAKE_SOURCE_DIR}/port/data"
                           "${CMAKE_SOURCE_DIR}")
target_compile_definitions(ico_tables_loader PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(ico_tables_loader PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_PORT_WARNINGS})

# --- The platform layer -----------------------------------------------------
add_library(ico_platform STATIC
    port/platform/assert_host.c
    port/platform/clock.c
    port/platform/fpenv.c
    port/platform/hwregs.c)
target_include_directories(ico_platform PUBLIC port/platform PRIVATE "${ICO_COMPAT_DIR}")
# host_fs.c: file calls on UTF-8 paths (wide on Windows). Its own library because host_config.c, its main user, is
# compiled into many tests that do not link ico_platform (linked to each of
# them at the end of this file).
add_library(ico_host_fs STATIC port/platform/host_fs.c)
target_include_directories(ico_host_fs PUBLIC port/platform)
target_compile_options(ico_host_fs PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(ico_platform PUBLIC ico_host_fs)
# ico_thread.c: the port's OS thread, mutex, condition and clock. Its own
# library because the renderer's texture decode pool (port/render
# rd_tex_decode.c) uses it and ico_render does not link ico_platform.
# cpu_place.c beside it: the core a thread runs on, sampled by the submit
# thread (port/render/rd_submit_thread.c) and the window's threads;
# thread_stat.c: a thread's time on a core and waiting for one (the
# window's 10 s game-thread line); attempt_ledger.c: the attempt ledger's
# rows, which the renderer and the window both count into.
find_package(Threads REQUIRED)
add_library(ico_thread STATIC port/platform/ico_thread.c port/platform/cpu_place.c
                              port/platform/thread_stat.c port/platform/attempt_ledger.c)
target_include_directories(ico_thread PUBLIC port/platform PRIVATE "${ICO_COMPAT_DIR}")
target_compile_options(ico_thread PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(ico_thread PUBLIC Threads::Threads)
target_link_libraries(ico_platform PUBLIC ico_thread)
target_compile_definitions(ico_platform PRIVATE ${ICO_FPTRAP_DEFINITION})
target_compile_options(ico_platform PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})

# --- The game library and the program ---------------------------------------
set(ICO_GAME_OBJECTS "")
foreach(lib ${ICO_GAME_OBJECT_LIBS})
    list(APPEND ICO_GAME_OBJECTS $<TARGET_OBJECTS:${lib}>)
endforeach()
add_library(ico_game STATIC ${ICO_GAME_OBJECTS})
set_target_properties(ico_game PROPERTIES LINKER_LANGUAGE C)
# the game's .data and .bss in sections of their own, for save states
# (cmake/IcoStateSections.cmake, port/platform/game_data_range.h)
ico_state_sections(ico_game ${ICO_GAME_OBJECT_LIBS})
# the game code reads the region's index, ico_region (port/core)
target_link_libraries(ico_game PUBLIC ico_region)

if(ICO_LINK_EXE)
    # main_host.c: the program's main and its options; trace_host.c: the
    # per-Main-tick trace; host_config.c: the exe
    # directory, ico-pc.ini, the ISO check, the log and the Windows dialogs.
    set(_ico_pc_sources port/platform/main_host.c port/platform/trace_host.c
                        port/platform/host_config.c)
    # The package label (tools/package_win.sh, package_linux.sh,
    # package_macos.sh, package_ios.sh and android/app/build.gradle pass
    # -DICO_VERSION_LABEL=<label>): the version numbers x.y.z of a label that
    # starts with [v]x.y.z, 0.0.0 otherwise (a development build). The
    # Windows version information and the Apple bundles' Info.plist carry
    # them; the log and the Options menu show the label itself.
    set(ICO_VERSION_LABEL "" CACHE STRING "Package label for the program's version information")
    # x.y.z.N: N is the release candidate's number (v0.7.0-rc2 -> 0.7.0.2), 0
    # for the final; 0.0.0.0 for a development build (cmake/IcoVersion.cmake)
    include(cmake/IcoVersion.cmake)
    ico_version_from_label("${ICO_VERSION_LABEL}" ICO_VER_NUMERIC ICO_VER_TEXT)
    # the rc tooling never goes into a package with a release's label
    if(ICO_RC_TOOLS AND NOT ICO_VERSION_LABEL STREQUAL "" AND
       NOT ICO_VERSION_LABEL MATCHES "-rc[0-9]+$")
        message(FATAL_ERROR "ICO_RC_TOOLS=ON with ICO_VERSION_LABEL=${ICO_VERSION_LABEL}: "
                            "the rc tooling is for a label ending in -rc<N> alone")
    endif()
    if(ICO_VER_TEXT MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)\\.")
        set(ICO_VER_XYZ "${CMAKE_MATCH_1}")
    else()
        set(ICO_VER_XYZ "0.0.0")
    endif()
    # The label as given (v0.7.1-rc1) for the log and the Options menu, only
    # when it parses as a version: "" otherwise (a development build; CI's
    # "ci" artifacts too), and the menu then shows nothing.
    if(ICO_VER_TEXT STREQUAL "0.0.0.0")
        set(ICO_VERSION_LABEL_C "")
    else()
        string(REGEX REPLACE "[\"\\\\]" "" ICO_VERSION_LABEL_C "${ICO_VERSION_LABEL}")
    endif()
    configure_file(port/platform/ico_version.h.in "${CMAKE_BINARY_DIR}/generated/ico_version.h"
                   @ONLY)
    if(ANDROID)
        # Android: the program is libmain.so, which SDL's Java side
        # (SDLActivity, android/) loads after libSDL3.so; it calls SDL_main
        # (port/platform/android/main_android.c). The target keeps the name
        # ico_pc, so everything that adds to it applies.
        # host_android.c: the app's folders, the log mirror to logcat, the
        # message box; android_paths.c the file layout (tested on every
        # platform, port/platform/CMakeLists.txt). ICO_HOST_FORCE_PORTABLE:
        # host_config.c keeps everything in the app's files folder.
        # iso_import.c: the first start's copy of the disc image chosen in
        # the system's picker (tested on Linux as iso_import).
        # gpu_sysfs_android.c: the kernel GPU driver's nodes sampled for the
        # log (port/platform/gpu_sysfs.h; its pure part tested everywhere).
        # perf_hint_android.c: the NDK's performance hint calls, looked up at
        # run time (port/platform/perf_hint.h; its pure part tested everywhere).
        # last_run_android.c: last-run.txt's summary to the system's exit
        # record (port/platform/last_run.h; its pure part tested everywhere).
        # exit_info_android.c: Android's exit records through IcoActivity
        # (port/platform/exit_info.h; its pure part tested everywhere).
        add_library(ico_pc SHARED ${_ico_pc_sources} port/platform/android/main_android.c
                                  port/platform/android/host_android.c
                                  port/platform/android/android_paths.c
                                  port/platform/android/iso_import.c
                                  port/platform/android/gpu_sysfs_android.c
                                  port/platform/android/perf_hint_android.c
                                  port/platform/android/last_run_android.c
                                  port/platform/android/exit_info_android.c)
        set_target_properties(ico_pc PROPERTIES OUTPUT_NAME main)
        target_compile_definitions(ico_pc PRIVATE ICO_HOST_FORCE_PORTABLE=1)
        target_include_directories(ico_pc PRIVATE port/platform/android)
    elseif(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        # iOS: ICO_IOS comes from the top (every library sees it)
        add_executable(ico_pc MACOSX_BUNDLE ${_ico_pc_sources} port/platform/ios/main_ios.c)
        target_compile_definitions(ico_pc PRIVATE ICO_HOST_FORCE_PORTABLE=1)
        set_target_properties(ico_pc PROPERTIES
            OUTPUT_NAME ICO
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/port/platform/ios/Info.plist.in"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${ICO_VER_XYZ}"
            MACOSX_BUNDLE_BUNDLE_VERSION "${ICO_VER_XYZ}"
            XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED NO
            XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED NO)
    elseif(APPLE)
        add_executable(ico_pc MACOSX_BUNDLE ${_ico_pc_sources})
        set_target_properties(ico_pc PROPERTIES
            OUTPUT_NAME ICO
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_SOURCE_DIR}/port/platform/macos/Info.plist.in"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${ICO_VER_XYZ}"
            MACOSX_BUNDLE_BUNDLE_VERSION "${ICO_VER_XYZ}")
    else()
        add_executable(ico_pc ${_ico_pc_sources})
    endif()
    if(ICO_PACKAGE_GLIBC_FLOOR)
        # arc4random and the C23 strtol twins in the program itself (glibc
        # 2.36's and 2.38's, which the host's static libstdc++ refers to):
        # an object of the program, not of a library, so the references
        # bind here whatever the link order
        target_sources(ico_pc PRIVATE port/platform/glibc_floor.c)
        # the file defines the C23 twins the header would rename
        set_source_files_properties(port/platform/glibc_floor.c PROPERTIES
                                    COMPILE_DEFINITIONS ICO_GLIBC_FLOOR_OFF=1)
    endif()
    # ico_version.h (above): ICO_VERSION_LABEL for main_host.c
    target_include_directories(ico_pc PRIVATE "${CMAKE_BINARY_DIR}/generated")
    # The hardware floor: libgraph's vsync
    # wait, libdma, and libgcc's fptodp. Both builds: the window build draws
    # through rd above it. In the program itself rather than a library, since
    # they call back into the game. debug.c and debug_exception.c are game
    # sources (cmake/IcoSources.cmake).
    target_sources(ico_pc PRIVATE port/null/gfx_null.c port/null/libgcc_null.c)
    set_source_files_properties(port/null/gfx_null.c port/null/libgcc_null.c TARGET_DIRECTORY
                                ico_pc PROPERTIES INCLUDE_DIRECTORIES "${ICO_COMPAT_DIR}")
    if(ICO_HEADLESS)
        target_compile_definitions(ico_pc PRIVATE ICO_HEADLESS=1)
    endif()
    target_compile_options(ico_pc PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(ico_pc PRIVATE ico_game ico_platform ico_region)
    # the table loader, outside the game library (above)
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_tables_loader>)
    if(ANDROID)
        target_link_libraries(ico_pc PRIVATE log android m dl)
    elseif(NOT WIN32)
        target_link_libraries(ico_pc PRIVATE m)
    else()
        # A double-clicked program: GUI subsystem (no console window; output
        # goes to logs/ico-pc.log) and the GCC runtime linked in so the .exe
        # needs only system DLLs. The file dialog and message box libraries
        # come with host_config.c (ico_link_host_fs below).
        target_link_options(ico_pc PRIVATE -mwindows)
        # The application manifest (port/platform/win/ico_pc.manifest): the
        # UTF-8 active code page for paths,
        # compiled by the toolchain's windres.
        enable_language(RC)
        # The version information (port/platform/win/ico_pc.rc): the package
        # label above as the numbers x.y.z.N and the text "x.y.z.N" (0.0.0.0
        # for a development build), from the generated ico_version.h.
        target_sources(ico_pc PRIVATE port/platform/win/ico_pc.rc)
        set_property(SOURCE port/platform/win/ico_pc.rc APPEND PROPERTY COMPILE_OPTIONS
                     "-I${CMAKE_BINARY_DIR}/generated")
        set_property(SOURCE port/platform/win/ico_pc.rc APPEND PROPERTY OBJECT_DEPENDS
                     "${CMAKE_BINARY_DIR}/generated/ico_version.h")
        set_property(SOURCE port/platform/win/ico_pc.rc APPEND PROPERTY OBJECT_DEPENDS
                     "${CMAKE_SOURCE_DIR}/port/platform/win/ico_pc.manifest")
        target_include_directories(ico_pc PRIVATE port/platform/win)
        if(CMAKE_C_COMPILER_ID STREQUAL "GNU")
            target_link_options(ico_pc PRIVATE -static-libgcc -static)
        endif()
    endif()
endif()

# --- Tests ------------------------------------------------------------------
enable_testing()
include(cmake/IcoTests.cmake) # before the first add_test: labels, and the test programs leave `all`
# ctest runs the test programs only where they can run: a native build, a
# cross build with an emulator, or a cross build for the host's own system.
# Every directory below reads this one switch.
set(ICO_RUN_TESTS OFF)
if(NOT CMAKE_CROSSCOMPILING OR CMAKE_CROSSCOMPILING_EMULATOR
   OR CMAKE_SYSTEM_NAME STREQUAL CMAKE_HOST_SYSTEM_NAME)
    set(ICO_RUN_TESTS ON)
    set(ICO_DISC_IMAGE "${CMAKE_SOURCE_DIR}/baserom/Ico_PAL.iso" CACHE FILEPATH
        "The PAL disc image (SCES-50760) the disc tests read, never committed")
    set(ICO_DISC_IMAGE_JPN "${CMAKE_SOURCE_DIR}/baserom/Ico_JPN.iso" CACHE FILEPATH
        "The Japanese disc image (SCPS-11003) the disc tests read, never committed")
    set(ICO_DISC_IMAGE_KOR "${CMAKE_SOURCE_DIR}/baserom/Ico_KOR.iso" CACHE FILEPATH
        "The Korean disc image (SCPS-56001) the disc tests read, never committed")
    set(ICO_DISC_IMAGE_NTSC "${CMAKE_SOURCE_DIR}/baserom/Ico_USA.iso" CACHE FILEPATH
        "The North American disc image (SCUS-97113) the disc tests read, never committed")
    set(ICO_DISC_IMAGE_AUG6 "${CMAKE_SOURCE_DIR}/baserom/Ico_AUG6.iso" CACHE FILEPATH
        "The August 2001 preview disc image (PROTO-20010806) the disc tests read, never committed")
    set(ICO_DISC_IMAGE_JUN26 "${CMAKE_SOURCE_DIR}/baserom/Ico_JUN26.iso" CACHE FILEPATH
        "The June 2001 magazine demo's disc image (SCUS-97158) the disc tests read, never committed")
    set(ICO_DISC_IMAGE_CN "${CMAKE_SOURCE_DIR}/baserom/Ico_CN.iso" CACHE FILEPATH
        "The Asian disc image (SCPS-55001) the disc tests read, never committed")
endif()
add_executable(fpenv_test port/platform/fpenv_test.c)
target_compile_options(fpenv_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_compile_definitions(fpenv_test PRIVATE ${ICO_FPTRAP_DEFINITION})
target_link_libraries(fpenv_test PRIVATE ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME fpenv COMMAND fpenv_test)
    if(ICO_FPTRAP)
        add_test(NAME fpenv_trap COMMAND fpenv_test trap)
    endif()
endif()

# the release packages' textures folder staging and archive checks (no build, no game)
find_program(ICO_BASH bash)
if(ICO_BASH AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME package_textures COMMAND ${ICO_BASH} ${CMAKE_SOURCE_DIR}/tools/test/package_textures_test.sh)
endif()

# the documentation gate: links, anchors and wording of README.md and docs/
# (no build, no game)
if(Python3_FOUND)
    add_test(NAME docs_check COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_docs.py")
    add_test(NAME texture_catalog COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/test/texture_catalog_test.py")
    # the per-disc numbers at port sites go through the region table
    # (tools/check_region_literals.py, its allow list; no build, no game)
    add_test(NAME region_literals_check COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_region_literals.py")
    add_test(NAME region_literals_selftest COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/test/region_literals_test.py")
    # the North American, August 2001 and June 2001 arms read their own disc's motion-record
    # bits through the loader's moved positions, a landing shadow's brain restarts on the bit
    # its disc's brain tests, and only the European disc doubles the throw speed
    # (tools/test/disc_bit_reads_test.py; no build, no game)
    add_test(NAME disc_bit_reads COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/test/disc_bit_reads_test.py")
    # the first read of a player's report (tools/report_read.py) over its
    # fixtures, a zip among them made in the build folder
    # (tools/test/report_read/, docs/port/REPORT_READING.md; no build, no game)
    add_test(NAME report_read COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/test/report_read_test.py"
             WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    # the reader of an rc's cut watch's tile means (tools/cut_watch_read.py,
    # docs/port/ANDROID_DIAGNOSTICS_CUTS.md; no build, no game)
    add_test(NAME cut_watch_read COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/cut_watch_read.py" --selftest)
    # the host's side of an rc build's remote (tools/phone_run.py,
    # docs/port/ANDROID_REMOTE.md) against a fake adb written into the build
    # folder: the waits, the timeouts, the phone's health, the reconnect by
    # mDNS, the manifest's pull, the plans end to end, set and restore, a
    # sequence and a release build's check (no phone, no game)
    add_test(NAME phone_run COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/test/phone_run_test.py"
             WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    # its --expect-api against the same fake adb: new-game-through on a log
    # naming OpenGL ES, a start on another API failing before anything is
    # measured, the API in run-manifest.txt either way, a plan with no start
    # checked before its bench (tools/test/phone_run_api_test.py; no phone,
    # no game)
    add_test(NAME phone_run_api COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/test/phone_run_api_test.py"
             WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    # the reader of the phone's runs (tools/phone_report.py,
    # docs/port/ANDROID_REMOTE.md) over made-up runs written into the build
    # folder: both CSV layouts, a failed run's partial files, the verdicts
    # and the compare, the staircase, the frame rate and the settings, the
    # rate per scene of a log's 10 s blocks and their tick split (no phone,
    # no game)
    add_test(NAME phone_report COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/test/phone_report_test.py"
             WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    # the blind test's host side (tools/phone_run.py run blind-ab against the
    # fake adb, tools/phone_report.py blind over a made-up log: the summary,
    # the binomial verdict; docs/port/PICTURE_GATE.md; no phone, no game)
    add_test(NAME phone_blind COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/test/phone_blind_test.py"
             WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    # the perceptual measure (tools/png_flip.py, FLIP; docs/port/PICTURE_GATE.md)
    # on pictures built in memory: identical 0, uniform pairs at their hand
    # values, a step's feature term; sabotaged (the feature term's sqrt 2
    # dropped) it must fail (no build, no game)
    add_test(NAME png_flip_selftest COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/png_flip.py" --selftest)
    add_test(NAME png_flip_sabotage COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/png_flip.py" --selftest sabotage)
    set_tests_properties(png_flip_sabotage PROPERTIES WILL_FAIL TRUE)
    # the title's screenshots' scoring (tools/phone_shots.py,
    # docs/port/ANDROID_REMOTE.md) over made-up pictures written into the
    # build folder (no phone, no game; skipped without Pillow)
    add_test(NAME phone_shots COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/test/phone_shots_test.py"
             WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(phone_shots PROPERTIES SKIP_RETURN_CODE 77)
    # no test list or test script names a path outside the repository
    # (tools/check_test_paths.py, its allow-list of the lists not converted to
    # committed fixtures yet, docs/port/TESTING_FIXTURES.md; no build, no game)
    add_test(NAME test_paths_check COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_test_paths.py")
    add_test(NAME test_paths_selftest COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_test_paths.py" --selftest)
    # outside port/rhi no comparison with RHI_BACKEND_OPENGL alone (the OpenGL
    # library's behaviour tests rhi_backend_is_gl, so OpenGL ES has it too),
    # no switch case of it without OpenGL ES's, and the automatic fallback
    # never names OpenGL ES; the sites kept by hand in its allow list
    # (tools/check_gl_kind.py, tools/check_gl_kind_allow.txt; no build, no game)
    add_test(NAME gl_kind_check COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_gl_kind.py")
    add_test(NAME gl_kind_selftest COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_gl_kind.py" --selftest)
    # the Android build's renderers the same in the android-arm64 preset and
    # android/app/build.gradle's CMake arguments, and the manifest's Vulkan
    # and OpenGL ES features to match (tools/check_android_build.py; no
    # build, no game)
    add_test(NAME android_build_check COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_android_build.py")
    add_test(NAME android_build_selftest COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_android_build.py" --selftest)
    # every C file of the Android program through the NDK's clang, syntax
    # only, plain and with ICO_RC_TOOLS=1, from a compile database made by a
    # configure only of the android-arm64 preset into the build folder (no
    # build; the generated headers from this build); skipped, said, without
    # an NDK (tools/andcc.py, docs/port/TESTING.md; no game)
    if(CMAKE_HOST_UNIX AND NOT CMAKE_CROSSCOMPILING)
        add_test(NAME andcc COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/andcc.py"
                 --host "${CMAKE_BINARY_DIR}" --out "${CMAKE_BINARY_DIR}/andcc")
        set_tests_properties(andcc PROPERTIES SKIP_RETURN_CODE 77 PROCESSORS 4 TIMEOUT 300)
        add_test(NAME andcc_selftest COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/test/andcc_test.py"
                 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    endif()
    # Android's Java calls kept off the game's fiber stacks: the locale primed
    # before the boot, the restart's call chain down to the host loop, its
    # stack and pending-exception guard (tools/check_jni_stack.py; no build,
    # no game)
    add_test(NAME jni_stack_check COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_jni_stack.py")
    add_test(NAME jni_stack_selftest COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_jni_stack.py" --selftest)
    # every script run with cmake -P opens with cmake_policy(VERSION 3.10), so the
    # int build's CMake 3.31 reads its conditions as CI's CMake 4 does
    # (tools/check_cmake_policy.py; no build, no game)
    add_test(NAME cmake_policy_check COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_cmake_policy.py")
    # every committed fixture parses with no art section (tools/rdfix_check.py)
    add_test(NAME rdfix_check COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/rdfix_check.py" --all)
    # the earlier Android versions' legacy tables (port/state_legacy, issue 217):
    # each parses and matches its manifest (files, sizes, SHA-256, counts), the
    # index names each once; the Python arm64 code hash against xxHash's
    # vectors, hand-made functions and the twins' corpus
    # (tools/test/code_hash_a64_corpus.txt; no build, no game)
    add_test(NAME state_legacy_tables COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/state_legacy_table.py" check)
    add_test(NAME code_hash_a64_selftest COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/code_hash_a64.py" --selftest)
    # the Android package gate on the game's code hashes (tools/state_legacy_table.py
    # gate) over a fake release and new library: a changed game function that can hold
    # a paused frame fails unless its source changed or code_changes.txt records it; the
    # linker's erratum patch site passes (no build, no game)
    add_test(NAME state_legacy_gate COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/test/state_legacy_gate_test.py")
    # the part of that gate the sources alone show: a function whose start the
    # newest release's save states can hold gone from the sources, or a new
    # static of its name (skipped where the clone lacks the release's commit;
    # no build, no game)
    add_test(NAME state_legacy_sources COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/state_legacy_table.py" sources)
    set_tests_properties(state_legacy_sources PROPERTIES SKIP_RETURN_CODE 77)
    # the Apple programs' image base check (tools/macho_image_check.py, issue
    # 218) on hand-built Mach-O headers (no build, no game)
    add_test(NAME macho_image_check COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/macho_image_check.py" selftest)
    # the Android packaging gate on the game data layout hash (tools/android_syms_lines.py
    # layout against port/state_legacy/layout.txt; no build, no game)
    add_test(NAME android_syms_layout COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/test/android_syms_layout_test.py")
    # the Windows layout gate's cause line from the map against
    # port/state_legacy/layout-windows-x64.txt, and game_data_range.c's start pad
    # against the recorded start (no build, no game)
    add_test(NAME android_syms_layout_rows COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/test/android_syms_layout_rows_test.py")
endif()

# the June 2001 demo's VU1 programs against the retail ones (tools/vu_variant_diff.py,
# tools/vu_variant_equiv.py, tools/test/vu1/): vu1_variant_table holds the diff, its
# per-hunk table, the count in vu1_ref.h and the draw flag in agreement (no decomp);
# vu1_variant_diff and vu1_variant_equiv regenerate the diff and the symbolic
# comparison from the decomp's text (ICO_DECOMP_DIR) and compare them byte for byte
# with the committed files; skipped (77) without a decomp or a cpp
set(ICO_DECOMP_DIR "" CACHE PATH "The decomp checkout (ico2/vusrc/*.vsm) for the vu1_variant_diff and vu1_variant_equiv tests")
if(Python3_FOUND AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME vu1_variant_table
             COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/vu_variant_diff.py" --check-table)
    add_test(NAME vu1_variant_diff
             COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/vu_variant_diff.py"
                     --check "${CMAKE_SOURCE_DIR}/tools/test/vu1/jun26_vs_pal.diff")
    add_test(NAME vu1_variant_equiv
             COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/vu_variant_equiv.py"
                     --check "${CMAKE_SOURCE_DIR}/tools/test/vu1/jun26_vs_pal_equiv.txt")
    set_tests_properties(vu1_variant_diff vu1_variant_equiv PROPERTIES SKIP_RETURN_CODE 77
                         ENVIRONMENT "ICO_DECOMP_DIR=${ICO_DECOMP_DIR}")
endif()

# the rc-only tooling's gate (ICO_RC_TOOLS above): the checker's own cases
# and the package scripts' use of it (rc_tools_gate), and this build's
# program holding the rc row's text exactly when ICO_RC_TOOLS is on
# (rc_tools_binary; absent in the default build)
if(Python3_FOUND)
    add_test(NAME rc_tools_gate
             COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_rc_text.py" --selftest)
    # (the row's text is in the menus' tables, which the window build links;
    # a headless rc build is not checked for it). The program is read, never
    # run, so an Android (libmain.so) or other cross build is checked too.
    if(TARGET ico_pc AND (NOT ICO_RC_TOOLS OR NOT ICO_HEADLESS))
        if(ICO_RC_TOOLS)
            set(_ico_rc_expect present)
        else()
            set(_ico_rc_expect absent)
        endif()
        # a headless ico_pc links no renderer, so the native draw's start line
        # the checker asks of every program with one is not in it
        set(_ico_rc_headless "")
        if(ICO_HEADLESS)
            set(_ico_rc_headless --headless)
        endif()
        add_test(NAME rc_tools_binary
                 COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_rc_text.py"
                         ${_ico_rc_headless} --expect ${_ico_rc_expect} "$<TARGET_FILE:ico_pc>")
    endif()
endif()

# the game's .data/.bss ranges (save states; cmake/IcoStateSections.cmake): the
# checker's own cases, and this build's program read with the toolchain's nm
# (not run, so a cross build checks it too): the game's globals, its file
# statics among them, inside the ranges and the port's outside
if(Python3_FOUND)
    add_test(NAME game_data_ranges_selftest
             COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_game_data_ranges.py"
                     --selftest)
    if(TARGET ico_pc AND CMAKE_NM AND NOT APPLE AND NOT ANDROID)
        add_test(NAME game_data_ranges_binary
                 COMMAND "${Python3_EXECUTABLE}" -I
                         "${CMAKE_SOURCE_DIR}/tools/check_game_data_ranges.py"
                         --nm "${CMAKE_NM}" "$<TARGET_FILE:ico_pc>")
    endif()
endif()

# On arm64 Android (and arm64 Linux) the movie decoder
# (port/fmv, Ittiam libmpeg2) uses the library's own NEON routines, which are
# assembly: the language is enabled here, in the top directory, as CMake
# asks.  Apple and Windows arm64 keep the C routines (the library's
# assembly is written for ELF).
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|AARCH64)$" AND NOT APPLE AND NOT WIN32)
    enable_language(ASM)
    set(ICO_LIBMPEG2_NEON ON)
else()
    set(ICO_LIBMPEG2_NEON OFF)
endif()

# ico_copy_sdl3_dll(<target>...): on Windows, SDL3.dll beside each program,
# so it runs from the build directory. One copy rule a directory, which the
# directory's programs depend on: a copy after each program's own link put
# up to 71 copies of the one file into port/render at once, and one of them
# failed in CI (run 44413124008, "Error copying file (if different)").
# SDL3::SDL3-shared is found by port/rhi and made global there, so call this
# after port/rhi is configured (or from a deferred function).
function(ico_copy_sdl3_dll)
    if(WIN32 AND TARGET SDL3::SDL3-shared)
        foreach(t IN LISTS ARGN)
            get_target_property(dir ${t} RUNTIME_OUTPUT_DIRECTORY)
            if(NOT dir)
                get_target_property(dir ${t} BINARY_DIR)
            endif()
            string(MD5 h "${dir}")
            string(SUBSTRING "${h}" 0 8 h)
            set(copy ico_sdl3_dll_${h})
            if(NOT TARGET ${copy})
                add_custom_command(OUTPUT "${dir}/SDL3.dll"
                                   COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                                           "$<TARGET_FILE:SDL3::SDL3-shared>" "${dir}/SDL3.dll"
                                   DEPENDS "$<TARGET_FILE:SDL3::SDL3-shared>"
                                   VERBATIM)
                add_custom_target(${copy} DEPENDS "${dir}/SDL3.dll")
            endif()
            add_dependencies(${t} ${copy})
        endforeach()
    endif()
endfunction()

# The libraries, DXC and the validation layer tools/fetch_deps.sh fetches
set(ICO_DEPS_DIR "${CMAKE_SOURCE_DIR}/tools/toolchain/deps" CACHE PATH
    "Prefix of the dependencies tools/fetch_deps.sh installs")

# the SPIR-V gate over the shaders the build compiled (port/shaders,
# tools/check_spirv.py): vertex shaders in v0.5.2's forms (no vector of
# booleans, no any()/all(), no boolean select) and opcode envelope (no loop,
# no dot, no logical-not-equal, no undef), every module within its size
# budget (the sizes and the shape census printed), no array-typed values, no
# local arrays in a vertex shader, every header at SPIR-V 1.0 (the Vulkan 1.0
# target), no VU module reading an integer lane through a float load (intlane:
# an OpBitcast of a float a buffer load produced; issues 163/164)
if(Python3_FOUND AND EXISTS "${ICO_DEPS_DIR}/dxc/bin/dxc")
    add_test(NAME spirv_check COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_spirv.py" --sizes "${CMAKE_BINARY_DIR}/shaders")
endif()

# the FXC gate over the HLSL text (tools/check_hlsl_fxc.py): no word FXC reserves
# (pass, sample, line, ...) as a declared identifier. The Direct3D 11 backend
# compiles the shaders with D3DCompile at run time, which DXC-built backends
# do not exercise. Needs only Python.
if(Python3_FOUND)
    # the vendored headers fsr1.hlsl includes are named: the scan of a
    # directory takes only .hlsl and .hlsli
    add_test(NAME hlsl_fxc_check COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/check_hlsl_fxc.py" "${CMAKE_SOURCE_DIR}/port/shaders"
             "${CMAKE_SOURCE_DIR}/port/third_party/fsr1/ffx_a.h" "${CMAKE_SOURCE_DIR}/port/third_party/fsr1/ffx_fsr1.h")
endif()

# --- port/core: the game region (config/regions.txt) -------------------------
add_subdirectory(port/core)

# --- port/math: the VU0 maths in C and the newlib copies ---------------------
add_subdirectory(port/math)

add_subdirectory(port/data)
add_subdirectory(port/null)

# --- The port's modules -----------------------------------------------------
add_subdirectory(port/platform)
add_subdirectory(port/test)
add_subdirectory(port/rhi)

# gles_probe: whether this host's OpenGL ES runs the game (gles_probe.c), on
# its own EGL context (llvmpipe on the build hosts), its cache, and a hard
# requirement faked away (ICO_GL_FAKE_NO_EXT); skipped without libEGL or
# libGLESv2 (libgles2).  Here, after port/rhi: the condition reads its target
# (inside port/platform, read before port/rhi, the test was never made)
if(TARGET ico_rhi_opengl AND CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
    add_executable(gles_probe_test port/platform/test/gles_probe_test.c port/platform/gles_probe.c
                   port/platform/gles_library.c
                                   port/platform/gl_switch_rule.c
                                   ${CMAKE_SOURCE_DIR}/port/rhi/gl/gl_es_needs.c)
    target_compile_options(gles_probe_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_include_directories(gles_probe_test PRIVATE ${CMAKE_SOURCE_DIR}/port/platform)
    target_link_libraries(gles_probe_test PRIVATE ${CMAKE_DL_LIBS})
    if(ICO_RUN_TESTS)
        add_test(NAME gles_probe COMMAND gles_probe_test)
        set_tests_properties(gles_probe PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()
add_subdirectory(port/shaders)
add_subdirectory(port/render)
add_subdirectory(port/audio)
add_subdirectory(port/game)
# after port/render, which finds SDL3 (input_sdl.c is the window build's)
add_subdirectory(port/input)
add_subdirectory(port/config)
add_subdirectory(port/save)
add_subdirectory(port/fmv)
add_subdirectory(port/ui) # runtime text, layout extension, popups, the menus
# The one network path (HTTPS to RetroAchievements, the system's TLS) and
# RetroAchievements in casual mode only: rcheevos, its wrapper and the glue
# between them, built and tested, not linked into ico_pc yet
# (port/net/CMakeLists.txt, port/ra/CMakeLists.txt)
add_subdirectory(port/net)
add_subdirectory(port/ra)
# The diagnostic program for Linux (ico_pc_diagnose) and its tests, desktop
# Linux only (port/diagnose/CMakeLists.txt; docs/port/DIAGNOSE.md)
add_subdirectory(port/diagnose)
include(port/platform/window_events.cmake) # the window system's events' lines
include(port/platform/window_pictures.cmake) # F12's files on a worker

# --- The window build: ico_pc on port/render --------------------------------
if(TARGET ico_pc AND NOT ICO_HEADLESS)
    if(NOT TARGET ico_render OR NOT TARGET SDL3::SDL3)
        message(FATAL_ERROR "The window build of ico_pc needs port/render (DXC, Vulkan-Headers, "
                            "volk) and SDL3 for this target: run tools/fetch_deps.sh, or "
                            "configure with -DICO_HEADLESS=ON")
    endif()
    # whether this device can run OpenGL ES, for the Graphics API row
    # (port/platform/gles_probe.c): EGL and OpenGL ES opened at run time, the
    # OpenGL library's own requirement table (gl/gl_es_needs.c)
    # The file is in every window build (window_gles_probe.c calls it): off
    # Linux and Android it is its cache text and a "no context" answer alone,
    # with nothing of the OpenGL library's (macOS and iOS have no such library)
    target_sources(ico_pc PRIVATE port/platform/gles_probe.c)
    if(TARGET ico_rhi_opengl)
        target_compile_definitions(ico_pc PRIVATE ICO_GLES_PROBE=1)
        target_link_libraries(ico_pc PRIVATE ${CMAKE_DL_LIBS})
    else()
        target_compile_definitions(ico_pc PRIVATE ICO_GLES_PROBE_OFF=1)
    endif()
    target_sources(ico_pc PRIVATE port/platform/window_host.c port/platform/window_switch.c
                                  port/platform/video_start.c
                                  port/platform/window_gles.c
                                  port/platform/window_soft.c
                                  port/platform/start_guard_host.c
                                  port/platform/window_gfx_restart.c
                                  port/platform/window_gles_probe.c
                                  port/platform/window_pictures.c port/platform/window_pump.c
                                  port/platform/shot_work.c port/platform/shot_write.c
                                  port/platform/view_block.c port/platform/window_view_block.c
                                  port/platform/window_resize.c port/platform/window_made.c
                                  port/platform/window_text.c
                                  port/platform/window_video.c port/platform/window_lines.c
                                  port/platform/window_own.c port/platform/window_x_lost.c
                                  port/platform/window_pipeline_skip.c
                                  port/platform/window_robust.c
                                  port/platform/window_loss.c
                                  port/platform/window_patience.c
                                  port/platform/window_bones.c
                                  port/platform/window_pipe_finish.c
                                  port/platform/window_display_rate.c
                                  port/platform/window_settle.c
                                  port/platform/window_place.c
                                  port/platform/window_present_fallback.c
                                  port/platform/window_stall.c
                                  port/platform/window_long_call.c port/platform/long_call.c
                                  port/platform/window_events.c port/platform/window_diag.c
                                  port/platform/window_shot_note.c port/platform/shot_note.c
                                  port/platform/window_shortcuts.c
                                  port/platform/window_speed.c
                                  port/platform/window_thermal.c
                                  port/platform/window_perf_rank.c
                                  port/platform/pic_log_live.c
                                  port/platform/window_perf_hint.c
                                  port/platform/window_clock_trap.c
                                  port/platform/window_disc.c port/platform/window_blended.c
                                  port/platform/window_pause.c
                                  port/platform/window_present.c port/platform/render_thread.c
                                  port/platform/window_start.c port/platform/start_screen_draw.c
                                  port/platform/start_letters.c
                                  port/platform/start_letters_parse.c
                                  port/platform/start_letters_draw.c
                                  port/platform/start_letters_disc.c
                                  port/platform/start_letters_pack.c
                                  port/platform/start_symbol_draw.c
                                  port/platform/start_music_host.c
                                  port/platform/start_music_wire.c
                                  port/platform/window_sweep.c port/platform/dump_zip.c
                                  port/platform/dump_auto.c port/platform/window_dump_auto.c
                                  port/platform/window_keep_block.c port/platform/slow_arm.c
                                  port/platform/upscale_pictures.c
                                  port/platform/upscale_pictures_arm.c
                                  port/platform/backup_host.c port/platform/app_icon_host.c
                                  port/platform/app_icon_window.c)
    # the start-up screen's state and layout (port/platform/start_screen.h),
    # shared with the OpenGL backend's shaderless screen
    target_link_libraries(ico_pc PRIVATE ico_start_screen)
    if(ICO_RC_TOOLS AND ANDROID)
        # an rc build's Share a bug report: the files it offers (share_report.h),
        # the frames of the opening it saves by itself (window_capture.h),
        # the bench that measures kept frames (window_bench.h) and the live
        # picture check run with it (window_live.h)
        target_sources(ico_pc PRIVATE port/platform/share_report.c
                                      port/platform/window_capture.c
                                      port/platform/capture_trigger.c
                                      port/platform/window_bench.c
                                      port/platform/bench_plan.c
                                      port/platform/bench_rows.c
                                      port/platform/bench_pic.c
                                      port/platform/bench_live.c
                                      port/platform/window_live.c
                                      port/render/rd_bench_run.c
                                      port/render/rd_bench_live.c
                                      port/render/rd_bench_why.c)
        # the remote a host drives the phone through over adb: commands in,
        # the status and the bench's manifest out (window_remote.h,
        # docs/port/ANDROID_REMOTE.md), the rc paths' states it reports
        # (rd_rc_paths.h), and the title's presses of issue 179's test build
        # it reuses (diag179_plan.c, in the renderer's library already in
        # that variant)
        target_sources(ico_pc PRIVATE port/platform/window_remote.c
                                      port/platform/remote_cmd.c
                                      port/platform/remote_status.c
                                      port/render/rd_rc_paths.c)
        # the blind test the remote runs (window_blind.h, blind_ab.h,
        # docs/port/PICTURE_GATE.md): a switch flipped at random while the
        # game plays, the owner's "I saw it change" inputs logged
        target_sources(ico_pc PRIVATE port/platform/window_blind.c
                                      port/platform/blind_ab.c)
        # the remote's fingers on the touch screen (remote_touch.h): their
        # places on the touch layout, put into input_sdl.c's touch handling
        target_sources(ico_pc PRIVATE port/input/remote_touch.c)
        # the held frames the remote asks for: named moments and each
        # stage's slowest picture kept for the bench (window_held.h,
        # bench_held.h)
        target_sources(ico_pc PRIVATE port/platform/window_held.c
                                      port/platform/bench_held.c)
        if(NOT ICO_DIAG179)
            target_sources(ico_pc PRIVATE port/platform/diag179_plan.c)
        endif()
        if(ICO_DIAG179)
            # issue 179's test build (window_diag179.h), in place of the bench
            target_sources(ico_pc PRIVATE port/platform/window_diag179.c)
        endif()
    endif()
    # The display's vblanks for the vsync lock's log (display_clock.h): a
    # DXGI output's on Windows, none elsewhere
    if(WIN32)
        # and the window's messages for the event pump's long-call lines,
        # the display and the computer kept awake (window_pump_win.h), and
        # the exe's own icon: its stamp read at start, the helper
        # tools/ico_icon_stamp.c started at the end (app_icon_exe.h)
        target_sources(ico_pc PRIVATE port/platform/display_clock_win.c
                                      port/platform/window_pump_win.c
                                      port/platform/app_icon_exe.c port/platform/icon_stamp.c)
    else()
        target_sources(ico_pc PRIVATE port/platform/display_clock_none.c)
    endif()
    # ico_texpack_export: Options > Extras > Export textures (texpack_export.h)
    target_link_libraries(ico_pc PRIVATE ico_render ico_texpack_export ico_miniz SDL3::SDL3)
    if(NOT ANDROID AND NOT APPLE)
        # Extras > Add to Steam: Windows, Linux and the Steam Deck (window_host.c
        # offers the row on the same platforms)
        target_sources(ico_pc PRIVATE port/platform/steam_shortcut.c)
    endif()
    if(UNIX AND NOT ANDROID AND NOT APPLE)
        # Extras > Add to the applications menu: Linux only in v0.11.0
        target_sources(ico_pc PRIVATE port/platform/desktop_entry.c port/platform/desktop_icon.c
                                      port/platform/desktop_host.c)
        # the graphics device's access at every Linux start (issue 243;
        # gpu_access_linux.h, its body Linux only)
        target_sources(ico_pc PRIVATE port/platform/gpu_access_linux.c)
    endif()
    # ChromeOS's Linux: the game's own way to the graphics chip
    # (card_route.h).  The glue builds everywhere (stubs off a Linux
    # desktop); the check child's code and its runner on Linux alone
    target_sources(ico_pc PRIVATE port/platform/card_route_host.c)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ANDROID)
        target_sources(ico_pc PRIVATE port/platform/gfx_check.c port/platform/gfx_fill.c
                                      port/diagnose/dg_child.c)
    endif()
    if(NOT ANDROID AND NOT APPLE)
        if(WIN32)
            target_link_libraries(ico_pc PRIVATE advapi32)
        endif()
    endif()
    if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
        # The image base (issue 218; docs/BUILDING.md, "Apple image base"): the
        # linker puts __TEXT just above the 4 GB __PAGEZERO, so every address
        # of the program has the upper half 1, and in a later run the save
        # state scan cannot tell them from the game's pairs of 32-bit numbers
        # (port/platform/state_reloc.h ICO_STATE_SCAN_HIGH_MIN): a state loaded
        # in a later run continues from its checkpoint, as on iOS.  Linking
        # __TEXT alone at a high address (-segaddr,__TEXT,0x2A1D60000000) does
        # not link: the other segments stay low and the code's ADRPs cannot
        # reach them (CI run 44165235932: "ADRP out of range"); ld ignores
        # -image_base for a position-independent program and holds
        # -pagezero_size to 4 GB with chained fixups.  tools/macho_image_check.py
        # stays for the day a whole image can be placed high.
        # The Dock icon of the running program (app_icon_window.h): Objective-C
        # on AppKit; SDL's Cocoa windows have no icon of their own
        enable_language(OBJC)
        target_sources(ico_pc PRIVATE port/platform/macos/app_icon_mac.m)
        target_link_libraries(ico_pc PRIVATE "-framework AppKit")
    endif()
    if(ANDROID)
        # The player's own graphics driver (Options > Graphics
        # driver), loaded with libadrenotools (BSD-2-Clause, Billy Laws;
        # with liblinkernsbypass, docs/THIRD_PARTY.md), the source
        # tools/fetch_android.sh pins (ICO_ADRENOTOOLS_SRC in
        # tools/toolchain/android.env). It is C++: the program links the
        # NDK's static C++ runtime (ANDROID_STL c++_static in the toolchain
        # file and android/app/build.gradle). Its hook libraries (main_hook,
        # hook_impl, file_redirect_hook) are their own .so files, built
        # because Gradle names them as targets and packed beside libmain.so.
        # -DICO_ADRENOTOOLS_SRC=<dir> overrides; else android.env's, read at
        # every configure so a new pin is picked up
        if(NOT ICO_ADRENOTOOLS_SRC)
            set(_ico_android_env "${CMAKE_SOURCE_DIR}/tools/toolchain/android.env")
            if(EXISTS "${_ico_android_env}")
                file(STRINGS "${_ico_android_env}" _ico_adt_line REGEX "^ICO_ADRENOTOOLS_SRC=")
                string(REGEX REPLACE "^ICO_ADRENOTOOLS_SRC=\"?([^\"]*)\"?$" "\\1"
                                     ICO_ADRENOTOOLS_SRC "${_ico_adt_line}")
            endif()
        endif()
        if(NOT EXISTS "${ICO_ADRENOTOOLS_SRC}/CMakeLists.txt"
           OR NOT EXISTS "${ICO_ADRENOTOOLS_SRC}/lib/linkernsbypass/CMakeLists.txt")
            message(FATAL_ERROR "The Android build needs libadrenotools at "
                                "\"${ICO_ADRENOTOOLS_SRC}\": run tools/fetch_android.sh")
        endif()
        enable_language(CXX)
        # The sanitizer build instruments libmain.so alone: libadrenotools'
        # hook libraries are loaded into a linker namespace of their own
        # (the player's driver), where the sanitizer's runtime is not, so
        # the library's folder is added without the -fsanitize options and
        # they are put back after it (the static adrenotools library inside
        # libmain.so is then plain code, which the runtime allows)
        if(ICO_SANITIZE)
            get_directory_property(_ico_san_copts COMPILE_OPTIONS)
            get_directory_property(_ico_san_lopts LINK_OPTIONS)
            set(_ico_plain_copts ${_ico_san_copts})
            set(_ico_plain_lopts ${_ico_san_lopts})
            list(FILTER _ico_plain_copts EXCLUDE REGEX "^-f(no-)?sanitize")
            list(FILTER _ico_plain_lopts EXCLUDE REGEX "^-f(no-)?sanitize")
            set_directory_properties(PROPERTIES COMPILE_OPTIONS "${_ico_plain_copts}"
                                                LINK_OPTIONS "${_ico_plain_lopts}")
        endif()
        add_subdirectory("${ICO_ADRENOTOOLS_SRC}" adrenotools EXCLUDE_FROM_ALL)
        if(ICO_SANITIZE)
            set_directory_properties(PROPERTIES COMPILE_OPTIONS "${_ico_san_copts}"
                                                LINK_OPTIONS "${_ico_san_lopts}")
        endif()
        # liblinkernsbypass finds the linker's internal dlopen by walking the
        # machine code of libdl's dlopen, and did so in a constructor: at the
        # load of libmain.so, on every device, whether or not a driver of the
        # player's is ever opened. On a Pixel 10 Pro Fold's Android 17 preview
        # (DP11.261030.003) the walk lands on the wrong instruction and the
        # game ended with SIGILL before its first line (resolve_linker_symbols,
        # android_linker_ns.cpp:166, called from the linker's
        # call_constructors). The walk now runs the first time the library is
        # asked whether it is ready (linkernsbypass_load_status, which
        # adrenotools_open_libvulkan asks first): only where a driver of the
        # player's is opened. The pinned source is not changed: the build
        # compiles a copy with the two places rewritten, and stops if the
        # pinned text is no longer what this was written against.
        set(_ico_nsb_src "${ICO_ADRENOTOOLS_SRC}/lib/linkernsbypass/android_linker_ns.cpp")
        set(_ico_nsb_out "${CMAKE_CURRENT_BINARY_DIR}/ico_linkernsbypass/android_linker_ns.cpp")
        file(READ "${_ico_nsb_src}" _ico_nsb)
        set(_ico_nsb_ctor "__attribute__((constructor)) static void resolve_linker_symbols() {")
        set(_ico_nsb_status "bool linkernsbypass_load_status() {\n    return lib_loaded;\n}")
        string(FIND "${_ico_nsb}" "${_ico_nsb_ctor}" _ico_nsb_at_ctor)
        string(FIND "${_ico_nsb}" "${_ico_nsb_status}" _ico_nsb_at_status)
        if(_ico_nsb_at_ctor LESS 0 OR _ico_nsb_at_status LESS 0)
            message(FATAL_ERROR "liblinkernsbypass's android_linker_ns.cpp is not the text the "
                                "load-time constructor's removal was written against "
                                "(${_ico_nsb_src}): see CMakeLists.txt")
        endif()
        string(REPLACE "${_ico_nsb_ctor}" "static void resolve_linker_symbols() {"
                       _ico_nsb "${_ico_nsb}")
        string(REPLACE "${_ico_nsb_status}"
                       "static void resolve_linker_symbols();\nbool linkernsbypass_load_status() {\n    static bool ico_tried;\n    if (!ico_tried) {\n        ico_tried = true; /* once, on the thread that opens the driver */\n        resolve_linker_symbols();\n    }\n    return lib_loaded;\n}"
                       _ico_nsb "${_ico_nsb}")
        set(_ico_nsb_old "")
        if(EXISTS "${_ico_nsb_out}")
            file(READ "${_ico_nsb_out}" _ico_nsb_old)
        endif()
        if(NOT _ico_nsb_old STREQUAL _ico_nsb)
            file(WRITE "${_ico_nsb_out}" "${_ico_nsb}")
        endif()
        # A library of its own for libmain.so (through adrenotools). The
        # pinned `linkernsbypass` target stays as it is for libhook_impl.so,
        # which links it too and calls its namespace functions without asking
        # linkernsbypass_load_status first: there the constructor has to stay
        # (that library is loaded only while a driver of the player's is
        # opened, after libmain.so's own search succeeded).
        add_library(ico_linkernsbypass_lazy STATIC
                    "${_ico_nsb_out}"
                    "${ICO_ADRENOTOOLS_SRC}/lib/linkernsbypass/elf_soname_patcher.cpp")
        target_compile_options(ico_linkernsbypass_lazy PRIVATE -Wall -Wextra)
        target_link_libraries(ico_linkernsbypass_lazy android dl)
        target_include_directories(ico_linkernsbypass_lazy PUBLIC
                                   "${ICO_ADRENOTOOLS_SRC}/lib/linkernsbypass")
        foreach(_ico_nsb_prop LINK_LIBRARIES INTERFACE_LINK_LIBRARIES)
            get_target_property(_ico_nsb_libs adrenotools ${_ico_nsb_prop})
            if(NOT "linkernsbypass" IN_LIST _ico_nsb_libs)
                message(FATAL_ERROR "libadrenotools no longer links linkernsbypass by that name "
                                    "(${_ico_nsb_prop}: ${_ico_nsb_libs}): see CMakeLists.txt")
            endif()
            list(TRANSFORM _ico_nsb_libs REPLACE "^linkernsbypass$" "ico_linkernsbypass_lazy")
            set_target_properties(adrenotools PROPERTIES ${_ico_nsb_prop} "${_ico_nsb_libs}")
        endforeach()
        target_sources(ico_pc PRIVATE port/platform/gpu_driver.c
                                      port/platform/android/gpu_driver_android.c)
        target_link_libraries(ico_pc PRIVATE adrenotools ico_json ico_miniz)
        set_target_properties(ico_pc PROPERTIES LINKER_LANGUAGE CXX)
    endif()
    ico_copy_sdl3_dll(ico_pc)
endif()

# --- host_fs for every target that compiles host_config.c -------------------
# and, on Windows, the libraries of its file dialog and message box
function(ico_link_host_fs dir)
    get_property(targets DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(t IN LISTS targets)
        get_target_property(type ${t} TYPE)
        if(type MATCHES "^(EXECUTABLE|STATIC_LIBRARY|SHARED_LIBRARY)$")
            get_target_property(srcs ${t} SOURCES)
            if(srcs MATCHES "host_config\\.c")
                target_link_libraries(${t} PRIVATE ico_host_fs)
                if(WIN32)
                    target_link_libraries(${t} PRIVATE comdlg32 user32)
                endif()
            endif()
        endif()
    endforeach()
    get_property(subdirs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
    foreach(d IN LISTS subdirs)
        ico_link_host_fs("${d}")
    endforeach()
endfunction()
ico_link_host_fs("${CMAKE_SOURCE_DIR}")

# --- ico_region for every program that compiles game sources -----------------
# The game code reads the region's index, ico_region (ico2/common/include/
# region.h), which port/core's ico_region defines: ico_pc has it with
# ico_game (above), and each test program that compiles a source from ico2/
# links it here, so one added later is covered (deferred: some directories
# create their test programs in deferred calls, registered before this one)
function(ico_link_region dir)
    get_property(targets DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
    foreach(t IN LISTS targets)
        get_target_property(type ${t} TYPE)
        if(NOT type MATCHES "^(EXECUTABLE|SHARED_LIBRARY)$")
            continue()
        endif()
        get_target_property(srcs ${t} SOURCES)
        get_target_property(tdir ${t} SOURCE_DIR)
        foreach(src IN LISTS srcs)
            if(src MATCHES "^\\$<")
                continue()
            endif()
            get_filename_component(abs "${src}" ABSOLUTE BASE_DIR "${tdir}")
            string(FIND "${abs}" "${CMAKE_SOURCE_DIR}/ico2/" at)
            if(at EQUAL 0)
                target_link_libraries(${t} PRIVATE ico_region)
                break()
            endif()
        endforeach()
    endforeach()
    get_property(subdirs DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
    foreach(d IN LISTS subdirs)
        ico_link_region("${d}")
    endforeach()
endfunction()
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL ico_link_region "${CMAKE_SOURCE_DIR}")

# The test programs build with `--target tests`, not with `all` (cmake/IcoTests.cmake)
# (deferred: some directories create their test programs in deferred calls)
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL ico_finalize_tests)
