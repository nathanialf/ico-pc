# port/ra: RetroAchievements in casual mode only (docs/port/RA.md).
#
# rcheevos (MIT, port/third_party/rcheevos, docs/THIRD_PARTY.md): the files
# rc_client needs, upstream's as released, warnings off, without the disc
# hashing (RC_CLIENT_SUPPORTS_HASH) and the external or RAIntegration
# clients. Its mutex is pthreads (Windows: a critical section), its value
# arithmetic uses fmod.
set(_rc "${CMAKE_SOURCE_DIR}/port/third_party/rcheevos")
add_library(ico_rcheevos STATIC
    "${_rc}/src/rc_client.c"
    "${_rc}/src/rc_compat.c"
    "${_rc}/src/rc_util.c"
    "${_rc}/src/rc_version.c"
    "${_rc}/src/rapi/rc_api_common.c"
    "${_rc}/src/rapi/rc_api_info.c"
    "${_rc}/src/rapi/rc_api_runtime.c"
    "${_rc}/src/rapi/rc_api_user.c"
    "${_rc}/src/rcheevos/alloc.c"
    "${_rc}/src/rcheevos/condition.c"
    "${_rc}/src/rcheevos/condset.c"
    "${_rc}/src/rcheevos/consoleinfo.c"
    "${_rc}/src/rcheevos/format.c"
    "${_rc}/src/rcheevos/lboard.c"
    "${_rc}/src/rcheevos/memref.c"
    "${_rc}/src/rcheevos/operand.c"
    "${_rc}/src/rcheevos/richpresence.c"
    "${_rc}/src/rcheevos/runtime.c"
    "${_rc}/src/rcheevos/runtime_progress.c"
    "${_rc}/src/rcheevos/trigger.c"
    "${_rc}/src/rcheevos/value.c"
    "${_rc}/src/rhash/md5.c")
target_include_directories(ico_rcheevos PUBLIC "${_rc}/include")
target_compile_options(ico_rcheevos PRIVATE -w)
target_link_libraries(ico_rcheevos PUBLIC Threads::Threads)
if(NOT WIN32)
    target_link_libraries(ico_rcheevos PUBLIC m)
endif()

# The wrapper: hardcore off and unreachable, every request checked for it,
# memory through an ico_gs_peek-shaped function, the network through a
# send function. The program links it through ico_ra_host (below).
add_library(ico_ra STATIC ra_client.c)
# PRIVATE ${_rc}/src: rc_client_internal.h and rcheevos/rc_internal.h, for
# the loaded set's memory references (ico_ra_set_address)
target_include_directories(ico_ra PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" PRIVATE "${_rc}/src")
target_compile_options(ico_ra PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(ico_ra PRIVATE ico_rcheevos)

# A fake server behind the send function (sign-in, the set, the session,
# the unlocks) and two of the European disc's peek rows: each unlock asked
# for once, h=0 on every request, the User-Agent, the unserved address
# listed once, the hardcore check, the header offering no hardcore
# switch (it reads ra_client.h), and ico_ra_destroy ending a queued load
# and a waiting unlock. CPU only, no network.
add_executable(ra_client_test test/ra_client_test.c)
target_compile_options(ra_client_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(ra_client_test PRIVATE ico_ra)
if(ICO_RUN_TESTS)
    add_test(NAME ra_client
             COMMAND ra_client_test "${CMAKE_CURRENT_SOURCE_DIR}/ra_client.h")
endif()

# rc_client's server calls through the network layer's queue (ra_net.c,
# port/net): the send function and the answers from ico_net_pump. The
# program links it through ico_ra_host (below).
add_library(ico_ra_net STATIC ra_net.c)
target_include_directories(ico_ra_net PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(ico_ra_net PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(ico_ra_net PUBLIC ico_ra ico_net)

# The glue with a fake backend in the process (no network): a sign-in
# through the queue, answered from the pump only; the status mapping; no
# answer failing the sign-in; shutdown in order answering once; the
# operating system text and the User-Agent made from it.
add_executable(ra_net_test test/ra_net_test.c)
target_compile_options(ra_net_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(ra_net_test PRIVATE ico_ra_net)
if(ICO_RUN_TESTS)
    add_test(NAME ra_net COMMAND ra_net_test)
endif()

# RetroAchievements in the running game (ra_host.h for the settings page,
# ra_host_port.h for the program): the account's state, the account's file
# (ra_account.c), the disc's hash (ra_hash.c, rcheevos's MD5), the queue and
# the client made only once someone is signed in or an account is kept, the
# set's frames, the unlock notices and the progress in save states.
add_library(ico_ra_host STATIC ra_host.c ra_account.c ra_hash.c)
target_include_directories(ico_ra_host PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" PRIVATE "${_rc}/src")
target_compile_options(ico_ra_host PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(ico_ra_host PUBLIC ico_ra_net ico_host_fs ico_thread PRIVATE ico_rcheevos)

# The program's wiring (ra_host_live.c: ico_gs_peek, the user folder, the
# package label, the mounted disc's hash, the popup, the save state's block)
if(TARGET ico_pc)
    target_sources(ico_pc PRIVATE ra_host_live.c)
    target_link_libraries(ico_pc PRIVATE ico_ra_host)
    if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
        # the account's folder out of iCloud and device backups (Objective-C,
        # NSURLIsExcludedFromBackupKey; OBJC is enabled at the top on Apple;
        # Foundation comes through port/net's ico_net)
        target_sources(ico_pc PRIVATE ra_account_apple.m)
    endif()
endif()

# The host with a fake backend in the process (no network), a fake hash and
# popup, two of the European disc's peek rows, the account's file in the
# test's folder: unavailable and signed out make nothing and send nothing;
# password and token sign-in, a refused and an unanswered token; the set's
# load and its address summary, an unknown disc; an unlock's one notice;
# progress through the save state's block, and through a whole state file
# (port/platform's registry and state file: state_file_round_trip); sign-out;
# shutdown with a request held, and as the set's last answer arrives; the
# log never holds the password, the token or a request body. Off Windows a
# failing run prints the end of its log (a sanitizer's report is in it).
add_executable(ra_host_test test/ra_host_test.c)
target_compile_options(ra_host_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(ra_host_test PRIVATE ico_ra_host ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME ra_host COMMAND ra_host_test "${CMAKE_CURRENT_BINARY_DIR}")
endif()
