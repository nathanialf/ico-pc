# port/game: the port's gameplay options and
# achievements (below).
# One module holds stick_fix, yorda_safe and mirror; ico_input, ico_sndn2 and
# the game's hooks (ico2/, under ICO_HOST) read it. The config reader is
# port/config's; host_config.c is compiled by ico_pc and the tests.
# video_options.c: the display options
# photo_mode.c: photo mode's state and camera; it uses rd.h's RdCamera struct
# only, so port/render is on the include path of the headless build too
# (nothing of rd is linked)
# appearance.c: the characters' colours, their
# [characters] keys and the CLUT recolour Texture.c applies (ICO_RD); rd_tex.h
# for its constants and CLUT order only (nothing of rd is linked)
# door_grace.c: the doorway fix's arm and arrival grace ([gameplay] door_fix),
# called by the exit check in ico2/fumi/src/boyact.c
# camera_reset.c: Camera reset's press and stick mute ([gameplay] camera_reset,
# camera_reset.h), called by the four SetCameraMatrix_Ico2 copies in
# ico2/omori/src/camera-ico2.c
# yorda_look.c: Look at Yorda's press, toggle and end rules ([gameplay] yorda_look,
# yorda_look.h), called by its game side yorda_look_live.c below (no game code calls it)
# game_journal.c: the game journal's lines, trackers and values block
# (game_journal.h); its game side is game_journal_live.c below
# zoom_toggle.c: Zoom type's latch ([gameplay] zoom_type, zoom_toggle.h) and its
# save-state block, called by the camera's zoom blocks in
# ico2/omori/src/camera-root.c and camera-ico2.c
# variants.c: the game variants' values ([variants]), their achievements rule,
# the debug switches and debug-menu opener the game binds, the hint rule and the
# enemy row reader (variants.h); it names no game symbol (the game library is
# linked before this one)
# yorda_trip.c: Yorda trips' rule, its random numbers and their save state
# blocks ([gameplay] yorda_trips, yorda_trip.h); the game's side is
# yorda_trip_live.c below
# difficulty.c: each journey's difficulty record (difficulty.h): the presets,
# the rows the options and variants above read, the knock-down limit,
# Permadeath, No Shadows, its save-state block; difficulty_file.c: its
# sidecar, difficulty.toml.  Neither names a game symbol.  no_shadows.c: No
# Shadows' counters and log lines for its game-side hooks (no_shadows.h).
# game_speed.c: Game speed and Fast forward's switch ([gameplay] game_speed,
# game_speed.h); it names no game symbol
add_library(ico_options STATIC options.c video_options.c photo_mode.c appearance.c door_grace.c
            variants.c yorda_trip.c ico_rows.c difficulty.c difficulty_file.c no_shadows.c
            zoom_toggle.c camera_reset.c yorda_look.c game_journal.c game_speed.c)
target_include_directories(ico_options PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
                           "${CMAKE_SOURCE_DIR}/port/render")
target_compile_options(ico_options PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
# ico_region: the per-disc [mirror] keys (port/core/region.h)
target_link_libraries(ico_options PUBLIC ico_config ico_region)
if(TARGET ico_pc)
    target_link_libraries(ico_pc PRIVATE ico_options)
endif()

# Defaults are the original behaviour, the config and run-time setters, and
# eBrainGetTarget (ico2/omori/src/ebrain.c, compiled into the test) under the
# yorda_safe hook, and pit_time's ratio and its four hooks in enemy_act.c (a text scan),
# and shadow_speed's hook in act-game.c, its three pushes in commonact.c and its record key in
# main_host.c (text scans), and yorda_trips' four hooks in girl_act.c (this disc's mail
# among them), its two in icoMisc.c with the Stage Setting tools' two after them and its
# simulation key (text scans), and shadows_together's
# answer, count and log lines, its hook and eleven callers in enemy_act.c and its simulation key
# (text scans), and zoom_type's key and the camera's four R2 tests, two resets and the June
# 2001 look-around's test in camera-root.c and camera-ico2.c (text scans), and
# zoom_keep_on_cut's key and the European body's shot change (a text scan), and yorda_look's
# key, boyact.c naming none of it and trace_host.c's one call (text scans).
add_executable(options_test test/options_test.c ../platform/host_config.c)
ico_include_dirs(omori _ico_options_incs)
target_include_directories(options_test PRIVATE ${_ico_options_incs}
    "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(options_test PRIVATE ${ICO_GAME_DEFINITIONS}
    ICO_ENEMY_ACT_SRC="${CMAKE_SOURCE_DIR}/ico2/fumi/src/enemy_act.c"
    ICO_ACT_GAME_SRC="${CMAKE_SOURCE_DIR}/ico2/fumi/src/act-game.c"
    ICO_COMMONACT_SRC="${CMAKE_SOURCE_DIR}/ico2/fumi/src/commonact.c"
    ICO_MAIN_HOST_SRC="${CMAKE_SOURCE_DIR}/port/platform/main_host.c"
    ICO_SIM_KEYS_SRC="${CMAKE_SOURCE_DIR}/port/platform/sim_keys.c"
    ICO_GIRL_ACT_SRC="${CMAKE_SOURCE_DIR}/ico2/fumi/src/girl_act.c"
    ICO_ICOMISC_SRC="${CMAKE_SOURCE_DIR}/ico2/common/src/icoMisc.c"
    ICO_CAMERA_ROOT_SRC="${CMAKE_SOURCE_DIR}/ico2/omori/src/camera-root.c"
    ICO_CAMERA_ICO2_SRC="${CMAKE_SOURCE_DIR}/ico2/omori/src/camera-ico2.c"
    ICO_BOYACT_SRC="${CMAKE_SOURCE_DIR}/ico2/fumi/src/boyact.c"
    ICO_TRACE_HOST_SRC="${CMAKE_SOURCE_DIR}/port/platform/trace_host.c")
target_compile_options(options_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS} -Wno-unused-parameter -Wno-unused-variable
                       -Wno-unused-function)
target_link_libraries(options_test PRIVATE ico_options)
if(ICO_RUN_TESTS)
    # one run per disc: the [mirror] keys are the disc's (slot_N, jpn_slot_N,
    # kor_slot_N); each in its own folder (the test's config files sit in it)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/options_jpn")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/options_kor")
    foreach(_slug ntsc aug6 jun26 cn)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/options_${_slug}")
    endforeach()
    add_test(NAME options COMMAND options_test "${CMAKE_CURRENT_BINARY_DIR}" pal)
    add_test(NAME options_jpn COMMAND options_test "${CMAKE_CURRENT_BINARY_DIR}/options_jpn" jpn)
    add_test(NAME options_kor COMMAND options_test "${CMAKE_CURRENT_BINARY_DIR}/options_kor" kor)
    foreach(_slug ntsc aug6 jun26 cn)
        add_test(NAME options_${_slug}
                 COMMAND options_test "${CMAKE_CURRENT_BINARY_DIR}/options_${_slug}" ${_slug})
    endforeach()
endif()

# The twenty words a load keeps across gflagInit on each disc
# (ico2/common/src/layout_action.c, compiled into the test whole, the rest of
# the game it names stubbed by keep_flags_stubs.c): the disc's own five
# game-flag ids and the words after them in its .data, the fifth the disc's
# new-game flag, all below its flag count (issue 160).  CPU only.
add_executable(keep_flags_test test/keep_flags_test.c test/keep_flags_stubs.c
    "${CMAKE_SOURCE_DIR}/ico2/common/src/layout_action.c")
ico_include_dirs(common _ico_keep_flags_incs)
target_include_directories(keep_flags_test PRIVATE ${_ico_keep_flags_incs}
    "${CMAKE_SOURCE_DIR}/port/include" "${CMAKE_SOURCE_DIR}/port/ui")
target_compile_definitions(keep_flags_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(keep_flags_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(keep_flags_test PRIVATE ico_region)
if(ICO_RUN_TESTS)
    add_test(NAME keep_flags COMMAND keep_flags_test pal)
    foreach(_slug jpn kor cn ntsc aug6 jun26)
        add_test(NAME keep_flags_${_slug} COMMAND keep_flags_test ${_slug})
    endforeach()
endif()

# The save image's character record on every disc (ico2/fumi/src/boyact.c,
# compiled into the test whole, the rest of the game it names stubbed by
# char_packet_stubs.c): the record made by the game's writer, kept at the
# disc's size and read by the game's reader gives back the stick, the object
# in hand, the couch and the three flags (Yorda seated, hand in hand, the
# stick alight); the 2001 discs' flags were once read from beyond their
# 24-byte record (Yorda standing by the couch after a load).  Every disc in
# one run.  CPU only.
add_executable(char_packet_test test/char_packet_test.c test/char_packet_stubs.c)
ico_include_dirs(fumi _ico_char_packet_incs)
target_include_directories(char_packet_test PRIVATE ${_ico_char_packet_incs}
    "${CMAKE_SOURCE_DIR}/port/include")
target_compile_definitions(char_packet_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(char_packet_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(char_packet_test PRIVATE ico_region)
if(ICO_RUN_TESTS)
    add_test(NAME char_packet COMMAND char_packet_test)
endif()

# The record every torch starts from on each disc (ico2/sugipon/src/torch.c,
# compiled into the test whole, what it names from the rest of the game stubbed
# in the test): a torch lit at its layout stays lit (life 65536) and puts out
# only its own flame effects; the 2001 discs' record once landed with life 0
# and every effect slot 0 (issue 160, the candles that never burned).  CPU only.
add_executable(torch_work_test test/torch_work_test.c
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/torch.c")
ico_include_dirs(sugipon _ico_torch_work_incs)
target_include_directories(torch_work_test PRIVATE ${_ico_torch_work_incs}
    "${CMAKE_SOURCE_DIR}/port/include")
target_compile_definitions(torch_work_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(torch_work_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(torch_work_test PRIVATE ico_region)
if(ICO_RUN_TESTS)
    add_test(NAME torch_work COMMAND torch_work_test pal)
    foreach(_slug jpn kor cn ntsc aug6 jun26)
        add_test(NAME torch_work_${_slug} COMMAND torch_work_test ${_slug})
    endforeach()
endif()

# The shadows' eye trails rebuilt from their world points
# (port/game/eye_trail.c) against the strip the game's own UpdatePointBlur
# writes (ico2/sugipon/src/enemyParts.c, compiled into the test whole, what
# it names from the rest of the game stubbed in the test), on each disc
# (the trail's reset rule differs by disc): the same matrices give the
# game's strip byte for byte, a moved camera a direct recomputation, and
# DispEnemyEye draws the rebuilt strip only while photo mode's camera has
# moved.  CPU only.
add_executable(eye_trail_test test/eye_trail_test.c eye_trail.c
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/enemyParts.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/tableSin.c")
ico_include_dirs(sugipon _ico_eye_trail_incs)
target_include_directories(eye_trail_test PRIVATE ${_ico_eye_trail_incs}
    "${CMAKE_SOURCE_DIR}/port/include" "${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT ICO_HEADLESS)
    target_include_directories(eye_trail_test PRIVATE "${CMAKE_SOURCE_DIR}/port/render")
endif()
target_compile_definitions(eye_trail_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(eye_trail_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(eye_trail_test PRIVATE ico_region ico_math)
if(ICO_RUN_TESTS)
    add_test(NAME eye_trail COMMAND eye_trail_test pal)
    foreach(_slug jpn kor cn ntsc aug6 jun26)
        add_test(NAME eye_trail_${_slug} COMMAND eye_trail_test ${_slug})
    endforeach()
endif()

# stage_DispAnimation's row skip (ico2/seki/src/StageAnimation.c, compiled
# into the test with the rest of the game stubbed) on the discs its main
# body serves: the European build leaves row 66 out, the Japanese, Korean and
# Chinese builds row 62, the North American disc no row (its row 66 is
# deja_lightning.bga, the dream's room: issue 221).  CPU only.
add_executable(stage_disp_test test/stage_disp_test.c)
ico_include_dirs(seki _ico_stage_disp_incs)
target_include_directories(stage_disp_test PRIVATE ${_ico_stage_disp_incs})
if(NOT ICO_HEADLESS)
    target_include_directories(stage_disp_test PRIVATE "${CMAKE_SOURCE_DIR}/port/render")
endif()
target_compile_definitions(stage_disp_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(stage_disp_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS} -Wno-unused-parameter -Wno-unused-variable
                       -Wno-unused-function)
target_link_libraries(stage_disp_test PRIVATE ico_region)
if(ICO_RUN_TESTS)
    add_test(NAME stage_disp COMMAND stage_disp_test)
endif()

# Where each disc's ACTGetEnvironment reads the two-bit wall-reach field of a
# motion record (ico2/fumi/src/act-env.c, a text scan + synthetic words): the
# host holds it at bits 24-25 on every disc (config/motion_bits.*.txt), so
# every twin shifts by 6; the June 2001 demo's once read the item mode.  CPU only.
add_executable(env_bits_test test/env_bits_test.c)
target_compile_options(env_bits_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME env_bits COMMAND env_bits_test "${CMAKE_SOURCE_DIR}")
endif()

# IsPointIsInScreen's x bound (ico2/omori/src/poly-flat.c, compiled into the
# test) at gsFrame.w = 512 and wider: the PS2's 4:3 window at every width
# (its callers are camera decisions, and the camera is the original's).  Stubs for the
# projection and the packet writers.
add_executable(poly_flat_test test/poly_flat_test.c)
target_include_directories(poly_flat_test PRIVATE ${_ico_options_incs})
target_compile_definitions(poly_flat_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(poly_flat_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS} -Wno-unused-parameter -Wno-unused-variable
                       -Wno-unused-function)
if(ICO_RUN_TESTS)
    add_test(NAME poly_flat COMMAND poly_flat_test)
endif()

# The blended camera's wall rule (port/game/camera_wall.c): a segment
# against one wall (through it either way, past its ends and over its top
# within the radius, a sloped bottom) and one floor (down and up through it,
# its rim, a triangle), and the rule at each flip (no eye before, a crossing,
# a free path, the reverse crossing, a pending cut and photo mode not asked,
# a still eye and a step past the presenter's limit not asked, forgetting).
# CPU only, no game sources.
add_executable(camera_wall_test test/camera_wall_test.c camera_wall.c)
target_include_directories(camera_wall_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                           "${CMAKE_SOURCE_DIR}/port/render")
target_compile_options(camera_wall_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(NOT WIN32)
    target_link_libraries(camera_wall_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME camera_wall COMMAND camera_wall_test)
endif()

# The live wall check (port/game/camera_wall_stage.c) over a synthetic stage
# in a stand-in arena, with the game's records (GObj, Sub15C, the collision
# set's head, walls, floors, block grids as EE words) and the object table's
# walk stubbed in the test: a wall placed by its node's translation, a floor
# under a turned node, the second node of a per-node set, the collision list's
# filter and the skipped wall attributes, records outside the arena not read,
# the arena and the object table unchanged after every check, the log line
# and its Frame rate gate, a pending cut, photo mode, forgetting. CPU only.
add_executable(camera_wall_stage_test test/camera_wall_stage_test.c camera_wall.c
               camera_wall_stage.c)
ico_include_dirs(fumi _ico_cw_test_incs)
target_include_directories(camera_wall_stage_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                           "${CMAKE_SOURCE_DIR}/port/render" "${CMAKE_SOURCE_DIR}/port/platform"
                           ${_ico_cw_test_incs})
target_compile_definitions(camera_wall_stage_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(camera_wall_stage_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes)
target_link_libraries(camera_wall_stage_test PRIVATE ico_math)
if(NOT WIN32)
    target_link_libraries(camera_wall_stage_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME camera_wall_stage COMMAND camera_wall_stage_test)
endif()

# collision_carrier_test: a display object whose model has no parts but which
# carries a collision (ico2/common/src/DObj.c initPolygonState's PC-port
# block): DObj.c, the allocator (fumi/ios/memory.c, over the EE RAM arena),
# the field collision (fumi/src/fieldCollision.c) and the matrix stack and
# tables (sugipon/src/matrixDrive.c, quaternion.c, tableSin.c) compiled in,
# the character files, the motion set-up and the object table stubbed.
# `synth`: the carrier gets one 64-byte node matrix and one 16-byte node
# quaternion holding the layout's (identity; a moved and turned row's) and its
# `dobj:` line, and a floor probe hits its floor; a character linked to it
# (sugipon/src/geometryManager.c) keeps its turn, and an effect set with that
# turn (particleEffect.c, windField.c) stays in the room; the same object with
# its collision attached after the create (the original) reads a block header's
# tag as its matrix and finds no floor, and an effect set with the turn read
# there goes past every room, is logged once (particle_watch.c) and still has a
# wind; a one-part model with a collision, a 0-part model without one and a 0-part
# model with a skeleton keep their allocations.  `disc`: DATA.DF holds exactly
# one model without parts (STG8TEST.DF's st08a_p1.p2o; none on the June 2001
# demo) and the room's st08a.cl on its carrier finds the floor at the origin
# (y 0) and camera zone 20's ramp (y -1323.67); skipped (77) without the
# image.  CPU only.
ico_include_dirs(common _ico_carrier_incs)
add_executable(collision_carrier_test test/collision_carrier_test.c
    "${CMAKE_SOURCE_DIR}/ico2/common/src/DObj.c"
    "${CMAKE_SOURCE_DIR}/ico2/fumi/ios/memory.c"
    "${CMAKE_SOURCE_DIR}/ico2/fumi/src/fieldCollision.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/matrixDrive.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/quaternion.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/tableSin.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/geometryManager.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/particleEffect.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/windField.c"
    particle_watch.c)
target_include_directories(collision_carrier_test PRIVATE ${_ico_carrier_incs}
                           "${CMAKE_SOURCE_DIR}/port/include" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(collision_carrier_test PRIVATE ${ICO_GAME_DEFINITIONS})
# __FILE__ as the game spells it (src/DObj.c): a 0-byte block's matrix is the
# next block header, whose name is the allocating file's first 11 characters
target_compile_options(collision_carrier_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_GAME_WARNINGS}
                       "-fmacro-prefix-map=${CMAKE_SOURCE_DIR}/ico2/common/="
                       "-fmacro-prefix-map=${CMAKE_SOURCE_DIR}/ico2/fumi/="
                       "-fmacro-prefix-map=${CMAKE_SOURCE_DIR}/ico2/sugipon/=")
target_link_libraries(collision_carrier_test PRIVATE ico_port_data ico_region ico_math ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME collision_carrier
             COMMAND collision_carrier_test synth pal "${CMAKE_CURRENT_BINARY_DIR}")
    foreach(_slug ntsc jun26)
        add_test(NAME collision_carrier_${_slug}
                 COMMAND collision_carrier_test synth ${_slug} "${CMAKE_CURRENT_BINARY_DIR}")
    endforeach()
    add_test(NAME collision_carrier_disc
             COMMAND collision_carrier_test disc pal "${ICO_DISC_IMAGE}" "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(collision_carrier_disc PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 600)
    foreach(_pair jpn:JPN kor:KOR cn:CN ntsc:NTSC aug6:AUG6 jun26:JUN26)
        string(REPLACE ":" ";" _p "${_pair}")
        list(GET _p 0 _slug)
        list(GET _p 1 _var)
        add_test(NAME collision_carrier_disc_${_slug}
                 COMMAND collision_carrier_test disc ${_slug} "${ICO_DISC_IMAGE_${_var}}"
                         "${CMAKE_CURRENT_BINARY_DIR}")
        set_tests_properties(collision_carrier_disc_${_slug} PROPERTIES SKIP_RETURN_CODE 77
                             TIMEOUT 600)
    endforeach()
endif()

# wind_field_test: the wind table's index (ico2/sugipon/src/windField.c, linked
# whole, the fan's drawing stubbed) for positions at, near and past the end of
# the table and for the bit patterns only the PS2 reads as numbers: the index
# saturates as the EE's conversion does, in the parallel and the radial field.
# CPU only.
add_executable(wind_field_test test/wind_field_test.c
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/windField.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/matrixDrive.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/tableSin.c")
ico_include_dirs(sugipon _ico_wind_field_incs)
target_include_directories(wind_field_test PRIVATE ${_ico_wind_field_incs}
                           "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(wind_field_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(wind_field_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(wind_field_test PRIVATE ico_region ico_math ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME wind_field COMMAND wind_field_test)
endif()

# motion_viewer_test: the Debug menu's Motion Viewer
# (ico2/sugipon/src/motionViewer.c) over the game's allocator
# (fumi/ios/memory.c, over the EE RAM arena) and the menu's gate
# (debug_menu_gate.c), all compiled in; the motion code, the objects, the list
# window and the drawing stubbed, the orient rows the test's own.  On every
# disc's object rows: the tool chosen while an area loads waits, opens, and
# Circle on an object, a motion and an orient row builds the orient list in a
# block that holds the host's rows (the PS2's n * 8 bytes held half of them:
# the list ran over the next block header and the game's next allocation
# stopped at the allocator's check 598), so the game's next allocations and
# the frees pass; lists of 0, 1, 2 and 69 rows; an area change with the list
# up, after which the viewer starts over without freeing into the new area's
# memory; the allocator's line at check 598.  CPU only, under a second.
ico_include_dirs(common _ico_mviewer_incs)
add_executable(motion_viewer_test test/motion_viewer_test.c debug_menu_gate.c
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/motionViewer.c"
    "${CMAKE_SOURCE_DIR}/ico2/fumi/ios/memory.c")
target_include_directories(motion_viewer_test PRIVATE ${_ico_mviewer_incs}
                           "${CMAKE_SOURCE_DIR}/port/include" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(motion_viewer_test PRIVATE ${ICO_GAME_DEFINITIONS})
# __FILE__ as the game spells it (src/motionViewer.c): the allocator's line
# names a block by its allocating file's first 11 characters
target_compile_options(motion_viewer_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_GAME_WARNINGS}
                       "-fmacro-prefix-map=${CMAKE_SOURCE_DIR}/ico2/sugipon/="
                       "-fmacro-prefix-map=${CMAKE_SOURCE_DIR}/ico2/fumi/="
                       -Wno-strict-prototypes)
target_link_libraries(motion_viewer_test PRIVATE ico_region ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME motion_viewer COMMAND motion_viewer_test "${CMAKE_CURRENT_BINARY_DIR}")
endif()

# Yorda trips (port/game/yorda_trip.h): the rule (yorda_trip.c, through
# ico_options), the game's side (yorda_trip_live.c) and the motion reader
# (yorda_trip_source.c) compiled in, the game, the disc and its pack index
# stubbed in the test: the disc's motions by name, the run count and its gap
# reset, the main gate scene's 3 s rule at 25 and 30 ticks a second (the trip
# on the tick after 3 s, the count again from 0, a gap or a boundary with a
# guard failing starting the 3 s again), every guard (this disc's HETARI
# bit), the mail, the two registered blocks put back mid-count, and the
# stage load's motion copies.  CPU only;
# one run per disc (the motion numbers, the bit and the mail are the disc's).
add_executable(yorda_trip_test test/yorda_trip_test.c yorda_trip_live.c yorda_trip_source.c
    ../platform/host_config.c "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/tableSin.c")
ico_include_dirs(fumi _ico_yorda_trip_incs)
target_include_directories(yorda_trip_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/port/platform" "${CMAKE_SOURCE_DIR}/port/data"
    "${CMAKE_SOURCE_DIR}/port/include" "${CMAKE_SOURCE_DIR}/port/render" ${_ico_yorda_trip_incs})
target_compile_definitions(yorda_trip_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(yorda_trip_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
# ico_math: the maths typedef.h's headers name
target_link_libraries(yorda_trip_test PRIVATE ico_options ico_region ico_math)
if(NOT WIN32)
    target_link_libraries(yorda_trip_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME yorda_trip COMMAND yorda_trip_test pal)
    foreach(_slug jpn kor cn ntsc aug6 jun26)
        add_test(NAME yorda_trip_${_slug} COMMAND yorda_trip_test ${_slug})
    endforeach()
endif()
# yorda_trip_disc: the same motions on the disc image (ICO_DISC_IMAGE): the
# disc's tables loaded from its ELF (port/data/tables.c), the run loop and the
# fall named, the main gate stages' packs and their HETARI members with their
# sizes, and the copies the game's side reads.  No game start; skipped (77)
# without the disc, as in a worktree.
set(_yt_data "${CMAKE_SOURCE_DIR}/port/data")
ico_include_dirs(fumi _ico_yorda_trip_disc_incs)
add_executable(yorda_trip_disc_test test/yorda_trip_disc_test.c yorda_trip_source.c
               "${_yt_data}/tables.c" ${ICO_TABLE_SOURCES})
target_include_directories(yorda_trip_disc_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${_yt_data}"
    "${CMAKE_SOURCE_DIR}" ${_ico_yorda_trip_disc_incs})
set(_yt_defs ${ICO_GAME_DEFINITIONS})
list(REMOVE_ITEM _yt_defs ICO_RD=1)
target_compile_definitions(yorda_trip_disc_test PRIVATE ${_yt_defs} ICO_HOST=1)
set_source_files_properties(${ICO_TABLE_EE_SYMBOLS} TARGET_DIRECTORY yorda_trip_disc_test
                            PROPERTIES COMPILE_DEFINITIONS ICO_EE_SYMBOLS_STUBS=1)
target_compile_options(yorda_trip_disc_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_GAME_WARNINGS})
# ico_math: the maths typedef.h's headers name (as model_viewer_effects links it)
target_link_libraries(yorda_trip_disc_test PRIVATE ico_port_data ico_region ico_math)
if(NOT WIN32)
    target_link_libraries(yorda_trip_disc_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME yorda_trip_disc COMMAND yorda_trip_disc_test "${ICO_DISC_IMAGE}")
    set_tests_properties(yorda_trip_disc PROPERTIES SKIP_RETURN_CODE 77)
endif()
# pit_dive_base: Time to rescue Yorda's base (port/game/pit_time.h) off each
# disc image: the disc's tables loaded from its ELF (port/data/tables.c), the
# shadow's five SINK motions by name at the numbers the enemy_act.c hooks use,
# their play speed 1, the motion-orient chain A to E, every .mob copy's frame
# count in DATA.DF, and the pull-in's ticks against the option's table.  One
# run per disc image set; no game start; skipped (77) without the image.
add_executable(pit_dive_base_test test/pit_dive_base_test.c "${_yt_data}/tables.c"
               ${ICO_TABLE_SOURCES})
target_include_directories(pit_dive_base_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${_yt_data}"
    "${CMAKE_SOURCE_DIR}" ${_ico_yorda_trip_disc_incs})
target_compile_definitions(pit_dive_base_test PRIVATE ${_yt_defs} ICO_HOST=1)
set_source_files_properties(${ICO_TABLE_EE_SYMBOLS} TARGET_DIRECTORY pit_dive_base_test
                            PROPERTIES COMPILE_DEFINITIONS ICO_EE_SYMBOLS_STUBS=1)
target_compile_options(pit_dive_base_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_GAME_WARNINGS})
target_link_libraries(pit_dive_base_test PRIVATE ico_port_data ico_region ico_math)
if(NOT WIN32)
    target_link_libraries(pit_dive_base_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    if(ICO_DISC_IMAGE)
        add_test(NAME pit_dive_base COMMAND pit_dive_base_test "${ICO_DISC_IMAGE}")
        set_tests_properties(pit_dive_base PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
    endif()
    foreach(_slug jpn kor cn ntsc aug6 jun26)
        string(TOUPPER "${_slug}" _up)
        if(ICO_DISC_IMAGE_${_up})
            add_test(NAME pit_dive_base_${_slug}
                     COMMAND pit_dive_base_test "${ICO_DISC_IMAGE_${_up}}")
            set_tests_properties(pit_dive_base_${_slug} PROPERTIES SKIP_RETURN_CODE 77
                                                                    TIMEOUT 900)
        endif()
    endforeach()
endif()

# weapon_kinds_disc: Gameplay > Combat's weapon rows (variants.h: Light sword
# colour, Stick) off each disc image: the disc's tables loaded from its ELF
# (port/data/tables.c); with Red and Insect net the kinds the hook gives
# (ico_variant_weapon_kind, which every InitWeaponGeo copy reads) against the
# disc's weaponKind rows (the net's row: power 0, request 0; rows 8 and 9
# differing only in the trail's colour where the light sword exists), the
# motion-orient table (no row answers the net's swing request), objLayout's
# weapons (sticks placed, the net never). One run per disc image; no game
# start; skipped (77) without the image.
add_executable(weapon_kinds_disc_test test/weapon_kinds_disc_test.c ../platform/host_config.c
               "${_yt_data}/tables.c" ${ICO_TABLE_SOURCES})
target_include_directories(weapon_kinds_disc_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${_yt_data}"
    "${CMAKE_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/port/platform" ${_ico_yorda_trip_disc_incs})
target_compile_definitions(weapon_kinds_disc_test PRIVATE ${_yt_defs} ICO_HOST=1)
set_source_files_properties(${ICO_TABLE_EE_SYMBOLS} TARGET_DIRECTORY weapon_kinds_disc_test
                            PROPERTIES COMPILE_DEFINITIONS ICO_EE_SYMBOLS_STUBS=1)
target_compile_options(weapon_kinds_disc_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_GAME_WARNINGS})
target_link_libraries(weapon_kinds_disc_test PRIVATE ico_options ico_port_data ico_region ico_math)
if(NOT WIN32)
    target_link_libraries(weapon_kinds_disc_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    if(ICO_DISC_IMAGE)
        add_test(NAME weapon_kinds_disc
                 COMMAND weapon_kinds_disc_test "${ICO_DISC_IMAGE}" "${CMAKE_CURRENT_BINARY_DIR}")
        set_tests_properties(weapon_kinds_disc PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
    endif()
    foreach(_slug jpn kor cn ntsc aug6 jun26)
        string(TOUPPER "${_slug}" _up)
        if(ICO_DISC_IMAGE_${_up})
            add_test(NAME weapon_kinds_disc_${_slug}
                     COMMAND weapon_kinds_disc_test "${ICO_DISC_IMAGE_${_up}}"
                             "${CMAKE_CURRENT_BINARY_DIR}")
            set_tests_properties(weapon_kinds_disc_${_slug} PROPERTIES SKIP_RETURN_CODE 77
                                                                        TIMEOUT 900)
        endif()
    endforeach()
endif()

# knockdown_disc and no_shadows_disc: off each disc image (the disc's tables
# loaded from its ELF, port/data/tables.c, as weapon_kinds_disc does): the
# knock-down limit's mails 55/56 and the down act on the disc's interrupt
# tables (knockdown_disc, wave 1: KNOCK), each disc's placed Shadows, the
# kidnap-timer stages and the Queen's stage rows under No Shadows
# (no_shadows_disc, wave 1: NOSHADOW).  One run per disc image; no game
# start; skipped (77) without the image.
foreach(_dt knockdown_disc no_shadows_disc)
    add_executable(${_dt}_test test/${_dt}_test.c ../platform/host_config.c
                   "${_yt_data}/tables.c" ${ICO_TABLE_SOURCES})
    target_include_directories(${_dt}_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${_yt_data}"
        "${CMAKE_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/port/platform" "${CMAKE_SOURCE_DIR}/port/include"
        ${_ico_yorda_trip_disc_incs})
    target_compile_definitions(${_dt}_test PRIVATE ${_yt_defs} ICO_HOST=1
        ICO_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
        ICO_COMMONACT_SRC="${CMAKE_SOURCE_DIR}/ico2/fumi/src/commonact.c"
        ICO_ENEMY_ACT_SRC="${CMAKE_SOURCE_DIR}/ico2/fumi/src/enemy_act.c"
        ICO_GENERATOR_SRC="${CMAKE_SOURCE_DIR}/ico2/omori/src/generator.c"
        ICO_BACKSTAGE_SRC="${CMAKE_SOURCE_DIR}/ico2/common/src/backStage.c"
        ICO_ITOU_BOSS_SRC="${CMAKE_SOURCE_DIR}/ico2/ito/src/itou_boss.c"
        ICO_ST13B_SRC="${CMAKE_SOURCE_DIR}/ico2/script/src/st13b.c")
    set_source_files_properties(${ICO_TABLE_EE_SYMBOLS} TARGET_DIRECTORY ${_dt}_test
                                PROPERTIES COMPILE_DEFINITIONS ICO_EE_SYMBOLS_STUBS=1)
    target_compile_options(${_dt}_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                           ${ICO_GAME_WARNINGS})
    target_link_libraries(${_dt}_test PRIVATE ico_options ico_port_data ico_region ico_math)
    if(NOT WIN32)
        target_link_libraries(${_dt}_test PRIVATE m)
    endif()
    if(ICO_RUN_TESTS)
        if(ICO_DISC_IMAGE)
            add_test(NAME ${_dt} COMMAND ${_dt}_test "${ICO_DISC_IMAGE}" "${CMAKE_CURRENT_BINARY_DIR}")
            set_tests_properties(${_dt} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
        endif()
        foreach(_slug jpn kor cn ntsc aug6 jun26)
            string(TOUPPER "${_slug}" _up)
            if(ICO_DISC_IMAGE_${_up})
                add_test(NAME ${_dt}_${_slug}
                         COMMAND ${_dt}_test "${ICO_DISC_IMAGE_${_up}}"
                                 "${CMAKE_CURRENT_BINARY_DIR}")
                set_tests_properties(${_dt}_${_slug} PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 900)
            endif()
        endforeach()
    endif()
endforeach()

# The doorway fix: the arm and the grace with the option off and
# on, holding hands or not, the stage it leads to, the frame count, and a copy
# of the exit check's guard driven through an arrival frame by frame. CPU
# only, no game sources.
add_executable(door_grace_test test/door_grace_test.c ../platform/host_config.c)
target_include_directories(door_grace_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(door_grace_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(door_grace_test PRIVATE ico_options)
if(ICO_RUN_TESTS)
    add_test(NAME door_grace COMMAND door_grace_test "${CMAKE_CURRENT_BINARY_DIR}")
endif()

# Zoom type (zoom_toggle.h): Hold is the game's R2 test tick for tick over
# pseudo-random ticks; Toggle's press, release, second press and long hold;
# every clear; both switches of the type; a copy of camera-root.c's step choice
# (options_test finds its lines in the four arms); the June 2001 look-around's test;
# the FRESH save-state block copied back; Keep zoom between shots' rule (ico_zoom_cut)
# and a copy of the European arm's shot change run through three shots, whose lines
# it finds in camera-root.c's European body in order (a text scan: the game file is
# not linked). CPU only.
add_executable(zoom_toggle_test test/zoom_toggle_test.c ../platform/host_config.c)
target_include_directories(zoom_toggle_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(zoom_toggle_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(zoom_toggle_test PRIVATE ico_options)
target_compile_definitions(zoom_toggle_test PRIVATE
    ICO_CAMERA_ROOT_SRC="${CMAKE_SOURCE_DIR}/ico2/omori/src/camera-root.c")
if(ICO_RUN_TESTS)
    add_test(NAME zoom_toggle COMMAND zoom_toggle_test)
endif()

# game_speed: Game speed's keys, the row's step and Fast forward's switch
# (game_speed.h); neither key in ICO_SIM_KEYS (a text scan). CPU only.
add_executable(game_speed_test test/game_speed_test.c ../platform/host_config.c)
target_include_directories(game_speed_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(game_speed_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(game_speed_test PRIVATE ico_options)
target_compile_definitions(game_speed_test PRIVATE
    ICO_SIM_KEYS_SRC="${CMAKE_SOURCE_DIR}/port/platform/sim_keys.c")
if(ICO_RUN_TESTS)
    add_test(NAME game_speed COMMAND game_speed_test)
endif()

# Keep stage settings between areas (stage_tool_keep.h): the module and the
# Debug menu's gate whole over the game's Fog Tool and fog table (ZFog.c) and
# matrices, area loads as InitIcoMisc makes them, on each of the seven discs in
# one run; the tools' tables (text scans) against the module's fields. CPU only.
add_executable(stage_tool_keep_test test/stage_tool_keep_test.c stage_tool_keep.c debug_menu_gate.c
    ../platform/host_config.c "${CMAKE_SOURCE_DIR}/ico2/seki/src/ZFog.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/tableSin.c")
ico_include_dirs(seki _ico_stage_keep_incs)
target_include_directories(stage_tool_keep_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/port/platform" "${CMAKE_SOURCE_DIR}/port/render"
    "${CMAKE_SOURCE_DIR}/port/shaders" "${CMAKE_SOURCE_DIR}/port/math"
    "${CMAKE_SOURCE_DIR}/port/rhi" ${_ico_stage_keep_incs})
target_compile_definitions(stage_tool_keep_test PRIVATE ICO_HOST=1 ICO_RD=1
    ICO_GSBASE_SRC="${CMAKE_SOURCE_DIR}/ico2/seki/src/GsBase.c"
    ICO_SHADOW_SRC="${CMAKE_SOURCE_DIR}/ico2/seki/src/Shadow.c"
    ICO_ZFOG_SRC="${CMAKE_SOURCE_DIR}/ico2/seki/src/ZFog.c"
    ICO_LIGHT_SRC="${CMAKE_SOURCE_DIR}/ico2/seki/src/Light.c"
    ICO_MODEL_VIEWER_SRC="${CMAKE_SOURCE_DIR}/port/game/model_viewer.c"
    ICO_STATE_HOST_SRC="${CMAKE_SOURCE_DIR}/port/game/state_host.c")
target_compile_options(stage_tool_keep_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_GAME_WARNINGS} -Wno-strict-prototypes)
target_link_libraries(stage_tool_keep_test PRIVATE ico_options ico_region ico_math)
if(NOT WIN32)
    target_link_libraries(stage_tool_keep_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME stage_tool_keep COMMAND stage_tool_keep_test "${CMAKE_CURRENT_BINARY_DIR}")
endif()

# Camera reset (camera_reset.h): off passes the stick through tick for tick over
# pseudo-random input; a press resets once, a held press does not repeat; a
# stick held at the press is muted until its dead zone; no reset while the
# look-around is not live; the toggled zoom ended; a copy of the arm's use; the
# FRESH save-state block copied back. CPU only, no game sources.
add_executable(camera_reset_test test/camera_reset_test.c ../platform/host_config.c)
target_include_directories(camera_reset_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(camera_reset_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(camera_reset_test PRIVATE ico_options)
if(ICO_RUN_TESTS)
    add_test(NAME camera_reset COMMAND camera_reset_test)
endif()

# Look at Yorda (yorda_look.h): off answers 0 over pseudo-random input; Hold
# while L3 is held; Toggle on a press, off on the next; a toggled look ends
# without control, with her hand taken, on a new stage, with a Camera reset
# (the real camera_reset.c) and with a state's load; the Main tick clock; the
# game's side (yorda_look_live.c, compiled in with the game stubbed) on each
# disc body: its tests, its calls and their order; the FRESH save-state block
# copied back. CPU only, no game sources.
add_executable(yorda_look_test test/yorda_look_test.c yorda_look_live.c ../platform/host_config.c)
ico_include_dirs(fumi _ico_yorda_look_incs)
target_include_directories(yorda_look_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/port/platform" "${CMAKE_SOURCE_DIR}/port/include" ${_ico_yorda_look_incs})
target_compile_definitions(yorda_look_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(yorda_look_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(yorda_look_test PRIVATE ico_options ico_region)
if(ICO_RUN_TESTS)
    add_test(NAME yorda_look COMMAND yorda_look_test)
endif()

# Voice volume's sound effects (voice_bank.h): the voice bank's file told by
# its name (any folder, any case, no other file); the rows of a synthetic
# seFile naming it, at another row too, and none (logged); a vab is the voice
# bank's only while a voice row's effect bank entry is resident with that id;
# the installed test making the sequencer's SE category voice through the
# real gains (mix_gain.c), and effects for any other vab; the hint voice's
# streams per disc against the region tables. CPU only, the game stubbed.
add_executable(voice_bank_test test/voice_bank_test.c voice_bank_live.c sound_name_live.c)
ico_include_dirs(fumi _ico_voice_bank_incs)
target_include_directories(voice_bank_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/port/include" ${_ico_voice_bank_incs})
target_compile_definitions(voice_bank_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(voice_bank_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(voice_bank_test PRIVATE ico_audio ico_region)
if(ICO_RUN_TESTS)
    add_test(NAME voice_bank COMMAND voice_bank_test)
endif()

# The game journal (game_journal.h): the game's side (game_journal_live.c,
# compiled in with the game stubbed) reads synthetic objects; the lines'
# reader form, the values block and its sources, captures taken in, rescued,
# dropped and cut off (turn, circles, path nodes, the dive), a fight, a fall,
# a knock-down, a death, the budgets, the report's text, every disc's
# Shadow motions, a tick's cost. CPU only, no game sources.
add_executable(game_journal_test test/game_journal_test.c game_journal_live.c
               ../platform/host_config.c)
target_include_directories(game_journal_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_SOURCE_DIR}/port/platform" "${CMAKE_SOURCE_DIR}/port/include" ${_ico_yorda_look_incs})
target_compile_definitions(game_journal_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(game_journal_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(game_journal_test PRIVATE ico_options ico_region ico_math)
if(ICO_RUN_TESTS)
    add_test(NAME game_journal COMMAND game_journal_test)
endif()

# Free movement and Ask Yorda for a hint (ico_rows.h): the row's key and its
# Developer mode rule, the reload, the hint binding's presses and fires. CPU
# only, no game sources.
add_executable(ico_rows_test test/ico_rows_test.c ../platform/host_config.c)
target_include_directories(ico_rows_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(ico_rows_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(ico_rows_test PRIVATE ico_options)
if(ICO_RUN_TESTS)
    add_test(NAME ico_rows COMMAND ico_rows_test)
endif()

# The game variants (variants.h): the defaults, every [variants] key's round
# trip through config.toml, the words a file may say, the achievements rule,
# the bound debug switches and opener, the hint rule, and the enemy row reader
# on the discs' tables (ico2/sugipon/src/enemyKind.c, data only, compiled in).
# CPU only; one run per disc (the barrier's shipped number and the table are
# the disc's).
add_executable(variants_test test/variants_test.c ../platform/host_config.c
               "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/enemyKind.c")
target_include_directories(variants_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform"
                           "${CMAKE_SOURCE_DIR}/ico2/sugipon/include")
target_compile_options(variants_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(variants_test PRIVATE ico_options)
if(ICO_RUN_TESTS)
    add_test(NAME variants COMMAND variants_test "${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME variants_jpn COMMAND variants_test "${CMAKE_CURRENT_BINARY_DIR}" jpn)
    add_test(NAME variants_kor COMMAND variants_test "${CMAKE_CURRENT_BINARY_DIR}" kor)
    foreach(_slug ntsc aug6 jun26 cn)
        add_test(NAME variants_${_slug} COMMAND variants_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
    endforeach()
endif()

# The journey's difficulty record (difficulty.h): the presets on each disc,
# the classification, the rows text's round trip, the carry-over from the
# retired config keys and from an old state's keys, begin / reset / the run's
# slot, the accessors of options.h and variants.h reading the record, the
# knock-down limit (once a fall, a fall longer than the get-up timer, a
# chained hit, each room and the whole journey, the count after the game over
# the limit causes), Permadeath on any game over, No Shadows, the state block
# and states_locked, the listener.  CPU only; one run per disc (the presets'
# toughness and the barrier are the disc's), each in its own folder.
add_executable(difficulty_test test/difficulty_test.c ../platform/host_config.c)
target_include_directories(difficulty_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(difficulty_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(difficulty_test PRIVATE ico_options)
if(ICO_RUN_TESTS)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/difficulty_pal")
    add_test(NAME difficulty COMMAND difficulty_test "${CMAKE_CURRENT_BINARY_DIR}/difficulty_pal" pal)
    foreach(_slug jpn kor cn ntsc aug6 jun26)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/difficulty_${_slug}")
        add_test(NAME difficulty_${_slug}
                 COMMAND difficulty_test "${CMAKE_CURRENT_BINARY_DIR}/difficulty_${_slug}" ${_slug})
    endforeach()
endif()

# The difficulty sidecar (difficulty_file.c, difficulty.toml): the entries
# per disc, card and slot, the look-up by sum, the one-time carry-over, the
# finished list, the Continue list's preview match, the hooks in
# layout_action.c (a text scan).  CPU only; one run per disc, each in its own
# folder.  (Wave 1: SAVE fills the test.)
add_executable(difficulty_file_test test/difficulty_file_test.c ../platform/host_config.c)
target_include_directories(difficulty_file_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform"
                           "${CMAKE_SOURCE_DIR}/port/include")
target_compile_definitions(difficulty_file_test PRIVATE
    ICO_LAYOUT_ACTION_SRC="${CMAKE_SOURCE_DIR}/ico2/common/src/layout_action.c"
    ICO_BACKUP_SRC="${CMAKE_SOURCE_DIR}/port/platform/backup.c")
target_compile_options(difficulty_file_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(difficulty_file_test PRIVATE ico_options)
if(ICO_RUN_TESTS)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/difficulty_file_pal")
    add_test(NAME difficulty_file
             COMMAND difficulty_file_test "${CMAKE_CURRENT_BINARY_DIR}/difficulty_file_pal" pal)
    foreach(_slug jpn kor cn ntsc aug6 jun26)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/difficulty_file_${_slug}")
        add_test(NAME difficulty_file_${_slug}
                 COMMAND difficulty_file_test
                         "${CMAKE_CURRENT_BINARY_DIR}/difficulty_file_${_slug}" ${_slug})
    endforeach()
endif()

# The knock-down limit's game side: the record driven through the synthetic
# sampler (gamestate.c without ICO_GS_LIVE, as achievements_test builds it),
# the game over event, the latch from the snapshot's act mode and get-up
# timer, and the hooks in commonact.c (four actCommonDown copies),
# StageManager.c, host_loop.c and gamestate.c (text scans).  The light bar
# through the same game state (pad_light.c): its events, the game over's fade
# on the paused game-over screen, the exact load's rebase (state_host.c's
# call, a text scan), Continue and New Game.  CPU only; one run per disc.
# (Wave 1: KNOCK fills the test.)
add_executable(difficulty_knock_test test/difficulty_knock_test.c gamestate.c
    ../input/pad_light.c
    ../ui/strings.c ../ui/strings_en.c ../ui/strings_fr.c ../ui/strings_de.c
    ../ui/strings_it.c ../ui/strings_es.c ../ui/strings_ja.c ../ui/strings_ko.c ../ui/strings_zh.c
    ../ui/strings_ru_bobttz.c ../ui/strings_ru_cobra838.c ../ui/strings_pt_br.c
    ../platform/host_config.c)
target_include_directories(difficulty_knock_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(difficulty_knock_test PRIVATE
    ICO_COMMONACT_SRC="${CMAKE_SOURCE_DIR}/ico2/fumi/src/commonact.c"
    ICO_STAGEMANAGER_SRC="${CMAKE_SOURCE_DIR}/ico2/common/src/StageManager.c"
    ICO_HOST_LOOP_SRC="${CMAKE_SOURCE_DIR}/port/platform/host_loop.c"
    ICO_STATE_HOST_SRC="${CMAKE_SOURCE_DIR}/port/game/state_host.c"
    ICO_GAMESTATE_SRC="${CMAKE_SOURCE_DIR}/port/game/gamestate.c"
    ICO_GAMESTATE_HDR="${CMAKE_SOURCE_DIR}/port/include/ico_gamestate.h")
target_compile_options(difficulty_knock_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS}
                       -iquote "${CMAKE_SOURCE_DIR}/port/ui")
target_link_libraries(difficulty_knock_test PRIVATE ico_achievements ico_region)
if(NOT WIN32)
    target_link_libraries(difficulty_knock_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/difficulty_knock_pal")
    add_test(NAME difficulty_knock
             COMMAND difficulty_knock_test "${CMAKE_CURRENT_BINARY_DIR}/difficulty_knock_pal" pal)
    foreach(_slug jpn kor cn ntsc aug6 jun26)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/difficulty_knock_${_slug}")
        add_test(NAME difficulty_knock_${_slug}
                 COMMAND difficulty_knock_test
                         "${CMAKE_CURRENT_BINARY_DIR}/difficulty_knock_${_slug}" ${_slug})
    endforeach()
endif()

# The No Shadows census: every script site that checks a Shadow
# (scpCheckExistAliveEnemy, actEnemyFlagCheckDead, isEnemyActive,
# InqCapsuleGhostBossEnd, ACTEnemyForceSwitchToCarry,
# WakeUpSpidersFromGenerator) in a reviewed table with its class; an
# unclassified site fails.  A source scan from ICO_SOURCE_DIR; no game code.
# Also the hooks' presence in every disc copy, and no_shadows.c's counts and
# lines (compiled in with the test's own ico_no_shadows).
add_executable(no_shadows_census_test test/no_shadows_census_test.c no_shadows.c)
target_compile_definitions(no_shadows_census_test PRIVATE ICO_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_compile_options(no_shadows_census_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME no_shadows_census COMMAND no_shadows_census_test "${CMAKE_SOURCE_DIR}")
endif()

# Photo mode's state and camera: the orbit, the clamps, the
# zoom, the keys, the capture's name; the basis kept from the game camera at
# enter, the field of view now and the step limit. CPU only.
add_executable(photo_test test/photo_test.c ../platform/host_config.c)
target_include_directories(photo_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(photo_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(photo_test PRIVATE ico_options)
if(NOT WIN32)
    target_link_libraries(photo_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME photo COMMAND photo_test "${CMAKE_CURRENT_BINARY_DIR}")
endif()

# The native frame (port/include/ico_frame.h): the width for an aspect, the
# frame, the x scaling and TW, and ico_video_frame from the options. CPU only.
add_executable(ico_frame_test test/ico_frame_test.c ../platform/host_config.c)
target_include_directories(ico_frame_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(ico_frame_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(ico_frame_test PRIVATE ico_options)
if(NOT WIN32)
    target_link_libraries(ico_frame_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME ico_frame COMMAND ico_frame_test)
endif()

# The characters' colours: the rule table over
# synthetic CLUTs (Original is the identity, the coverage, b_mantle's masks,
# the alpha, the formats, the anchors and the weights), the [characters]
# keys, Randomize and Reset. CPU only.
add_executable(appearance_test test/appearance_test.c ../platform/host_config.c)
target_include_directories(appearance_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(appearance_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(appearance_test PRIVATE ico_options)
if(NOT WIN32)
    target_link_libraries(appearance_test PRIVATE m)
endif()
# appearance_disc_test: the same rules against the disc's own CLUTs (the
# anchors present, b_mantle's groups about 18/26/34/22 % of its texels).
# Skipped (77) without the disc, as texpack_disc is.
add_executable(appearance_disc_test test/appearance_disc_test.c ../platform/host_config.c)
target_include_directories(appearance_disc_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(appearance_disc_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(appearance_disc_test PRIVATE ico_options ico_port_data)
if(ICO_RUN_TESTS)
    add_test(NAME appearance COMMAND appearance_test "${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME appearance_disc COMMAND appearance_disc_test "${ICO_DISC_IMAGE}")
    set_tests_properties(appearance_disc PROPERTIES SKIP_RETURN_CODE 77)
endif()

# The boot's card check and signs (ico2/common/src/kanbanBoot.c, compiled
# into the test) for a first and a later boot: no reload of stage 1, no
# gsResetFunc, no second card check, and the language and 60 Hz main.c sets
# from the config in force throughout; over stage 1's load, keep frames from
# the check's start to the Sony sign's frame, at the start-up log's ticks.
# CPU only.
add_executable(kanban_boot_test test/kanban_boot_test.c ../platform/host_config.c)
ico_include_dirs(common _ico_kanban_boot_incs)
target_include_directories(kanban_boot_test PRIVATE ${_ico_kanban_boot_incs}
    "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(kanban_boot_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(kanban_boot_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(kanban_boot_test PRIVATE ico_config)
if(ICO_RUN_TESTS)
    add_test(NAME kanban_boot COMMAND kanban_boot_test "${CMAKE_CURRENT_BINARY_DIR}")
    # the Japanese disc's check (kanbanBootMcCheck_jpn): no language or
    # video step, no card system file read, the language word 0 and 60 Hz
    # throughout
    add_test(NAME kanban_boot_jpn COMMAND kanban_boot_test "${CMAKE_CURRENT_BINARY_DIR}" jpn)
    # and on the Korean disc, which runs the Japanese program's check
    add_test(NAME kanban_boot_kor COMMAND kanban_boot_test "${CMAKE_CURRENT_BINARY_DIR}" kor)
    # and the Asian disc, the same program (kanbanBootMcCheck_jpn).  The North
    # American disc and the August 2001 preview run that check too, without its
    # retries and with the Korean disc's "continue" item (kanban_boot_ntsc,
    # kanban_boot_aug6).  The June 2001 demo's boot has no card check at all
    # (kanbanBootMain_jun26): kanban_boot_jun26 runs its sign, its wait and its
    # end, with any card
    add_test(NAME kanban_boot_cn COMMAND kanban_boot_test "${CMAKE_CURRENT_BINARY_DIR}" cn)
    add_test(NAME kanban_boot_ntsc COMMAND kanban_boot_test "${CMAKE_CURRENT_BINARY_DIR}" ntsc)
    add_test(NAME kanban_boot_aug6 COMMAND kanban_boot_test "${CMAKE_CURRENT_BINARY_DIR}" aug6)
    add_test(NAME kanban_boot_jun26 COMMAND kanban_boot_test "${CMAKE_CURRENT_BINARY_DIR}" jun26)
endif()

# jimakuDisp's community-translation hook (ico2/fumi/src/jimaku.c, compiled
# into the test whole, the rest of the game and the hook's two port calls
# stubbed): a disc language draws the record's two strips as before, a
# community translation the words in display_texture's packet and colour with
# no strip, the timing and the semaphores alike, nothing in photo mode or with
# subtitles off; the discs with their own arms (North American, the 2001
# previews, Asian) ask at the same point.  CPU only.
add_executable(jimaku_text_test test/jimaku_text_test.c)
ico_include_dirs(fumi _ico_jimaku_text_incs)
target_include_directories(jimaku_text_test PRIVATE ${_ico_jimaku_text_incs})
target_compile_definitions(jimaku_text_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(jimaku_text_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(jimaku_text_test PRIVATE ico_region)
if(ICO_RUN_TESTS)
    add_test(NAME jimaku_text COMMAND jimaku_text_test)
endif()

# The hand records Ico and Yorda hold hands with
# (ico2/sugipon/src/handManager.c, compiled into the test) and the arc-cosine
# table's NaN guard (tableSin.c, quaternion.c and matrixDrive.c as the game
# has them; ico_platform for the fault log). CPU only.
add_executable(hand_ik_test test/hand_ik_test.c
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/tableSin.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/quaternion.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/matrixDrive.c")
ico_include_dirs(sugipon _ico_hand_ik_incs)
target_include_directories(hand_ik_test PRIVATE ${_ico_hand_ik_incs}
    "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(hand_ik_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(hand_ik_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(hand_ik_test PRIVATE ico_math ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME hand_ik COMMAND hand_ik_test)
endif()

# The shadows' start in their pools: the generator's enemy kind
# read from the setting its constructor is handed (ico2/omori/src/generator.c
# compiled in, run through Generator_Call and GeneratorGeo), and with the disc
# EN1 START's rise from that start through the game's motion decode
# (motionFileManager.c, motionManager2.c); without the disc the rise part is
# skipped and the generator part runs. CPU only.
add_executable(shadow_spawn_test test/shadow_spawn_test.c
    "${CMAKE_SOURCE_DIR}/ico2/omori/src/generator.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/motionManager2.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/motionFileManager.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/tableSin.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/quaternion.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/matrixDrive.c")
ico_include_dirs(omori _ico_shadow_spawn_incs)
target_include_directories(shadow_spawn_test PRIVATE ${_ico_shadow_spawn_incs}
    "${CMAKE_SOURCE_DIR}/port/include" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(shadow_spawn_test PRIVATE ${ICO_GAME_DEFINITIONS})
target_compile_options(shadow_spawn_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(shadow_spawn_test PRIVATE ico_math ico_platform ico_port_data)
if(ICO_RUN_TESTS)
    add_test(NAME shadow_spawn COMMAND shadow_spawn_test "${ICO_DISC_IMAGE}")
endif()

# --- Achievements -----------------------------------
# ico_gamestate.h (port/include) is the read-only game-state view and the
# signal queue; the game's one-line hooks (ICO_HOST) include it from common,
# fumi, script and sugipon. gamestate.c is built twice: with ICO_GS_LIVE into
# the program (it reads the game's globals and objects, so it takes the game's
# include path and record layout), and without it into the test (a synthetic
# sampler). achievements.c is port code: the table, the checks, the file and
# the popups (port/ui's strings and queue, which ico_pc holds).
# credits.c: the Extras
# credits' flag, lock and start, and the staff roll's port credit lines, in
# the same library (gamestate.c suspends the achievements on its flag);
# credits_live.c, the playback's engine, reads and writes the game's state,
# so it is built into the program with the game's include path, as
# gamestate.c is.  unused_content.c: Extras > Unused content's rows, flag
# and start, in the same library (gamestate.c and layout_action.c read its
# flag); its engine unused_live.c is the program's, as credits_live.c is.
# game_state_keep.c: the game's state both engines keep across their stages
# and put back at the title.
set(_ico_gs_include "${CMAKE_SOURCE_DIR}/port/include")
foreach(_p common fumi script sugipon)
    if(TARGET ico_${_p})
        target_include_directories(ico_${_p} PRIVATE "${_ico_gs_include}")
    endif()
endforeach()

add_library(ico_achievements STATIC achievements.c credits.c unused_content.c)
target_include_directories(ico_achievements
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${_ico_gs_include}"
    PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
# port/ui's "strings.h" by -iquote, so <strings.h> stays the C library's
target_compile_options(ico_achievements PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS}
                       -iquote "${CMAKE_SOURCE_DIR}/port/ui")
target_link_libraries(ico_achievements PUBLIC ico_options ico_config ico_platform)

if(TARGET ico_pc)
    add_library(ico_gamestate_live OBJECT gamestate.c)
    ico_include_dirs(common _ico_gs_game_incs)
    target_include_directories(ico_gamestate_live PRIVATE "${_ico_gs_include}"
                               "${CMAKE_CURRENT_SOURCE_DIR}" ${_ico_gs_game_incs})
    if(NOT ICO_HEADLESS)
        target_include_directories(ico_gamestate_live PRIVATE "${CMAKE_SOURCE_DIR}/port/render")
    endif()
    target_compile_definitions(ico_gamestate_live PRIVATE ${ICO_GAME_DEFINITIONS} ICO_GS_LIVE=1)
    # typedef.h has the game's unprototyped declarations
    target_compile_options(ico_gamestate_live PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes)
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_gamestate_live>)
    add_library(ico_credits_live OBJECT credits_live.c game_state_keep.c)
    target_include_directories(ico_credits_live PRIVATE "${_ico_gs_include}" ${_ico_gs_game_incs})
    target_compile_definitions(ico_credits_live PRIVATE ${ICO_GAME_DEFINITIONS})
    target_compile_options(ico_credits_live PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes
                           -iquote "${CMAKE_SOURCE_DIR}/port/ui")
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_credits_live>)
    target_link_libraries(ico_pc PRIVATE ico_achievements)
    # the Unused content engine: the game's tables (stageData, objLayout),
    # DATA.DF's directory (port/data df_pack.h) and Settings' host and
    # title return (port/ui's settings.h, "strings.h" by -iquote)
    add_library(ico_unused_live OBJECT unused_live.c)
    target_include_directories(ico_unused_live PRIVATE "${_ico_gs_include}"
                               "${CMAKE_CURRENT_SOURCE_DIR}" ${_ico_gs_game_incs}
                               $<TARGET_PROPERTY:ico_port_data,INTERFACE_INCLUDE_DIRECTORIES>)
    target_compile_definitions(ico_unused_live PRIVATE ${ICO_GAME_DEFINITIONS})
    target_compile_options(ico_unused_live PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes
                           -iquote "${CMAKE_SOURCE_DIR}/port/ui")
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_unused_live>)
    # the particle integrator's line for a position outside every room
    add_library(ico_particle_watch OBJECT particle_watch.c)
    target_include_directories(ico_particle_watch PRIVATE ${_ico_gs_game_incs})
    target_compile_definitions(ico_particle_watch PRIVATE ${ICO_GAME_DEFINITIONS})
    target_compile_options(ico_particle_watch PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes)
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_particle_watch>)
    # the Debug menu's lists checked against DATA.DF's directory (debug.c's
    # ADPCM TEST and Stage Select): the game's tables and port/data df_pack.h;
    # its tools held while an area loads (debug_menu_gate.c); the Stage
    # Setting tools' values kept between areas (stage_tool_keep.c)
    add_library(ico_debug_menu_live OBJECT debug_menu_live.c debug_menu_gate.c stage_tool_keep.c)
    target_include_directories(ico_debug_menu_live PRIVATE "${_ico_gs_include}"
                               "${CMAKE_CURRENT_SOURCE_DIR}" ${_ico_gs_game_incs}
                               $<TARGET_PROPERTY:ico_port_data,INTERFACE_INCLUDE_DIRECTORIES>)
    target_compile_definitions(ico_debug_menu_live PRIVATE ${ICO_GAME_DEFINITIONS})
    target_compile_options(ico_debug_menu_live PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes)
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_debug_menu_live>)
    # Load on a save state that cannot resume where it was saved: the game's
    # side (state_checkpoint_live.c), the checkpoint put in through the
    # game's own load at a Main tick's end (port/save/state_checkpoint.h
    # finds it in the state)
    add_library(ico_state_checkpoint_live OBJECT state_checkpoint_live.c)
    target_include_directories(ico_state_checkpoint_live PRIVATE "${_ico_gs_include}"
                               "${CMAKE_CURRENT_SOURCE_DIR}" ${_ico_gs_game_incs}
                               "${CMAKE_SOURCE_DIR}/port/platform" "${CMAKE_SOURCE_DIR}/port/save")
    target_compile_definitions(ico_state_checkpoint_live PRIVATE ${ICO_GAME_DEFINITIONS})
    target_compile_options(ico_state_checkpoint_live PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes)
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_state_checkpoint_live>)
    # Look at Yorda: the game's side (yorda_look_live.c), the look block's
    # calls at a Main pass's end (trace_host.c ico_host_main_tick); no game
    # function changes, so earlier versions' states resume in the same code
    add_library(ico_yorda_look_live OBJECT yorda_look_live.c)
    target_include_directories(ico_yorda_look_live PRIVATE "${_ico_gs_include}"
                               "${CMAKE_CURRENT_SOURCE_DIR}" ${_ico_gs_game_incs})
    target_compile_definitions(ico_yorda_look_live PRIVATE ${ICO_GAME_DEFINITIONS})
    target_compile_options(ico_yorda_look_live PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes)
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_yorda_look_live>)
    # Voice volume's sound effects: the characters' voice bank among the
    # sequencer's vabs (voice_bank_live.c), the gains' test that host_loop.c
    # installs; reads the game's tables only
    add_library(ico_voice_bank_live OBJECT voice_bank_live.c sound_name_live.c)
    target_include_directories(ico_voice_bank_live PRIVATE "${_ico_gs_include}"
                               "${CMAKE_CURRENT_SOURCE_DIR}" ${_ico_gs_game_incs})
    target_compile_definitions(ico_voice_bank_live PRIVATE ${ICO_GAME_DEFINITIONS})
    target_compile_options(ico_voice_bank_live PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes)
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_voice_bank_live>)
    # The game journal: the game's side (game_journal_live.c), the game read
    # into a sample at the end of each ico_gs_tick (gamestate.c); reads only
    add_library(ico_game_journal_live OBJECT game_journal_live.c)
    target_include_directories(ico_game_journal_live PRIVATE "${_ico_gs_include}"
                               "${CMAKE_CURRENT_SOURCE_DIR}" ${_ico_gs_game_incs})
    target_compile_definitions(ico_game_journal_live PRIVATE ${ICO_GAME_DEFINITIONS})
    target_compile_options(ico_game_journal_live PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes)
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_game_journal_live>)
endif()

# Save states (port/platform/state.h): state_host.c takes and puts back a
# state at the host loop's quiescent point (main_host.c polls it), with the
# slots' files, the picture and the [dev] keys; state_rules.c holds the
# decisions that need no game (state_rules.h).  Both in the program, either
# build (the renderer's part of a load under ICO_RD's twin, !ICO_HEADLESS).
if(TARGET ico_pc)
    target_sources(ico_pc PRIVATE state_host.c state_rules.c state_keys.c state_ready.c capsule.c)
endif()

# state_host: the conditions (each refusal reachable), the result texts, the
# slots' paths, the [dev] keys' values, the slot listing over a missing, an
# empty and a filled folder (each validity field changed, a damaged file, a
# picture) and the thumbnail's size and box filter.  CPU only; the full
# round trip is state_roundtrip_headless's.
# The replay capsule's decisions and manifest (capsule.h): when an anchor is
# taken (the first room, a stage change, a card save; not at the title, not
# while the load conditions refuse, a stage change within the minute after
# an anchor skipped, a trigger dropped after its wait) and the manifest's
# identity, settings and replay steps. CPU only, no game sources.
add_executable(capsule_test test/capsule_test.c capsule.c)
target_include_directories(capsule_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(capsule_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME capsule COMMAND capsule_test)
endif()

add_executable(state_host_test test/state_host_test.c state_rules.c state_ready.c)
target_include_directories(state_host_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(state_host_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(state_host_test PRIVATE ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME state_host COMMAND state_host_test "${CMAKE_CURRENT_BINARY_DIR}")
endif()

# state_keys: the Load state shortcut's way back (state_keys.c) and the moment
# it goes back to (state_kept.inc) over a game of the test's; state_replaced:
# the state the Quick save shortcut replaced in slot 1, kept and put back, with
# the writer and the rules compiled in so the file moves can fail in the test.
# CPU only.
foreach(_t state_keys state_replaced)
    add_executable(${_t}_test test/${_t}_test.c state_keys.c state_rules.c)
    target_include_directories(${_t}_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(${_t}_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(${_t}_test PRIVATE ico_platform)
    if(ICO_RUN_TESTS)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${_t}")
        add_test(NAME ${_t} COMMAND ${_t}_test "${CMAKE_CURRENT_BINARY_DIR}/${_t}")
    endif()
endforeach()
target_compile_definitions(state_keys_test PRIVATE
    ICO_STATE_HOST_SRC="${CMAKE_SOURCE_DIR}/port/game/state_host.c"
    ICO_MAIN_HOST_SRC="${CMAKE_SOURCE_DIR}/port/platform/main_host.c")
target_sources(state_replaced_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform/state_file.c")
target_compile_definitions(state_replaced_test PRIVATE ico_rename_replace=test_rename_replace
                                                       ico_remove=test_remove
                                                       ico_fopen=test_fopen
                                                       ico_fsync=test_fsync)

# state_shot: a save's picture and the pause picture (state_shot.inc) over a
# renderer of the test's: a save while the pause picture is still asked for.
# CPU only.
add_executable(state_shot_test test/state_shot_test.c state_rules.c)
target_include_directories(state_shot_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                   "${CMAKE_SOURCE_DIR}/port/render")
target_compile_options(state_shot_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(state_shot_test PRIVATE ico_platform)
if(ICO_RUN_TESTS)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/state_shot")
    add_test(NAME state_shot COMMAND state_shot_test "${CMAKE_CURRENT_BINARY_DIR}/state_shot")
endif()

# The view over a synthetic state, the signals, every achievement's condition
# through crafted transitions (once, suspended, yorda_safe counting, a version 1 file), the file round
# trip and the popup rate limit. CPU only.
add_executable(achievements_test test/achievements_test.c gamestate.c
    ../ui/strings.c ../ui/strings_en.c ../ui/strings_fr.c ../ui/strings_de.c
    ../ui/strings_it.c ../ui/strings_es.c ../ui/strings_ja.c ../ui/strings_ko.c ../ui/strings_zh.c
    ../ui/strings_ru_bobttz.c ../ui/strings_ru_cobra838.c ../ui/strings_pt_br.c
    ../platform/host_config.c)
target_include_directories(achievements_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(achievements_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS}
                       -iquote "${CMAKE_SOURCE_DIR}/port/ui")
# gamestate.c reads ico_region (region.h) and no ico2/ source is compiled
# here, so ico_link_region's scan does not reach this program; the strings
# read the selected disc's pack serial too
target_link_libraries(achievements_test PRIVATE ico_achievements ico_region)
if(ICO_RUN_TESTS)
    # one run per disc (stats.stages / stats.stages_jpn / stats.stages_kor,
    # run.slot_N_* / run.jpn_slot_N_* / run.kor_slot_N_*), each in its own
    # folder (the test's files sit in it)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/achievements_jpn")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/achievements_kor")
    foreach(_slug ntsc aug6 jun26 cn)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/achievements_${_slug}")
    endforeach()
    add_test(NAME achievements COMMAND achievements_test "${CMAKE_CURRENT_BINARY_DIR}" pal)
    add_test(NAME achievements_jpn
             COMMAND achievements_test "${CMAKE_CURRENT_BINARY_DIR}/achievements_jpn" jpn)
    add_test(NAME achievements_kor
             COMMAND achievements_test "${CMAKE_CURRENT_BINARY_DIR}/achievements_kor" kor)
    foreach(_slug ntsc aug6 jun26 cn)
        add_test(NAME achievements_${_slug}
                 COMMAND achievements_test "${CMAKE_CURRENT_BINARY_DIR}/achievements_${_slug}"
                         ${_slug})
    endforeach()
endif()

# --- The model viewer -----------------------------------
if(TARGET ico_pc)
    # title_logo.c: the title's logo hidden under Settings and
    # Extras, asked by seki/src/RegistPacket.c; model_viewer_member.c: the
    # early show title art's members registered on the host stage
    # (charFileManager.c ico_char_file_image); title_icon.c: the application
    # icon's capture on the title (the letter I alone over black and white,
    # title_icon.h), stepped from title_logo.c
    add_library(ico_model_viewer_live OBJECT model_viewer.c model_viewer_cam.c model_viewer_member.c model_viewer_motion.c model_viewer_table.c motion_name.c title_logo.c title_icon.c)
    ico_include_dirs(sugipon _ico_mv_game_incs)
    # port/data: df_pack.h (the June 2001 demo's DATA.DF asked for a stage's pack)
    # port/platform: app_icon.h (title_icon.c)
    target_include_directories(ico_model_viewer_live PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                               ${_ico_mv_game_incs}
                               $<TARGET_PROPERTY:ico_port_data,INTERFACE_INCLUDE_DIRECTORIES>
                               "${CMAKE_SOURCE_DIR}/port/platform")
    if(NOT ICO_HEADLESS)
        target_include_directories(ico_model_viewer_live PRIVATE "${CMAKE_SOURCE_DIR}/port/render")
    endif()
    target_compile_definitions(ico_model_viewer_live PRIVATE ${ICO_GAME_DEFINITIONS})
    # port/ui's "strings.h" by -iquote, so <strings.h> stays the C library's
    target_compile_options(ico_model_viewer_live PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes
                           -iquote "${CMAKE_SOURCE_DIR}/port/ui")
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_model_viewer_live>)
endif()
# photo_view.c: photo mode's camera in the game's matrices, called
# by main.c each tick; eye_trail.c: the shadows' eye trails in the world,
# which enemyParts.c pushes to and draws from photo mode's camera;
# frame_go.c: the closed frame's picture, from main.c's scheduler;
# tex_zoom.c: the camera's zoom for the texture level; built as
# the model viewer is (the game's include path and record layout), in the
# headless build too.  photo_mode.h names rd.h's
# RdCamera (the struct only), so port/render is on its include path in both
# builds, as it is for ico_options.
if(TARGET ico_pc)
    add_library(ico_photo_view_live OBJECT photo_view.c eye_trail.c frame_go.c tex_zoom.c)
    ico_include_dirs(seki _ico_pv_game_incs)
    target_include_directories(ico_photo_view_live PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                               "${CMAKE_SOURCE_DIR}/port/render" ${_ico_pv_game_incs})
    target_compile_definitions(ico_photo_view_live PRIVATE ${ICO_GAME_DEFINITIONS})
    target_compile_options(ico_photo_view_live PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes)
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_photo_view_live>)
endif()
# camera_wall.c, camera_wall_stage.c: the blended camera's path through the
# stage's collision, which GsBase.c's flip asks at every tick
# (camera_wall.h); built as photo_view.c is (the game's include path and record
# layout), in the headless build too; port/platform for the log helper
if(TARGET ico_pc)
    add_library(ico_camera_wall_live OBJECT camera_wall.c camera_wall_stage.c)
    ico_include_dirs(fumi _ico_cw_game_incs)
    target_include_directories(ico_camera_wall_live PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                               "${CMAKE_SOURCE_DIR}/port/render" "${CMAKE_SOURCE_DIR}/port/platform"
                               ${_ico_cw_game_incs})
    target_compile_definitions(ico_camera_wall_live PRIVATE ${ICO_GAME_DEFINITIONS})
    target_compile_options(ico_camera_wall_live PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes)
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_camera_wall_live>)
endif()
# yorda_trip_live.c, yorda_trip_source.c: Yorda trips' game side (the stage
# load's motion copies, InitIcoMisc's hook; the run-pulled tick, actGirlHand's)
# and the pack reader; built as photo_view.c is (the game's include path and
# record layout), in the headless build too; port/data for df_pack.h and
# vfs.h, port/platform for diag_host.h
if(TARGET ico_pc)
    add_library(ico_yorda_trip_live OBJECT yorda_trip_live.c yorda_trip_source.c)
    ico_include_dirs(fumi _ico_yt_game_incs)
    target_include_directories(ico_yorda_trip_live PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                               "${CMAKE_SOURCE_DIR}/port/render" "${CMAKE_SOURCE_DIR}/port/platform"
                               $<TARGET_PROPERTY:ico_port_data,INTERFACE_INCLUDE_DIRECTORIES>
                               ${_ico_yt_game_incs})
    target_compile_definitions(ico_yorda_trip_live PRIVATE ${ICO_GAME_DEFINITIONS})
    target_compile_options(ico_yorda_trip_live PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes)
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_yorda_trip_live>)
endif()
# demo_host.c: the June 2001 demo's sceDemoStart (the magazine menu's settings,
# here the port's), which common/src/main.c calls on that disc; port code, in
# the program only (ico2/common/src/demoDisc.c, the PS2's, is not built)
if(TARGET ico_pc)
    add_library(ico_demo_host OBJECT demo_host.c)
    target_include_directories(ico_demo_host PRIVATE "${ICO_COMPAT_DIR}"
                               "${CMAKE_SOURCE_DIR}/port/platform")
    target_compile_options(ico_demo_host PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(ico_demo_host PRIVATE ico_options ico_config)
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_demo_host>)
endif()
# title_logo_test: the title's logo hidden under Settings and
# Extras from the title, never by the pause menu's, and shown again on the
# title's menu; the game's globals and the menus' answers stubbed; the
# icon capture's pass (I alone) and steps (title_icon.c) with the renderer
# (its pass and its hold of the title's picture) and the icon files stubbed.
# CPU only.
add_executable(title_logo_test test/title_logo_test.c title_logo.c title_icon.c)
target_include_directories(title_logo_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                           "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(title_logo_test PRIVATE ico_region) # title_logo.c reads the region's title rows
# port/ui's "settings.h" by -iquote, so <strings.h> stays the C library's
target_compile_options(title_logo_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS}
                       -iquote "${CMAKE_SOURCE_DIR}/port/ui")
if(ICO_RUN_TESTS)
    add_test(NAME title_logo COMMAND title_logo_test)
endif()

# model_viewer_headless: the headless program from the boot through
# Settings > Extras > Models to the first model and back to the title, its
# log checked (test/model_viewer_headless.cmake). The
# disc image is needed (skipped without it); one game run, so alone.
if(TARGET ico_pc AND ICO_HEADLESS AND ICO_RUN_TESTS)
    add_test(NAME model_viewer_headless
             COMMAND "${CMAKE_COMMAND}" "-DICO_PC=$<TARGET_FILE:ico_pc>" "-DISO=${ICO_DISC_IMAGE}"
                     "-DPAD=${CMAKE_CURRENT_SOURCE_DIR}/test/model_viewer_pad.txt"
                     "-DDIR=${CMAKE_CURRENT_BINARY_DIR}/model_viewer_run"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/model_viewer_headless.cmake")
    set_tests_properties(model_viewer_headless PROPERTIES RUN_SERIAL TRUE TIMEOUT 300
                         SKIP_REGULAR_EXPRESSION "model_viewer_headless: skipped")
endif()

# state_roundtrip_headless: save states in the headless program in stage
# 22, driven by test/state_roundtrip_pad.txt (test/state_roundtrip_headless.cmake):
# a save on the pause menu, play, a hash, the load, the same play again and
# the hash equal (on a difference, tools/state_region_diff.py names the
# first differing symbols from the two dumps of the hash's tick). state_roundtrip_headless_settings: a state saved by one
# run with two simulation keys set loads in a second without them (never
# refused for a setting): the one line naming both, the two fix-ups logged,
# the run to its end. state_roundtrip_headless_back: the Load state shortcut
# pressed again goes back to the kept moment, which hashes as it did before
# the load. The disc image is needed; save states are off on a
# sanitizer build; both skipped then (cmake -P cannot exit 77 at CMake 3.25,
# so the skip is the message). Game runs, so alone.
if(TARGET ico_pc AND ICO_HEADLESS AND ICO_RUN_TESTS)
    foreach(_mode roundtrip settings back)
        set(_test state_roundtrip_headless)
        if(NOT _mode STREQUAL "roundtrip")
            set(_test state_roundtrip_headless_${_mode})
        endif()
        add_test(NAME ${_test}
                 COMMAND "${CMAKE_COMMAND}" "-DICO_PC=$<TARGET_FILE:ico_pc>" "-DISO=${ICO_DISC_IMAGE}"
                         "-DPAD=${CMAKE_CURRENT_SOURCE_DIR}/test/state_roundtrip_pad.txt"
                         "-DDIR=${CMAKE_CURRENT_BINARY_DIR}/${_test}_run" "-DMODE=${_mode}"
                         "-DSANITIZE=${ICO_SANITIZE}" "-DPYTHON=${Python3_EXECUTABLE}"
                         "-DTOOL=${CMAKE_SOURCE_DIR}/tools/state_region_diff.py"
                         "-DMAP=$<TARGET_FILE_DIR:ico_pc>/ico_pc.map"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/state_roundtrip_headless.cmake")
        set_tests_properties(${_test} PROPERTIES RUN_SERIAL TRUE TIMEOUT 300
                             SKIP_REGULAR_EXPRESSION "${_test}: skipped")
    endforeach()
endif()

# unused_content_test: Extras > Unused content's rows, flag and start
# (unused_content.c) and its engine (unused_live.c, game_state_keep.c) over
# stubs of the game, DATA.DF and Settings: each row's stage on the disc, the
# rows each disc's DATA.DF has (fake stageData, stubbed ico_df_has and
# ico_df_find_member), the engine indirection, the test rooms' start (the
# boy, the girl and the sword at -exitData[0].pos, the entrance row not
# used), the camera-zone move over a fake camera set (inside a zone: none;
# outside: the lowest zone with a floor in its box at his skeleton's root
# height, the girl with him at hers, the probe from the moved root), the
# boy's log lines with the camera beside him, the return to the title and its log,
# the reopen of Options on the page, the failures. CPU only, one run per disc.
ico_include_dirs(common _ico_unused_incs)
add_executable(unused_content_test test/unused_content_test.c unused_content.c unused_live.c
    game_state_keep.c)
target_include_directories(unused_content_test PRIVATE ${_ico_unused_incs} "${_ico_gs_include}"
                           "${CMAKE_CURRENT_SOURCE_DIR}"
                           $<TARGET_PROPERTY:ico_port_data,INTERFACE_INCLUDE_DIRECTORIES>)
target_compile_definitions(unused_content_test PRIVATE ICO_HOST=1)
# port/ui's settings.h and "strings.h" by -iquote, so <strings.h> stays the C
# library's
target_compile_options(unused_content_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_GAME_WARNINGS}
                       -iquote "${CMAKE_SOURCE_DIR}/port/ui")
target_link_libraries(unused_content_test PRIVATE ico_region)
if(ICO_RUN_TESTS)
    add_test(NAME unused_content COMMAND unused_content_test "${CMAKE_CURRENT_BINARY_DIR}")
    foreach(_slug jpn kor cn ntsc aug6 jun26)
        add_test(NAME unused_content_${_slug}
                 COMMAND unused_content_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
    endforeach()
endif()

# charfile_image_test: the early show title art's hook in the game
# (ico2/common/src/charFileManager.c ico_char_file_image) by its text: its
# twins are the model and texture loaders' bodies line for line but for the
# read from the cdvd handle, and its dispatch is the pack loop's
# (ico2/fumi/ios/cdvd.c iosCdvdMgrPackLoad). CPU only, no game linked.
add_executable(charfile_image_test test/charfile_image_test.c)
target_compile_options(charfile_image_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME charfile_image
             COMMAND charfile_image_test "${CMAKE_SOURCE_DIR}/ico2/common/src/charFileManager.c"
                     "${CMAKE_SOURCE_DIR}/ico2/fumi/ios/cdvd.c")
endif()

# unused_movie_test: the attract movie row (unused_live.c beginMovie and its
# poll) over stubs of the game, DATA.DF and Settings: the start on the
# European disc (the return stage, the theme fade, the stage switch with
# op.c's fades, the flag, no state kept), the return as "movie ended" or
# "skipped", Options' reopen on the page, the failed starts; on the other
# discs the refusal before the engine. CPU only, one run per disc.
add_executable(unused_movie_test test/unused_movie_test.c unused_content.c unused_live.c
    game_state_keep.c)
target_include_directories(unused_movie_test PRIVATE ${_ico_unused_incs} "${_ico_gs_include}"
                           "${CMAKE_CURRENT_SOURCE_DIR}"
                           $<TARGET_PROPERTY:ico_port_data,INTERFACE_INCLUDE_DIRECTORIES>)
target_compile_definitions(unused_movie_test PRIVATE ICO_HOST=1)
target_compile_options(unused_movie_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_GAME_WARNINGS}
                       -iquote "${CMAKE_SOURCE_DIR}/port/ui")
target_link_libraries(unused_movie_test PRIVATE ico_region)
if(ICO_RUN_TESTS)
    add_test(NAME unused_movie COMMAND unused_movie_test "${CMAKE_CURRENT_BINARY_DIR}")
    foreach(_slug jpn kor cn ntsc aug6 jun26)
        add_test(NAME unused_movie_${_slug}
                 COMMAND unused_movie_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
    endforeach()
endif()

# credits_test: the game's staffroll.c over a short table in the disc's forms,
# with the font stubbed to record the posted and printed lines: the port
# credit's lines come after the disc's, the heading then the name in the
# roll's forms, and the roll ends after them; then the lock ([dev]
# unlock_credits through the ini) and a start with no engine; then
# credits_live.c's failure paths and the ways out (Start in each scene, the
# roll's end, back to Extras' Credits row; the real ending's roll does not
# react) over stubs of the game and Settings, the roll's end and the ending's
# save step the game's own (ico2/script/src/end.c, linked whole, the rest of
# the game it names stubbed by credits_end_stubs.c). CPU only.
ico_include_dirs(script _ico_credits_incs)
add_executable(credits_test test/credits_test.c test/credits_end_stubs.c credits.c credits_live.c
    game_state_keep.c "${CMAKE_SOURCE_DIR}/ico2/common/src/staffroll.c"
    "${CMAKE_SOURCE_DIR}/ico2/script/src/end.c" ../platform/host_config.c)
target_include_directories(credits_test PRIVATE ${_ico_credits_incs} "${_ico_gs_include}"
                           "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_definitions(credits_test PRIVATE ICO_HOST=1)
target_compile_options(credits_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS} -iquote "${CMAKE_SOURCE_DIR}/port/ui")
target_link_libraries(credits_test PRIVATE ico_config ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME credits COMMAND credits_test "${CMAKE_CURRENT_BINARY_DIR}")
    # the same on the Japanese disc's region (STAFF1 58, the scene layout 52)
    add_test(NAME credits_jpn COMMAND credits_test "${CMAKE_CURRENT_BINARY_DIR}" jpn)
    # and the Korean disc's (the Japanese values: STAFF1 58, the scene layout 52)
    add_test(NAME credits_kor COMMAND credits_test "${CMAKE_CURRENT_BINARY_DIR}" kor)
    # and the other four discs' (credits_test.c test_region lists each row's numbers)
    foreach(_slug ntsc aug6 jun26 cn)
        add_test(NAME credits_${_slug} COMMAND credits_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
    endforeach()
endif()
