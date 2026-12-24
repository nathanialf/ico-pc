# port/input: the input layers: the libpad
# subset (pad_host.c), the pad script reader (pad_script.c, the headless and
# test source), the virtual pad's arithmetic (vpad.c), the binding layer
# (bindings.c, input_config.c), a key let go before the game read the pad
# (key_hold.c), the same for a controller (pad_hold.c), the touch overlay's mapper (touch.c) and the
# mouse camera's capture rule and photo look accumulator (mouse_look.c), the
# camera speed and range the game's hand camera asks for (mouse_camera.c),
# the menus' mouse pointer (pointer.c) and the kind of controller pressed last
# for the button pictures (pad_kind.c), what each connected controller can do
# (pad_caps.c), two inputs per analog trigger (trigger_stages.c), the
# resistance step on a DualSense's staged trigger (trigger_feel.c), the light
# bar's colours and its sender's rules (pad_light.c), and the keyboard's
# second player, Yorda's keys on port 1 (kb2.c), and the shortcuts' press
# latch and log lines (shortcuts.c). The SDL3 device layer
# (input_sdl.c) is part of the window build only; the headless build has no
# SDL dependency.
add_library(ico_input STATIC
    bindings.c
    input_config.c
    input_record.c
    kb2.c
    key_hold.c
    mouse_camera.c
    mouse_look.c
    pad_caps.c
    pad_hold.c
    pad_host.c
    pad_kind.c
    pad_light.c
    pad_script.c
    pointer.c
    shortcuts.c
    touch.c
    touch_edit.c
    touch_gap.c
    touch_gate.c
    trigger_feel.c
    trigger_stages.c
    vpad.c)
target_include_directories(ico_input
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(ico_input PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
# stick fix and mirror are port/game/options.c's
target_link_libraries(ico_input PUBLIC ico_options)
# input_record.c opens its file through host_fs (UTF-8 paths on Windows)
target_link_libraries(ico_input PRIVATE ico_host_fs)
if(NOT ICO_HEADLESS AND TARGET SDL3::SDL3)
    target_sources(ico_input PRIVATE input_sdl.c)
    target_link_libraries(ico_input PUBLIC SDL3::SDL3)
    # input_sdl.c's rate-limited lines (diag_host.h ico_log_limited), so
    # they join the end-of-run summary's counts
    target_link_libraries(ico_input PRIVATE ico_platform)
endif()

# binding resolution, quantisation, the stick fix, merging, the libpad buffer
# and rumble. config.toml's reader lives in host_config.c, which ico_pc
# compiles itself, so the test compiles it too.
add_executable(input_test test/input_test.c ../platform/host_config.c)
target_include_directories(input_test PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(input_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(input_test PRIVATE ico_input)
if(ICO_RUN_TESTS)
    add_test(NAME input COMMAND input_test)
endif()

# Invert camera X / Y ([input] camera_invert_x, camera_invert_y): the keys and
# the superseded mouse_invert_y, the pad host turning port 0's merged stick
# whichever source won (controller, touch, mouse, keys; never player 2),
# Mirror x Invert X on screen for each, every reader of the pad (the camera
# turned; the menus' bytes the same; photo mode's read as pushed), touch's own
# UI unchanged; a scan of input_sdl.c's remap capture and photo_ui.c's read
add_executable(pad_invert_test test/pad_invert_test.c ../platform/host_config.c)
target_include_directories(pad_invert_test PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(pad_invert_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_compile_definitions(pad_invert_test PRIVATE ICO_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(pad_invert_test PRIVATE ico_input)
if(ICO_RUN_TESTS)
    add_test(NAME pad_invert COMMAND pad_invert_test)
endif()

# the pad recording (input_record.c): its format, the round trip
# through the pad script reader, and the sample point in scePadRead
add_executable(input_record_test test/input_record_test.c ../platform/host_config.c)
target_include_directories(input_record_test PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(input_record_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(input_record_test PRIVATE ico_input)
if(ICO_RUN_TESTS)
    add_test(NAME input_record COMMAND input_record_test "${CMAKE_CURRENT_BINARY_DIR}")
endif()

# the kind of controller pressed last (pad_kind.c): every SDL gamepad type's
# kind (input_sdl.c checks the mirrored values against SDL's), out-of-range
# values, the kind the presses leave and the changes counted
add_executable(pad_kind_test test/pad_kind_test.c)
target_compile_options(pad_kind_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(pad_kind_test PRIVATE ico_input)
if(ICO_RUN_TESTS)
    add_test(NAME pad_kind COMMAND pad_kind_test)
endif()

# what each connected controller can do (pad_caps.c): set, get and clear per
# slot, the any-pad queries (a light, an axis trigger, the PS5 slots), the
# log's text form, a slot reused, slots out of range, and the ICO_PAD_FAKE
# test fake from the environment and from text; the start summary's
# controller field (whole records, the ones left out counted)
add_executable(pad_caps_test test/pad_caps_test.c)
target_compile_options(pad_caps_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(pad_caps_test PRIVATE ico_input)
if(ICO_RUN_TESTS)
    add_test(NAME pad_caps COMMAND pad_caps_test)
endif()

# the light bar (pad_light.c, docs/port/INPUT.md "The light bar"): the
# owner's colours and levels, each state's colour, the cross-fade, the hit
# flash, the save swell, the idol doors' flicker, the game over's fade to off,
# the events' order, a step with the game not running; the sender over a fake
# (sends only a change, at most one each 100 ms, a failed send stops the slot,
# Off and the release constant) and the capability checks after a connect
add_executable(pad_light_test test/pad_light_test.c)
target_compile_options(pad_light_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(pad_light_test PRIVATE ico_input)
if(NOT WIN32)
    target_link_libraries(pad_light_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME pad_light COMMAND pad_light_test)
endif()

# two inputs per analog trigger ([input] trigger_stages, trigger_stages.c):
# the thresholds and their hysteresis on a fine sweep, the option off the
# same pad as without it on every frame, the half pull on through the full
# pull, the menus' word at half, each pad's own state, the capture on
# release, the seam for a resistance step, the log line, the config key and
# the new source names (misc1..misc6, the _full pulls); config.toml's reader
# compiled as input_test does
add_executable(trigger_stages_test test/trigger_stages_test.c ../platform/host_config.c)
target_include_directories(trigger_stages_test PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(trigger_stages_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(trigger_stages_test PRIVATE ico_input)
if(ICO_RUN_TESTS)
    add_test(NAME trigger_stages COMMAND trigger_stages_test)
endif()

# the resistance step on a DualSense's staged trigger (trigger_feel.c),
# through a fake sender: the 47-byte packet byte for byte, the gate (a Sony
# DualSense by real type and vendor), a packet only on a change, the clear
# when the option or binding goes, at close and at quit, a refusal, the
# rumble's re-send after a packet, the log text
add_executable(trigger_feel_test test/trigger_feel_test.c)
target_compile_options(trigger_feel_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(trigger_feel_test PRIVATE ico_input)
if(ICO_RUN_TESTS)
    add_test(NAME trigger_feel COMMAND trigger_feel_test)
endif()

# the shortcuts' press latch (shortcuts.c): a press latched once, a held
# source nothing more, the take clears, the positional bits, the counts and
# the line limiter, the sources' text and its line written once per change
# (ico_input for the key and pad names; config.toml's reader as input_test)
add_executable(shortcuts_test test/shortcuts_test.c ../platform/host_config.c)
target_include_directories(shortcuts_test PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(shortcuts_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(shortcuts_test PRIVATE ico_input)
if(ICO_RUN_TESTS)
    add_test(NAME shortcuts COMMAND shortcuts_test)
endif()

# a key pressed and let go before the game read the pad (key_hold.c, every
# build): kept down until the read after its press, let go after it, the
# bound, the focus lost
add_executable(key_hold_test test/key_hold_test.c key_hold.c)
target_compile_options(key_hold_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(key_hold_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
if(ICO_RUN_TESTS)
    add_test(NAME key_hold COMMAND key_hold_test)
endif()

# the touch overlay's mapper (touch.c): layouts, the floating
# stick, buttons under several fingers, the look pad, visibility and fades,
# and the merged pad through ico_input_vpad_to_frame; L3 and R3's tap read
# through scePadRead (pad_host.c, which reads port/game/options.c, which
# reads config.toml through host_config.c: compiled here as input_test does)
add_executable(touch_test test/touch_test.c ../platform/host_config.c)
target_include_directories(touch_test PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(touch_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(touch_test PRIVATE ico_input)
if(ICO_RUN_TESTS)
    add_test(NAME touch COMMAND touch_test)
endif()

# the touch layout edits and the layout editor (touch.c's apply_edits,
# touch_edit.c): an unedited layout is the default to the byte, the anchors,
# the clamp, hidden controls, the config text, the editor's state machine
# and the toolbar's spot
add_executable(touch_edit_test test/touch_edit_test.c)
target_compile_options(touch_edit_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(touch_edit_test PRIVATE ico_input)
if(ICO_RUN_TESTS)
    add_test(NAME touch_edit COMMAND touch_edit_test)
endif()

# the Frame rate counter's place among the player's actual touch controls
# (touch_gap.c): the default layout's old place, Start moved to the top-left
# (drawn, Hidden, Off), every control Off, no room, the stick's ring
add_executable(touch_gap_test test/touch_gap_test.c)
target_compile_options(touch_gap_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(touch_gap_test PRIVATE ico_input)
if(ICO_RUN_TESTS)
    add_test(NAME touch_gap COMMAND touch_gap_test)
endif()

# Touch controls "Always, Start only in scenes" (touch.c
# ico_touch_scene_alpha): the other modes unchanged, every control without the
# Start bit fading out over 300 ms in a scene, Start kept (or kept hidden), the
# mapper's layout untouched, the Frame rate counter's place on the faded copy
add_executable(touch_scene_test test/touch_scene_test.c)
target_compile_options(touch_scene_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(touch_scene_test PRIVATE ico_input)
if(ICO_RUN_TESTS)
    add_test(NAME touch_scene COMMAND touch_scene_test)
endif()

# A release candidate's remote's fingers (remote_touch.c, which the program
# compiles in the root CMakeLists.txt's if(ICO_RC_TOOLS AND ANDROID) block
# alone; docs/port/ANDROID_REMOTE.md): finger's and drag's places on the touch
# layout checked against the mapper's own classification, a drag on the look
# pad read by the game through the pad host (Invert camera X / Y and Mirror,
# the four combinations), a finger on each button, R2 held while dragging,
# and the camera stick the game was given (input.h ico_input_camera_given)
add_executable(remote_touch_test test/remote_touch_test.c remote_touch.c ../platform/remote_cmd.c ../platform/bench_rows.c ../platform/bench_held.c ../platform/host_config.c)
target_include_directories(remote_touch_test PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(remote_touch_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(remote_touch_test PRIVATE ico_input)
if(ICO_RUN_TESTS)
    add_test(NAME remote_touch COMMAND remote_touch_test)
endif()

# the mouse camera's speed and range for the hand camera: the step arithmetic
# and the gating on the mouse's stick driving the camera
add_executable(mouse_camera_test test/mouse_camera_test.c ../platform/host_config.c)
target_include_directories(mouse_camera_test PRIVATE "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(mouse_camera_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(mouse_camera_test PRIVATE ico_input)
if(ICO_RUN_TESTS)
    add_test(NAME mouse_camera COMMAND mouse_camera_test)
endif()

# the presses that arrived against the game's reads (press_count.c)
include(press_count.cmake)

# a controller's press that came and went between two reads (pad_hold.c)
include(pad_hold.cmake)
