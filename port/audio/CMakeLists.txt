# port/audio: the software SPU2. Integer-only
# code with no platform dependencies; the sndn2 host and the SDL output sit
# on top of it (ico_sndn2, below).
add_library(ico_audio STATIC
    adpcm.c
    audio_lock.c
    spu2.c
    spu2_sd.c
    spu2_tables.c
    stream_follow.c
    lead_follow.c
    volume.c
    mix_gain.c)
target_include_directories(ico_audio PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_options(ico_audio PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})

add_executable(adpcm_test test/adpcm_test.c)
target_compile_options(adpcm_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(adpcm_test PRIVATE ico_audio)

# spu2_test's encoder and frequency checks use libm (test-only; the checksum
# scene is integer-only).
add_executable(spu2_test test/spu2_test.c)
target_compile_options(spu2_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(spu2_test PRIVATE ico_audio)
if(NOT WIN32)
    target_link_libraries(spu2_test PRIVATE m)
endif()

add_executable(volume_test test/volume_test.c)
target_compile_options(volume_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(volume_test PRIVATE ico_audio)

# mix_gain_test: the music, effects and film gains on the voice volume
# words (mix_gain.h): the identity at 100 %, the scaling, sweep words, the
# cache and its re-issue
add_executable(mix_gain_test test/mix_gain_test.c)
target_compile_options(mix_gain_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(mix_gain_test PRIVATE ico_audio)

# adpcm_slots_test: the request daemon's full-slot rule: a stream
# already fading out is closed at once and gives its slot up, else the PS2's
# path runs.  The game's adpcm_init.c with the driver and disc stubbed.
ico_include_dirs(fumi _ico_adpcm_slots_incs)
add_executable(adpcm_slots_test test/adpcm_slots_test.c)
target_include_directories(adpcm_slots_test PRIVATE ${_ico_adpcm_slots_incs}
                           "${CMAKE_SOURCE_DIR}/port/include")
target_compile_definitions(adpcm_slots_test PRIVATE ICO_HOST=1)
target_compile_options(adpcm_slots_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})

if(ICO_RUN_TESTS)
    add_test(NAME adpcm_slots COMMAND adpcm_slots_test)
    add_test(NAME volume COMMAND volume_test)
    add_test(NAME mix_gain COMMAND mix_gain_test)
    add_test(NAME adpcm COMMAND adpcm_test)
    add_test(NAME spu2 COMMAND spu2_test)
endif()

# --- The Sg sequencer, the SNDN2DRV host and the output ---------------------
# sce/libsndn2/sound.c is the EE sequencer the game calls (the decomp's
# libsndn2.a(sound.o), kept upstream like ico2/); it is decomp-shaped game
# code, so it takes the game's warning set and ICO_HOST.
# sndn2_host.c and stream.c are the IOP driver behind its RPC; audio_host.c
# renders the SPU2 once per vsync into the sinks (wav.c, and out_sdl.c in
# the window build when SDL3 is there).
add_library(ico_sndn2 STATIC
    "${CMAKE_SOURCE_DIR}/sce/libsndn2/sound.c"
    sndn2_host.c
    libsd_irx.c
    stream.c
    stream_watch.c
    audio_host.c
    start_music.c
    wav.c)
target_include_directories(ico_sndn2
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${CMAKE_SOURCE_DIR}/sce/libsndn2" "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(ico_sndn2 PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
set_source_files_properties("${CMAKE_SOURCE_DIR}/sce/libsndn2/sound.c" PROPERTIES
    COMPILE_DEFINITIONS "ICO_HOST=1"
    COMPILE_OPTIONS "${ICO_GAME_WARNINGS};-Wno-sign-compare;-Wno-unused-parameter;-Wno-unused-variable;-Wno-unused-but-set-variable;-Wno-pointer-sign")
target_link_libraries(ico_sndn2 PUBLIC ico_audio ico_port_data ico_platform ico_options)
if(NOT WIN32)
    target_link_libraries(ico_sndn2 PUBLIC m) # exp2 for the pitch table fallback
endif()
if(NOT ICO_HEADLESS AND TARGET SDL3::SDL3)
    target_sources(ico_sndn2 PRIVATE out_sdl.c)
    target_compile_definitions(ico_sndn2 PRIVATE ICO_AUDIO_SDL=1)
    target_link_libraries(ico_sndn2 PUBLIC SDL3::SDL3)
    add_executable(audio_queue_test test/audio_queue_test.c)
    target_compile_options(audio_queue_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(audio_queue_test PRIVATE ico_audio SDL3::SDL3)
    ico_copy_sdl3_dll(audio_queue_test)
    # audio_pull_test: out_sdl.c's pull path on a device-less stream over the
    # real SPU2: a writer thread under the audio lock and a pulling thread
    # render the same frames as one thread; 10 s free-running with the
    # accounting of frames and silence; the ramp out of and into silence
    # when the lock is held; the 10 s line and the mode choice
    add_executable(audio_pull_test test/audio_pull_test.c)
    target_compile_options(audio_pull_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_include_directories(audio_pull_test PRIVATE "${CMAKE_SOURCE_DIR}/sce/libsndn2"
                               "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
    # ico_sndn2's out_sdl object is never pulled: the test includes out_sdl.c
    target_link_libraries(audio_pull_test PRIVATE ico_sndn2 SDL3::SDL3)
    ico_copy_sdl3_dll(audio_pull_test)
    # audio_follow_test: the streamed sound kept with the game when the device
    # is served late (stream_follow.c), out_sdl.c and audio_host.c included,
    # in simulated time; the 10 s line of lost device time
    add_executable(audio_follow_test test/audio_follow_test.c)
    target_include_directories(audio_follow_test PRIVATE "${CMAKE_SOURCE_DIR}/sce/libsndn2"
                               "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
    target_compile_definitions(audio_follow_test PRIVATE ICO_AUDIO_SDL=1)
    target_compile_options(audio_follow_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    # ico_sndn2's audio_host and out_sdl objects are never pulled, as above
    target_link_libraries(audio_follow_test PRIVATE ico_sndn2 SDL3::SDL3)
    ico_copy_sdl3_dll(audio_follow_test)
    # audio_open_test: the start's device open on its own thread (out_sdl.c
    # and audio_host.c included, their waits shortened; the device open
    # replaced by a fake on the dummy driver): adopted in the init, adopted
    # by a later vsync (the game's clock until then), failing, never
    # returning (the 10 s line, the shutdown's bound, the thread left behind)
    add_executable(audio_open_test test/audio_open_test.c
                   "${CMAKE_SOURCE_DIR}/port/platform/host_config.c")
    target_include_directories(audio_open_test PRIVATE "${CMAKE_SOURCE_DIR}/sce/libsndn2"
                               "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
    target_compile_definitions(audio_open_test PRIVATE ICO_AUDIO_SDL=1)
    target_compile_options(audio_open_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    # ico_sndn2's audio_host and out_sdl objects are never pulled: the test
    # defines every symbol they do
    target_link_libraries(audio_open_test PRIVATE ico_sndn2 SDL3::SDL3)
    ico_copy_sdl3_dll(audio_open_test)
    # start_music_host_test: the start-up screen's music, the program's
    # side (port/platform/start_music_host.c) over SDL's events and threads
    # with a fake output and a synthetic track: the delay and fades, the
    # toggle's events taken and the rest left, the release without waiting
    # (the worker's cut of START_MUSIC_CUT_MS, its flush and close, the
    # audio subsystem down only once it is joined), the fade out at the
    # screen's game-next event, the toggle with no main thread call (off,
    # on, on from Off, the setting written once later), nothing started
    # after the event, the window closing while it plays, no disc, a failing
    # open and a read failing mid-stream (tried once), the setting Off; the
    # fake output holds its last frames back until a flush, as SDL's
    # resampling stream does; the device period hint before SDL's audio
    # start, an open that blocks (nothing else waits) and one that never
    # returns (the close gives up after 2 s and the program exits with it
    # left running: the last case); a change's screen with no change session
    # (nothing opened, the game's output untouched) and a change of
    # graphics (the game's output paused before the session's stream and
    # resumed after it, no symbol, the delay from the change screen's draw,
    # a switch back going on, short and Off changes silent); the finish
    # sound from a bank made in memory (port/audio/test/gong_fixture.h) at
    # the bar's finish of a start and of a change (played out after the
    # release with nothing cut, the game's output resumed meanwhile, alone
    # before the delay, none with the setting Off or on a disc without it,
    # cut by the window's close); the arrow keys, a gamepad's Left and
    # Right and a click beside the speaker left alone; the session's
    # volumes read from the config at its begin (Master 80 %, Music 50 %).
    # Every time is the test's own clock's
    # (StartMusicWiring.ticks_ns and wait: the clock stands still until
    # the test moves it, and moves only between two whole looks of the
    # worker), so no outcome is read from the machine's clock and the run
    # takes under a second; start_music_host_slow is the same run with
    # the fake device slow by the machine's clock (ICO_TEST_SLOW_MS: its
    # open 150 ms, each put 1 ms; about 4 s): the same outcomes
    add_executable(start_music_host_test "${CMAKE_SOURCE_DIR}/port/platform/test/start_music_host_test.c"
                   "${CMAKE_SOURCE_DIR}/port/platform/start_music_host.c" start_music.c)
    target_include_directories(start_music_host_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
    target_compile_options(start_music_host_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(start_music_host_test PRIVATE ico_audio ico_start_screen SDL3::SDL3)
    ico_copy_sdl3_dll(start_music_host_test)
    if(ICO_RUN_TESTS)
        add_test(NAME audio_queue COMMAND audio_queue_test)
        add_test(NAME audio_pull COMMAND audio_pull_test)
        add_test(NAME audio_follow COMMAND audio_follow_test)
        add_test(NAME audio_open COMMAND audio_open_test)
        add_test(NAME start_music_host COMMAND start_music_host_test)
        add_test(NAME start_music_host_slow COMMAND start_music_host_test)
        set_tests_properties(start_music_host_slow PROPERTIES ENVIRONMENT "ICO_TEST_SLOW_MS=150")
    endif()
endif()
if(TARGET ico_pc)
    target_link_libraries(ico_pc PRIVATE ico_sndn2)
endif()

# start_music_test: the start-up screen's music without SDL (start_music.c):
# the adpcmFile record, synthetic .int streams decoded (stereo and mono),
# the loop seam, a blank tail, a read error, the level and gain ramp, the
# state (delay, fades, toggles, hidden, the game's start next, the
# release's cut), host_loop.c's release before the game's audio opens, the
# volume's steps, the finish sound (a bank made in memory read, rendered
# and mixed with no clipping), and window_switch.c's change session around
# the renderer's switch (not window_host.c's display change).  Under 0.1 s
add_executable(start_music_test test/start_music_test.c start_music.c)
target_compile_definitions(start_music_test PRIVATE
    ICO_HOST_LOOP_SRC="${CMAKE_SOURCE_DIR}/port/platform/host_loop.c"
    ICO_WINDOW_SWITCH_SRC="${CMAKE_SOURCE_DIR}/port/platform/window_switch.c"
    ICO_WINDOW_HOST_SRC="${CMAKE_SOURCE_DIR}/port/platform/window_host.c")
target_compile_options(start_music_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(start_music_test PRIVATE ico_audio)
if(NOT WIN32)
    target_link_libraries(start_music_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME start_music COMMAND start_music_test)
endif()

add_executable(sndn2_test test/sndn2_test.c)
target_include_directories(sndn2_test PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(sndn2_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(sndn2_test PRIVATE ico_sndn2)
if(ICO_RUN_TESTS)
    # the disc's pitch table is checked when the image is there (else skipped)
    add_test(NAME sndn2 COMMAND sndn2_test "${ICO_DISC_IMAGE}")
endif()

# adpcm_stream_test: the game's adpcm_init.c on the real sequencer, driver
# and SPU2 (the sound-data table, the SPU channels and the disc reader stood
# in for): a stream reopened on faded voices, the ending's six-stream shape,
# a stream of minutes with ring wraps; the stream log lines; a start and the
# refills with several driver ticks between two renders
add_executable(adpcm_stream_test test/adpcm_stream_test.c)
target_include_directories(adpcm_stream_test PRIVATE ${_ico_adpcm_slots_incs}
                           "${CMAKE_SOURCE_DIR}/port/include")
target_compile_definitions(adpcm_stream_test PRIVATE ICO_HOST=1)
target_compile_options(adpcm_stream_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(adpcm_stream_test PRIVATE ico_sndn2)
if(ICO_RUN_TESTS)
    add_test(NAME adpcm_stream COMMAND adpcm_stream_test)
endif()

# libsd_irx_test: the LIBSD.IRX reader on a synthetic module and its
# fallback; the real module is sndn2_test's
add_executable(libsd_irx_test test/libsd_irx_test.c)
target_compile_options(libsd_irx_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(libsd_irx_test PRIVATE ico_sndn2)
if(ICO_RUN_TESTS)
    add_test(NAME libsd_irx COMMAND libsd_irx_test)
endif()

# the voices cut short and called again, for the log (voice_note.c)
include(voice_note.cmake)

# pan_test: the mirror mode's left/right swap of the
# rendered blocks (ico_audio_pan_mirror) and the option it reads
# (host_config.c: the toml writer behind ico_config, as options_test has it)
add_executable(pan_test test/pan_test.c "${CMAKE_SOURCE_DIR}/port/platform/host_config.c")
target_include_directories(pan_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(pan_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(pan_test PRIVATE ico_sndn2)
if(ICO_RUN_TESTS)
    add_test(NAME audio_pan COMMAND pan_test)
endif()

# spu2_bench: `--check` is the 10 s
# render CRC test of five scenes against the frame-by-frame renderer's
# golden values; without arguments it times the render per vsync.
# spu2_prof is the same harness over a copy of the SPU2 built with
# SPU2_PROFILE (per-stage clock_gettime laps); it is not a test.
add_executable(spu2_bench test/spu2_bench.c)
target_compile_options(spu2_bench PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(spu2_bench PRIVATE ico_audio)
add_executable(spu2_prof test/spu2_bench.c adpcm.c spu2.c spu2_sd.c spu2_tables.c)
target_compile_definitions(spu2_prof PRIVATE SPU2_PROFILE=1)
target_compile_options(spu2_prof PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME spu2_render_crc COMMAND spu2_bench --check)
endif()
