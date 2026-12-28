# port/ui: the port's runtime text, layout extension, strings, popups and
# menus.
#
#   ico_ui              the game's copy, compiled into ico_pc: ICO_RD in the
#                       window build (draws through port/render, with
#                       ui_host.c and touch_ui.c), measure-only headless;
#                       with the Settings menu's sources (ico_ui_settings:
#                       settings.c, ui_list.c, ui_hint.c, gallery.c,
#                       photo_ui.c, ui_mouse.c, ui_mouse_geom.c,
#                       touch_edit_ui.c)
#   ico_gallery_live    gallery_play.c, the music gallery's engine (the
#                       game's sound calls), in ico_pc
#   ico_ui_cpu          the CPU copy with the Settings sources, for the
#                       settings tests
#   ico_ui_rd           the sources with ICO_RD for ui_test and
#                       menu_text_test (needs ico_render)
#   ico_ui_settings_rd  ico_ui_rd with the Settings sources and
#                       touch_ui.c (the touch overlay's button pictures), for
#                       settings_render
#   ico_ui_font_rd      font.c alone with ICO_RD, for the render tests and
#                       rd_replay_tool
#
# pad_glyphs.cmake embeds the button pictures' SVG files the same way
# (_ui_pad_glyph_data, in _ui_sources).
#
# The font files (Arimo, Noto Sans JP's subset for the characters Arimo
# has no glyph for: the Japanese text, the language names, the button
# marks, Noto Sans KR's for the Hangul neither has: the Korean text, and
# Noto Sans TC's for the Chinese text's ideographs) are
# embedded as C arrays generated at build time (embed_font.cmake), so the
# program needs no file beside them. _ui_font_srcs: the four, in every
# program that compiles font.c.
#
# The string tables (strings.c and strings_<lang>.c, _ui_string_srcs) read
# the selected disc's pack serial (port/core), so every program that
# compiles them links ico_region.

set(_ui_font "${CMAKE_SOURCE_DIR}/port/assets/fonts/Arimo-Regular.ttf")
set(_ui_font_c "${CMAKE_CURRENT_BINARY_DIR}/ui_font_data.c")
add_custom_command(
    OUTPUT "${_ui_font_c}"
    COMMAND "${CMAKE_COMMAND}" "-DIN=${_ui_font}" "-DOUT=${_ui_font_c}" -P
            "${CMAKE_CURRENT_SOURCE_DIR}/embed_font.cmake"
    DEPENDS "${_ui_font}" "${CMAKE_CURRENT_SOURCE_DIR}/embed_font.cmake"
    COMMENT "Embedding the UI font"
    VERBATIM)
# the Japanese text's font (Noto Sans JP, the subset tools/subset_font_ja.py
# makes): the characters Arimo has no glyph for (font.c)
set(_ui_font_ja "${CMAKE_SOURCE_DIR}/port/assets/fonts/NotoSansJP-Regular-subset.ttf")
set(_ui_font_ja_c "${CMAKE_CURRENT_BINARY_DIR}/ui_font_ja_data.c")
add_custom_command(
    OUTPUT "${_ui_font_ja_c}"
    COMMAND "${CMAKE_COMMAND}" "-DIN=${_ui_font_ja}" "-DOUT=${_ui_font_ja_c}" -DNAME=ui_font_ja_ttf
            -P "${CMAKE_CURRENT_SOURCE_DIR}/embed_font.cmake"
    DEPENDS "${_ui_font_ja}" "${CMAKE_CURRENT_SOURCE_DIR}/embed_font.cmake"
    COMMENT "Embedding the UI font for Japanese"
    VERBATIM)
# the Korean text's font (Noto Sans KR, the subset tools/subset_font_ko.py
# makes): the Hangul neither Arimo nor the Japanese font has (font.c)
set(_ui_font_ko "${CMAKE_SOURCE_DIR}/port/assets/fonts/NotoSansKR-Regular-subset.ttf")
set(_ui_font_ko_c "${CMAKE_CURRENT_BINARY_DIR}/ui_font_ko_data.c")
add_custom_command(
    OUTPUT "${_ui_font_ko_c}"
    COMMAND "${CMAKE_COMMAND}" "-DIN=${_ui_font_ko}" "-DOUT=${_ui_font_ko_c}" -DNAME=ui_font_ko_ttf
            -P "${CMAKE_CURRENT_SOURCE_DIR}/embed_font.cmake"
    DEPENDS "${_ui_font_ko}" "${CMAKE_CURRENT_SOURCE_DIR}/embed_font.cmake"
    COMMENT "Embedding the UI font for Korean"
    VERBATIM)
# the Chinese text's font (Noto Sans TC, the subset tools/subset_font_zh.py
# makes): the ideographs the Japanese font lacks, and all of the Chinese
# text's while the language is Chinese (font.c)
set(_ui_font_zh "${CMAKE_SOURCE_DIR}/port/assets/fonts/NotoSansTC-Regular-subset.ttf")
set(_ui_font_zh_c "${CMAKE_CURRENT_BINARY_DIR}/ui_font_zh_data.c")
add_custom_command(
    OUTPUT "${_ui_font_zh_c}"
    COMMAND "${CMAKE_COMMAND}" "-DIN=${_ui_font_zh}" "-DOUT=${_ui_font_zh_c}" -DNAME=ui_font_zh_ttf
            -P "${CMAKE_CURRENT_SOURCE_DIR}/embed_font.cmake"
    DEPENDS "${_ui_font_zh}" "${CMAKE_CURRENT_SOURCE_DIR}/embed_font.cmake"
    COMMENT "Embedding the UI font for Chinese"
    VERBATIM)
set(_ui_font_srcs "${_ui_font_c}" "${_ui_font_ja_c}" "${_ui_font_ko_c}" "${_ui_font_zh_c}")
# strings_ru_bobttz.c, strings_ru_cobra838.c, strings_pt_br.c: the community
# translations (docs/TRANSLATING.md)
set(_ui_string_srcs strings.c strings_en.c strings_fr.c strings_de.c strings_it.c strings_es.c
                    strings_ja.c strings_ko.c strings_zh.c strings_ru_bobttz.c
                    strings_ru_cobra838.c strings_pt_br.c)

# the button pictures of other controllers and the two full-pull pictures
# (pad_glyphs.c over the 136 SVG files pad_glyphs.cmake embeds:
# _ui_pad_glyph_data)
include("${CMAKE_CURRENT_SOURCE_DIR}/pad_glyphs.cmake")

set(_ui_sources
    font.c
    layout_ext.c
    menu_font.c
    menu_text.c
    menu_text_discs.c
    pad_glyphs.c
    place_line.c
    popup.c
    soft_notice.c
    start_lettering.c
    states_notice.c
    ui_fps_text.c
    ${_ui_string_srcs}
    ${_ui_font_srcs}
    ${_ui_pad_glyph_data})

# layout_ext.h includes the game's layout_texture.h (LtProp, LtProperty),
# whose typedef.h has unprototyped declarations the port warnings reject
ico_include_dirs(common _ico_ui_game_incs)
set_source_files_properties(layout_ext.c menu_font.c menu_text.c menu_text_discs.c place_line.c popup.c settings.c start_lettering.c ui_fps_text.c
                            settings_newgame.c settings_states.c settings_states_key.c settings_pause_rows.c settings_step.c ui_list.c settings_ra.c
                            settings_kb2.c settings_remap.c settings_wrap.c settings_dumps.c settings_journey.c
                            ui_hint.c gallery.c photo_ui.c ui_mouse.c touch_ui.c ui_fps.c
                            touch_edit_ui.c subtitle_text.c PROPERTIES
                            COMPILE_OPTIONS "-Wno-strict-prototypes")

function(ico_ui_library name rd)
    add_library(${name} OBJECT ${_ui_sources} ${ARGN})
    target_include_directories(${name} PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
                               PRIVATE "${CMAKE_SOURCE_DIR}/port/third_party/stb"
                                       ${_ico_ui_game_incs})
    target_compile_definitions(${name} PRIVATE ICO_HOST=1)
    # the selected disc's pack serial (strings.c); the programs link it
    target_link_libraries(${name} PUBLIC ico_region)
    # the game's record layout (LtProperty's bit-fields: -mno-ms-bitfields on
    # Windows), since layout_ext.c shares the game's tables
    target_compile_options(${name} PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                                           ${ICO_PORT_WARNINGS})
    if(rd)
        target_compile_definitions(${name} PRIVATE ICO_RD=1)
        target_link_libraries(${name} PUBLIC ico_render)
    endif()
endfunction()

# the game's layout_texture.c reads its tables through layout_ext.h
target_include_directories(ico_common PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")

# the Settings menu's view of the port's option modules (includes only; the
# programs link the libraries)
set(_ui_settings_deps ico_achievements ico_audio ico_input ico_options ico_config)
function(ico_ui_settings name)
    # the mouse pointer in the menus (ui_mouse.c, its arithmetic
    # in ui_mouse_geom.c; the pointer's state is port/input's pointer.c);
    # the port text's language from [ui] language and the disc (ui_lang.c);
    # the Edit layout page's side of the touch layout editor (touch_edit_ui.c)
    # the Graphics page's rows and Apply (settings_graphics.c)
    # Extras' Back up your data and Restore from a backup (settings_backup.c)
    # Extras' Add to the applications menu (settings_desktop.c)
    # the bug-report dumps folder by its full path (settings_dumps.c)
    # the Save states page's cards, actions and F6 latch (settings_states.c),
    # the Quick save shortcut in play (settings_states_key.c)
    # the pause menu's port rows' places, its Achievements row and the
    # Achievements page's shortcut (settings_pause_rows.c)
    # Extras > Unused content's host (settings_unused.c)
    # the game variants rows' values, notes and per-disc rule (settings_variants.c)
    # Gameplay > Cutscenes > Keep zoom between shots' per-disc rule and step
    # (settings_zoom_keep.c)
    # Developer's Keep stage settings and Free movement (settings_dev_rows.c)
    # the pause menu's journey lines (settings_journey.c)
    # Controls > Light bar's query: a connected pad with an RGB light (settings_light.c)
    # Options > RetroAchievements: the account's page over port/ra/ra_host.h's
    # calls (a host the window build installs), its fields and the character
    # grid (settings_ra.c)
    # Controls > Trigger stages' row and the query that shows it (settings_stages.c)
    # the Upscaling rows: FSR 3.1 and its quality (settings_upscale.c)
    # held Left/Right on the value rows, L1/R1 on the colour rows (settings_step.c)
    # the Audio page's gain rows' keys and categories, Voice volume read from
    # Effects volume in a config without its key (settings_audio.c)
    # the New Game screen (settings_newgame.c) and the Customize pages' draft
    # of the journey's difficulty (settings_difficulty.c)
    # Controls > Button pictures and the set in force once a frame (settings_pads.c)
    # Remap controls' Player row and Yorda's keys (settings_kb2.c), its
    # capture and its rows' texts (settings_remap.c); a note's lines (settings_wrap.c)
    # the Main page's Language row on every disc and the language names (settings_language.c)
    # a community translation's subtitles as text (subtitle_text.c, jimaku.c's
    # hook, over port/game's tables: subtitles_ru_bobttz.c, subtitles_ru_cobra838.c,
    # subtitles_pt_br.c)
    target_sources(${name} PRIVATE settings.c settings_graphics.c settings_backup.c settings_desktop.c settings_dumps.c
                                   settings_states.c settings_states_key.c settings_pause_rows.c settings_unused.c settings_variants.c settings_zoom_keep.c settings_dev_rows.c settings_journey.c settings_stages.c settings_light.c settings_ra.c settings_upscale.c settings_step.c settings_audio.c ui_list.c
                                   settings_newgame.c settings_difficulty.c settings_pads.c settings_kb2.c settings_remap.c settings_wrap.c settings_language.c ui_hint.c gallery.c photo_ui.c ui_mouse.c ui_mouse_geom.c
                                   ui_lang.c touch_edit_ui.c subtitle_text.c
                                   "${CMAKE_SOURCE_DIR}/port/game/subtitles_ru_bobttz.c"
                                   "${CMAKE_SOURCE_DIR}/port/game/subtitles_ru_cobra838.c"
                                   "${CMAKE_SOURCE_DIR}/port/game/subtitles_pt_br.c")
    foreach(_lib ${_ui_settings_deps})
        target_include_directories(${name} PRIVATE
                                   $<TARGET_PROPERTY:${_lib},INTERFACE_INCLUDE_DIRECTORIES>)
    endforeach()
endfunction()

if(TARGET ico_pc)
    if(NOT ICO_HEADLESS AND TARGET ico_render)
        # touch_ui.c, the touch overlay's drawing (reads port/input's
        # touch.h through ico_ui_settings' include path); ui_fps.c, the
        # Frame rate counter's; ui_prims.c, the flat shapes touch_ui.c and the
        # start-up screen's symbol (port/platform/start_symbol_draw.c) draw
        ico_ui_library(ico_ui ON ui_host.c touch_ui.c touch_disc_cache.c ui_prims.c ui_fps.c)
        if(TARGET SDL3::SDL3-shared)
            # ui_host.c posts SDL_EVENT_QUIT for the title's "Quit to
            # desktop" (the headers only; ico_pc links SDL3)
            target_compile_definitions(ico_ui PRIVATE ICO_UI_HAVE_SDL=1)
            target_include_directories(ico_ui PRIVATE
                $<TARGET_PROPERTY:SDL3::SDL3-shared,INTERFACE_INCLUDE_DIRECTORIES>)
        endif()
    else()
        ico_ui_library(ico_ui OFF)
    endif()
    ico_ui_settings(ico_ui)
    target_include_directories(ico_ui PRIVATE
        $<TARGET_PROPERTY:ico_port_data,INTERFACE_INCLUDE_DIRECTORIES>)
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_ui>)
    # the music gallery's engine (gallery_play.c): the game's sound calls, so
    # the game's include path, definitions and record layout
    add_library(ico_gallery_live OBJECT gallery_play.c)
    ico_include_dirs(common _ico_gallery_incs)
    target_include_directories(ico_gallery_live PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                               ${_ico_gallery_incs}
                               $<TARGET_PROPERTY:ico_audio,INTERFACE_INCLUDE_DIRECTORIES>
                               $<TARGET_PROPERTY:ico_port_data,INTERFACE_INCLUDE_DIRECTORIES>)
    target_compile_definitions(ico_gallery_live PRIVATE ${ICO_GAME_DEFINITIONS})
    target_compile_options(ico_gallery_live PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS} -Wno-strict-prototypes)
    target_sources(ico_pc PRIVATE $<TARGET_OBJECTS:ico_gallery_live>)
    target_include_directories(ico_pc PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(ico_pc PRIVATE ${_ui_settings_deps})
endif()

# --- settings_test (CPU) ------------------------------------------------------
# The Settings menu built over fake game tables shaped like the PAL ones and
# run by the real layout_texture.c (measure-only text, the gif calls
# stubbed): the rows of each page, value cycling into the setters and the
# texts, the remap capture, the boot-skip mapping over a synthetic config,
# and the navigation repoint.
ico_ui_library(ico_ui_cpu OFF)
ico_ui_settings(ico_ui_cpu)
ico_include_dirs(common _ico_ui_settings_incs)
# ico_settings_test(<name> <main.c> [PAL_ONLY]): a settings test program over
# the shared fixture (settings_fixture.c) and sources, and its ctest <name>
# without the _test suffix (with PAL_ONLY, not its other discs' runs)
function(ico_settings_test name main_c)
    add_executable(${name} ${main_c} test/settings_fixture.c
        $<TARGET_OBJECTS:ico_ui_cpu>
        "${CMAKE_SOURCE_DIR}/ico2/common/src/layout_texture.c"
        "${CMAKE_SOURCE_DIR}/port/game/gamestate.c"
        "${CMAKE_SOURCE_DIR}/port/platform/host_config.c")
    target_include_directories(${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                               ${_ico_ui_settings_incs} "${CMAKE_SOURCE_DIR}/port/platform"
                               "${CMAKE_SOURCE_DIR}/port/include")
    target_compile_definitions(${name} PRIVATE ICO_HOST=1)
    target_compile_options(${name} PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                           ${ICO_GAME_WARNINGS})
    target_link_libraries(${name} PRIVATE ${_ui_settings_deps} ico_platform ico_math)
    if(NOT WIN32)
        target_link_libraries(${name} PRIVATE m)
    endif()
    if(ICO_RUN_TESTS)
        string(REGEX REPLACE "_test$" "" _test "${name}")
        add_test(NAME ${_test} COMMAND ${name} "${CMAKE_CURRENT_BINARY_DIR}")
        if(NOT "PAL_ONLY" IN_LIST ARGN)
            # the Japanese and the Korean disc's runs (the fixture's tables at
            # that disc's numbers, from its region row)
            add_test(NAME ${_test}_jpn COMMAND ${name} "${CMAKE_CURRENT_BINARY_DIR}" jpn)
            add_test(NAME ${_test}_kor COMMAND ${name} "${CMAKE_CURRENT_BINARY_DIR}" kor)
            # and the Asian disc's (the Korean program on the Japanese records)
            add_test(NAME ${_test}_cn COMMAND ${name} "${CMAKE_CURRENT_BINARY_DIR}" cn)
        endif()
    endif()
endfunction()
ico_settings_test(settings_test test/settings_test.c)
# settings_pads_test: Controls > Button pictures (settings_pads.c): Auto from
# the last pad, the sets chosen by hand, the row's values and key, a set not
# complete skipped; the European disc only (it ran there alone inside
# settings_test before)
ico_settings_test(settings_pads_test test/settings_pads_test.c PAL_ONLY)

# settings_extras_test: the Extras and Characters pages and the pages that
# hide the title's logo
ico_settings_test(settings_extras_test test/settings_extras_test.c)
# settings_states_test: the Save states page, the pause menu's rows at pitch 16
# (Photo mode, Save states, Achievements; End Game 16 lower with all three)
# (Square there does nothing) and the Continue screen's Square prompt over a fake
# host and a fake Continue screen; Extras has no Save states row (the other discs' runs: the pause
# rows, Extras and the prompt on their numbers)
ico_settings_test(settings_states_test test/settings_states_test.c)
# settings_state_key_test: the Save state and Load state shortcuts by where the
# game is (settings_states_key.c, port/platform/window_shortcuts.c) with the
# rules of where a state can be saved (port/game/state_rules.c); the loaded
# notice (states_notice.c) with the rules of the way back (state_keys.c)
ico_settings_test(settings_state_key_test test/settings_state_key_test.c)
target_sources(settings_state_key_test PRIVATE "${CMAKE_SOURCE_DIR}/port/platform/window_shortcuts.c"
                                               "${CMAKE_SOURCE_DIR}/port/game/state_keys.c"
                                               "${CMAKE_SOURCE_DIR}/port/game/state_rules.c")
target_include_directories(settings_state_key_test PRIVATE "${CMAKE_SOURCE_DIR}/port/game")
# settings_extra_test: more Settings menu tests; each settings test file
# stays well under the source size cap (tools/check_no_rom.sh), so new
# settings tests go in settings_extra_test.c or, once it is near the cap, in
# a program of their own (settings_adapter_test.c)
ico_settings_test(settings_extra_test test/settings_extra_test.c)
# settings_adapter_test: Options > Graphics > Graphics card (the row, its
# names, Apply on another card with Keep and Revert, a fake host)
ico_settings_test(settings_adapter_test test/settings_adapter_test.c)
# settings_kb2_test: Controls > Keyboard for player 2 and Remap controls'
# Player row with Yorda's keys (settings_kb2.c, port/input/kb2.c): the row,
# the page with the switch off and on, her capture (keys only), Square,
# Reset and what is written
ico_settings_test(settings_kb2_test test/settings_kb2_test.c)
# settings_marks_test: the window's up and down marks (issue 255): the list
# component's alone (ui_list.c), then every page the menu builds put in front
# and walked down and up, the marks shown exactly while rows are out of view
# that way; a page of a new kind without them fails
ico_settings_test(settings_marks_test test/settings_marks_test.c)
# settings_invert_test: Controls > Invert camera left/right and up/down
# ([input] camera_invert_x, camera_invert_y): the rows (after Stick fix, a
# phone too, notes, Left/Right, the save, no mouse row, an old mouse_invert_y),
# the menus with the right stick held turned, and photo mode's free camera
# taking the stick as pushed (its own [photo] invert_y alone)
ico_settings_test(settings_invert_test test/settings_invert_test.c)
# settings_light_test: Controls > Light bar ([input] light_bar): shown only
# while a pad with an RGB light is connected (the ICO_PAD_FAKE pads: a light,
# none, Steam's virtual pad reporting PS5 without one, no pad, no query), from
# the title and the pause menu on a phone and a computer; its place after
# Vibration, On by default, its note, Right to Off, the save writing that key
# alone and read back; the fullest Controls page (twenty-one rows) fits
ico_settings_test(settings_light_test test/settings_light_test.c)
# settings_stages_test: Controls > Trigger stages ([input] trigger_stages,
# port/input/trigger_stages.h): the row (shown only with a pad whose triggers
# are analog, through pad_caps.h's test fake; after Button pictures, Off, its
# note, the save writing the key alone, a hidden row keeping its value), the
# fullest Controls page fitting in all eleven languages, Remap controls' names
# for the half and full pulls and the extra buttons with their capture, and
# the full-pull pictures' rule (settings_pads.c: a button whose first
# controller source is a full pull, Trigger stages On, a pad pressed last;
# any style; one log line a change)
ico_settings_test(settings_stages_test test/settings_stages_test.c)
# settings_ra_test: Options > RetroAchievements (settings_ra.c) over a fake
# ra_host: Main's row, each state's rows, the character grid and the
# keyboard's side, the password (dots only, never logged, handed over
# exactly, wiped after the sign-in call and whenever the page closes), Sign
# out's second press, every language's labels and lines; the pause menu's
# Achievements row, the Achievements shortcut and the shortcuts' blocked test
# (settings_pause_rows.c)
ico_settings_test(settings_ra_test test/settings_ra_test.c)
# settings_step_test: holding Left or Right on the Picture colour rows and
# L1/R1 by 10 (settings_step.c); Mirror mode's stick on the menus (the
# game's lt_analog2Pad through port/input's ico_pad_menu_stick_x)
ico_settings_test(settings_step_test test/settings_step_test.c)
# settings_free_move_test: Developer > Free movement's note (issue 277): in
# every language it names L3 and the Look at Yorda row, on the page with the
# row Off and On, two lines at each disc's lettering
ico_settings_test(settings_free_move_test test/settings_free_move_test.c)
# settings_settle_test: the display rows whose change makes the picture's
# targets again are in force once the presses stop, or the row, the page or
# the program is left (video_options.c ico_video_choose); no disc's numbers
# in it, so the European run alone
ico_settings_test(settings_settle_test test/settings_settle_test.c PAL_ONLY)
# settings_speed_test: Gameplay > Game speed (game_speed.h), what the Fast
# forward shortcut turns on once the row is left, and Remap controls'
# Shortcuts rows (settings_remap.c; those on every disc)
ico_settings_test(settings_speed_test test/settings_speed_test.c)
# settings_backup_test: Extras > Back up your data and Restore from a backup
# (settings_backup.c) over a fake host: the rows, the confirmations, the
# backup read and the end popups
ico_settings_test(settings_backup_test test/settings_backup_test.c)
# settings_desktop_test: Extras > Add to the applications menu
# (settings_desktop.c) over a fake handler: the row, its press and popups
ico_settings_test(settings_desktop_test test/settings_desktop_test.c)
# settings_dumps_test: the bug-report dumps folder by its full path
# (settings_dumps.c): the row's note, its popup and the notice after F12, a
# path of 120 characters inside its box in every language, ChromeOS's sentence
# only when the host says the folder is hidden
ico_settings_test(settings_dumps_test test/settings_dumps_test.c)
# settings_discs_test: the rows each disc's Options has, from the title and
# the pause menu (docs/port/GAME_FEATURES.md, Options on each disc): the
# European run and the six others (the three above and the 2001 discs below)
ico_settings_test(settings_discs_test test/settings_discs_test.c)
# settings_difficulty_test: the New Game screen's Difficulty row and the
# Customize pages (settings_difficulty.c): each preset's draft, an edit turning
# the mode Custom and back, the greyed Knock-downs count, the confirm handing
# the draft to the journey, a cleared save's draft; every disc's run
ico_settings_test(settings_difficulty_test test/settings_difficulty_test.c)
# subtitles_ru_test: the Russian (bob-ttz) community translation: its
# subtitle table, the words jimaku.c's hook gets (subtitle_text.c) and their
# layout in the band, the Language row's entry and [game] text_language, the
# menu words over the English sheet (the other six discs' runs: the row's
# disc language and three translations, the key in force whatever the
# game's language word)
ico_settings_test(subtitles_ru_test test/subtitles_ru_test.c)
# subtitles_ru_cobra838_test: the same for the Russian (cobra838) translation,
# the Language row's seventh entry
ico_settings_test(subtitles_ru_cobra838_test test/subtitles_ru_cobra838_test.c)
# subtitles_pt_br_test: the same for the Brazilian Portuguese translation (Igor
# Chagas, ichagas7), the Language row's eighth entry
ico_settings_test(subtitles_pt_br_test test/subtitles_pt_br_test.c)
if(ICO_RUN_TESTS)
    # the three 2001 discs (the North American disc, the August 2001 preview,
    # the June 2001 demo): the game variants on Gameplay's pages on each
    # (settings_extra_test main; the other runs' checks are the Japanese
    # program's)
    foreach(_slug ntsc aug6 jun26)
        add_test(NAME settings_extra_${_slug}
                 COMMAND settings_extra_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
        add_test(NAME settings_discs_${_slug}
                 COMMAND settings_discs_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
        add_test(NAME settings_difficulty_${_slug}
                 COMMAND settings_difficulty_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
        # settings_test's and settings_extras_test's other-disc runs (the
        # disc's own confirm face, its title and pause rows, its Extras)
        add_test(NAME settings_${_slug} COMMAND settings_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
        add_test(NAME settings_extras_${_slug}
                 COMMAND settings_extras_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
        add_test(NAME settings_states_${_slug}
                 COMMAND settings_states_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
        add_test(NAME settings_state_key_${_slug}
                 COMMAND settings_state_key_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
        # Remap controls' Shortcuts rows on the disc
        add_test(NAME settings_speed_${_slug}
                 COMMAND settings_speed_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
        # the marks on the disc's pages
        add_test(NAME settings_marks_${_slug}
                 COMMAND settings_marks_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
        # the three translations on the disc (its Language row, the key, the
        # subtitles' words)
        add_test(NAME subtitles_ru_${_slug}
                 COMMAND subtitles_ru_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
        add_test(NAME subtitles_ru_cobra838_${_slug}
                 COMMAND subtitles_ru_cobra838_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
        add_test(NAME subtitles_pt_br_${_slug}
                 COMMAND subtitles_pt_br_test "${CMAKE_CURRENT_BINARY_DIR}" ${_slug})
    endforeach()
    # the settings executables write the same settings_test.toml in
    # this directory: never in parallel
    set_tests_properties(settings settings_extras settings_extra settings_jpn settings_extras_jpn
                         settings_extra_jpn settings_kor settings_extras_kor settings_extra_kor
                         settings_cn settings_extras_cn settings_extra_cn settings_extra_ntsc
                         settings_extra_aug6 settings_extra_jun26 settings_discs settings_discs_jpn
                         settings_discs_kor settings_discs_cn settings_discs_ntsc settings_discs_aug6
                         settings_discs_jun26 settings_ntsc settings_aug6 settings_jun26
                         settings_extras_ntsc settings_extras_aug6 settings_extras_jun26
                         settings_states settings_states_jpn settings_states_kor settings_states_cn
                         settings_states_ntsc settings_states_aug6 settings_states_jun26
                         settings_state_key settings_state_key_jpn settings_state_key_kor
                         settings_state_key_cn settings_state_key_ntsc settings_state_key_aug6
                         settings_state_key_jun26
                         settings_adapter settings_adapter_jpn settings_adapter_kor settings_adapter_cn
                         settings_step settings_step_jpn settings_step_kor settings_step_cn
                         settings_backup settings_backup_jpn settings_backup_kor settings_backup_cn
                         settings_desktop settings_desktop_jpn settings_desktop_kor settings_desktop_cn
                         settings_dumps settings_dumps_jpn settings_dumps_kor settings_dumps_cn
                         settings_kb2 settings_kb2_jpn settings_kb2_kor settings_kb2_cn
                         settings_invert settings_invert_jpn settings_invert_kor settings_invert_cn
                         settings_free_move settings_free_move_jpn settings_free_move_kor settings_free_move_cn
                         settings_light settings_light_jpn settings_light_kor settings_light_cn
                         settings_stages settings_stages_jpn settings_stages_kor settings_stages_cn
                         settings_ra settings_ra_jpn settings_ra_kor settings_ra_cn
                         subtitles_ru subtitles_ru_jpn subtitles_ru_kor subtitles_ru_cn
                         subtitles_ru_cobra838 subtitles_ru_cobra838_jpn subtitles_ru_cobra838_kor
                         subtitles_ru_cobra838_cn subtitles_pt_br subtitles_pt_br_jpn
                         subtitles_pt_br_kor subtitles_pt_br_cn subtitles_ru_ntsc
                         subtitles_ru_aug6 subtitles_ru_jun26 subtitles_ru_cobra838_ntsc
                         subtitles_ru_cobra838_aug6 subtitles_ru_cobra838_jun26
                         subtitles_pt_br_ntsc subtitles_pt_br_aug6 subtitles_pt_br_jun26
                         settings_difficulty settings_difficulty_jpn settings_difficulty_kor
                         settings_difficulty_cn settings_difficulty_ntsc settings_difficulty_aug6
                         settings_difficulty_jun26 settings_pads settings_settle
                         settings_speed settings_speed_jpn settings_speed_kor settings_speed_cn
                         settings_speed_ntsc settings_speed_aug6 settings_speed_jun26
                         settings_marks settings_marks_jpn settings_marks_kor settings_marks_cn
                         settings_marks_ntsc settings_marks_aug6 settings_marks_jun26
                         PROPERTIES RESOURCE_LOCK settings_toml)
endif()

# --- gallery_test (CPU) --------------------------------------------------------
# The music gallery's list (gallery.c) built from the
# PAL base ELF's tables as the game loads them (port/data/tables.c, as
# tables_test does): keys, group order and headings, duplicates, the asset
# names, the glyphs; with the disc image, the streams on the disc and every
# listed bank in a pack. Exit 77 without the ELF.
set(_gal_data "${CMAKE_SOURCE_DIR}/port/data")
add_executable(gallery_test test/gallery_test.c gallery.c font.c ${_ui_string_srcs}
    ${_ui_font_srcs} "${_gal_data}/tables.c" ${ICO_TABLE_SOURCES})
ico_include_dirs(sugipon _ico_gal_incs)
target_include_directories(gallery_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" ${_ico_gal_incs}
                           "${_gal_data}" "${CMAKE_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/port/audio"
                           "${CMAKE_SOURCE_DIR}/port/third_party/stb")
# CPU only: the window build's ICO_RD would pull rd.h into font.c
set(_gal_defs ${ICO_GAME_DEFINITIONS})
list(REMOVE_ITEM _gal_defs ICO_RD=1)
target_compile_definitions(gallery_test PRIVATE ${_gal_defs} ICO_HOST=1)
set_source_files_properties(${ICO_TABLE_EE_SYMBOLS} TARGET_DIRECTORY gallery_test
                            PROPERTIES COMPILE_DEFINITIONS ICO_EE_SYMBOLS_STUBS=1)
target_compile_options(gallery_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(gallery_test PRIVATE ico_port_data ico_region)
if(NOT WIN32)
    target_link_libraries(gallery_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME gallery COMMAND gallery_test "${ICO_BASE_ELF}" "${ICO_DISC_IMAGE}")
    set_tests_properties(gallery PROPERTIES SKIP_RETURN_CODE 77)
    # every disc's stream paths equal row for row (the names are keyed by the
    # row), then the list from the Japanese and the Korean disc's tables and
    # image
    add_test(NAME gallery_jpn COMMAND gallery_test --region jpn "${ICO_BASE_ELF}"
                                      "${ICO_BASE_ELF_JPN}" "${ICO_DISC_IMAGE_JPN}")
    add_test(NAME gallery_kor COMMAND gallery_test --region kor "${ICO_BASE_ELF}"
                                      "${ICO_BASE_ELF_KOR}" "${ICO_DISC_IMAGE_KOR}")
    add_test(NAME gallery_cn COMMAND gallery_test --region cn "${ICO_BASE_ELF}"
                                      "${ICO_BASE_ELF_CN}" "${ICO_DISC_IMAGE_CN}")
    set_tests_properties(gallery_jpn gallery_kor gallery_cn PROPERTIES SKIP_RETURN_CODE 77)
    # the gallery in the headless game: needs the disc image and the
    # headless program
    if(TARGET ico_pc AND ICO_HEADLESS AND Python3_EXECUTABLE)
        # every stream, three effects of every bank and one entry of each
        # group through the gallery in one headless run (gallery_sweep.py,
        # with headless_common.py): each stream once to its end with
        # its total, R1 and L1, each group under its name and sounding, the
        # title restored; the table in gallery_sweep/table.md
        add_test(NAME gallery_sweep
                 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test/gallery_sweep.py"
                         "$<TARGET_FILE:ico_pc>" "${ICO_DISC_IMAGE}"
                         "${CMAKE_CURRENT_BINARY_DIR}/gallery_sweep"
                         --report "${CMAKE_CURRENT_BINARY_DIR}/gallery_sweep/table.md")
        set_tests_properties(gallery_sweep PROPERTIES SKIP_RETURN_CODE 77 RUN_SERIAL TRUE
                             TIMEOUT 3600)
        # Extras > Credits in the headless game (credits_headless.py): the
        # ending's staff scenes from the title and back, no save
        add_test(NAME credits_headless
                 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test/credits_headless.py"
                         "$<TARGET_FILE:ico_pc>" "${ICO_DISC_IMAGE}"
                         "${CMAKE_CURRENT_BINARY_DIR}/credits_headless")
        set_tests_properties(credits_headless PROPERTIES SKIP_RETURN_CODE 77 RUN_SERIAL TRUE
                             TIMEOUT 600)
    endif()
endif()

# model_viewer_test (port/game/test): the model viewer's table
# (port/game/model_viewer_table.c) against its motion-kind blocks and the
# game's table sizes, and its names and words in the six languages with a
# glyph for every character in the port font; its member rows (the early
# show title art) over a fake of each disc's logo pack directory: their
# ids, the rows offered, the per-disc id cache (model_viewer and
# model_viewer_rows_<slug>). CPU only.
add_executable(model_viewer_test "${CMAKE_SOURCE_DIR}/port/game/test/model_viewer_test.c"
    "${CMAKE_SOURCE_DIR}/port/game/model_viewer_table.c" font.c ${_ui_string_srcs}
    ${_ui_font_srcs})
target_include_directories(model_viewer_test PRIVATE "${CMAKE_SOURCE_DIR}/port/game"
                           "${CMAKE_SOURCE_DIR}/port/third_party/stb"
                           $<TARGET_PROPERTY:ico_port_data,INTERFACE_INCLUDE_DIRECTORIES>)
# port/ui's "strings.h" by -iquote, so <strings.h> stays the C library's
target_compile_options(model_viewer_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS}
                       -iquote "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(model_viewer_test PRIVATE ico_region)
if(NOT WIN32)
    target_link_libraries(model_viewer_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME model_viewer COMMAND model_viewer_test)
    foreach(_slug jpn kor cn ntsc aug6 jun26)
        add_test(NAME model_viewer_rows_${_slug} COMMAND model_viewer_test ${_slug})
    endforeach()
    # the table's Japanese model column against the PAL ELF's and each other
    # disc's modelData (tools/gen_mv_region.py --check; the Korean disc reads
    # the Japanese column; tools/gen_data_c.py reads the ELFs, so pyelftools:
    # the repository's .venv when there is one)
    set(_mv_py "${Python3_EXECUTABLE}")
    if(EXISTS "${CMAKE_SOURCE_DIR}/.venv/bin/python")
        set(_mv_py "${CMAKE_SOURCE_DIR}/.venv/bin/python")
    endif()
    if(_mv_py)
        foreach(_slug jpn kor cn)
            string(TOUPPER "${_slug}" _up)
            add_test(NAME model_viewer_${_slug}
                     COMMAND "${_mv_py}" "${CMAKE_SOURCE_DIR}/tools/gen_mv_region.py" --check
                             --region ${_slug} --pal-elf "${ICO_BASE_ELF}"
                             --elf "${ICO_BASE_ELF_${_up}}"
                     WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
            set_tests_properties(model_viewer_${_slug} PROPERTIES SKIP_RETURN_CODE 77)
        endforeach()
    endif()
endif()

# model_viewer_cam (port/game/test): the viewer's camera step
# (port/game/model_viewer_cam.c): L2/R2 zoom, the left stick's vertical move,
# the clamps and the dead zone. CPU only.
add_executable(model_viewer_cam_test "${CMAKE_SOURCE_DIR}/port/game/test/model_viewer_cam_test.c"
    "${CMAKE_SOURCE_DIR}/port/game/model_viewer_cam.c")
target_include_directories(model_viewer_cam_test PRIVATE "${CMAKE_SOURCE_DIR}/port/game")
target_compile_options(model_viewer_cam_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(NOT WIN32)
    target_link_libraries(model_viewer_cam_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME model_viewer_cam COMMAND model_viewer_cam_test)
endif()

# motion_name (port/game/test): the viewer's motion names, EUC-JP signs in
# the game's table, as ASCII (port/game/motion_name.c). CPU only.
add_executable(motion_name_test "${CMAKE_SOURCE_DIR}/port/game/test/motion_name_test.c"
    "${CMAKE_SOURCE_DIR}/port/game/motion_name.c")
target_include_directories(motion_name_test PRIVATE "${CMAKE_SOURCE_DIR}/port/game")
target_compile_options(motion_name_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME motion_name COMMAND motion_name_test)
endif()

# strings_complete: every language's table defines every UiStrId with the
# English entry's printf conversions (ui_str_in would fall back to English
# without a word), the serial notes with each disc's serial (ui_str_serial),
# the sheet language, the port text's language from [ui] language and the
# disc (ui_lang.c, its two inputs stubbed), the Japanese line-break rules.
# CPU only, no game data.
add_executable(strings_complete_test test/strings_complete_test.c ui_lang.c ${_ui_string_srcs})
# port/ui's "strings.h" and port/game's "options.h" by -iquote, so
# <strings.h> stays the C library's
target_compile_options(strings_complete_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS}
                       "SHELL:-iquote ${CMAKE_CURRENT_SOURCE_DIR}"
                       "SHELL:-iquote ${CMAKE_SOURCE_DIR}/port/game")
target_link_libraries(strings_complete_test PRIVATE ico_region)
if(ICO_RUN_TESTS)
    add_test(NAME strings_complete COMMAND strings_complete_test)
endif()

# start_lettering: the start-up screen's lines in the white menu lettering
# (start_lettering.c, menu_font.c's UI_RIM_WHITE): the style's texels
# against font_sheet_ps's CPU reference (white, the menus' faint band
# geometry), and every language's first-start lines fitted into the
# layout's boxes (port/platform/start_screen.c) at 16:9, 20:9 and 4:3 with
# the menu text measurer, never below UI_START_MIN_SCALE. CPU only.
add_executable(start_lettering_test test/start_lettering_test.c start_lettering.c menu_font.c
               font.c ${_ui_string_srcs} ${_ui_font_srcs}
               "${CMAKE_SOURCE_DIR}/port/platform/start_screen.c")
target_include_directories(start_lettering_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                           "${CMAKE_SOURCE_DIR}/port/third_party/stb"
                           "${CMAKE_SOURCE_DIR}/port/platform" ${_ico_ui_game_incs})
target_compile_definitions(start_lettering_test PRIVATE ICO_HOST=1)
target_compile_options(start_lettering_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_PORT_WARNINGS})
set_source_files_properties(test/start_lettering_test.c PROPERTIES COMPILE_OPTIONS
                            "-Wno-strict-prototypes")
target_link_libraries(start_lettering_test PRIVATE ico_region ico_sheet_ref)
if(UNIX)
    target_link_libraries(start_lettering_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME start_lettering COMMAND start_lettering_test)
endif()

# model_viewer_effects (port/game/test, issue 104): a motion's effects with
# no stage animation loaded. frameDependSequence.c and stageMultiBgaManager.c
# compiled in, every call they make a stub, stage_MakePlayBgAnimation
# returning no node: the guard of the stage animation entries (no write, the
# slot kept, its log line once), and every motion of every Extras > Models
# model stepped through ExecFrameDependSequence in the game (each stage
# animation skipped) and in the viewer (no stage animation or particle, the
# sounds and vibration the game's). model_viewer_effects runs on synthetic
# motion tables; model_viewer_effects_elf on the PAL base ELF's (the table
# loader, port/data/tables.c), where BOY SWIM must reach the guard, and exits
# 77 without the ELF. CPU only. Issue 136: model_viewer_motion.c too, the
# viewer's list rule (a node-blend motion needs its partners loaded), checked
# in the ELF run.
set(_mve_data "${CMAKE_SOURCE_DIR}/port/data")
add_executable(model_viewer_effects_test
    "${CMAKE_SOURCE_DIR}/port/game/test/model_viewer_effects_test.c"
    "${CMAKE_SOURCE_DIR}/port/game/model_viewer_table.c"
    "${CMAKE_SOURCE_DIR}/port/game/model_viewer_motion.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/frameDependSequence.c"
    "${CMAKE_SOURCE_DIR}/ico2/sugipon/src/stageMultiBgaManager.c"
    "${_mve_data}/tables.c" ${ICO_TABLE_SOURCES})
ico_include_dirs(sugipon _ico_mve_incs)
target_include_directories(model_viewer_effects_test PRIVATE ${_ico_mve_incs}
                           "${CMAKE_SOURCE_DIR}/port/game" "${_mve_data}" "${CMAKE_SOURCE_DIR}")
# CPU only, as gallery_test: no ICO_RD
set(_mve_defs ${ICO_GAME_DEFINITIONS})
list(REMOVE_ITEM _mve_defs ICO_RD=1)
target_compile_definitions(model_viewer_effects_test PRIVATE ${_mve_defs} ICO_HOST=1)
set_source_files_properties(${ICO_TABLE_EE_SYMBOLS} TARGET_DIRECTORY
                            model_viewer_effects_test PROPERTIES COMPILE_DEFINITIONS
                            ICO_EE_SYMBOLS_STUBS=1)
# port/ui's "strings.h" (model_viewer_table.c) by -iquote, so <strings.h>
# stays the C library's
target_compile_options(model_viewer_effects_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_GAME_LAYOUT_OPTIONS} ${ICO_GAME_WARNINGS}
                       -iquote "${CMAKE_CURRENT_SOURCE_DIR}")
# ico_math: newlib's rand (crt_random_unit)
target_link_libraries(model_viewer_effects_test PRIVATE ico_math ico_port_data)
if(NOT WIN32)
    target_link_libraries(model_viewer_effects_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME model_viewer_effects
             COMMAND model_viewer_effects_test "${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME model_viewer_effects_elf
             COMMAND model_viewer_effects_test "${CMAKE_CURRENT_BINARY_DIR}" "${ICO_BASE_ELF}")
    set_tests_properties(model_viewer_effects_elf PROPERTIES SKIP_RETURN_CODE 77)
endif()

# ui_mouse_test: the mouse pointer's arithmetic in the menus
# (ui_mouse_geom.c): the pointer into the layouts' grid (4:3 and a
# pillarboxed 1920 x 1080), the rows' boxes and the hit test. CPU only.
add_executable(ui_mouse_test test/ui_mouse_test.c ui_mouse_geom.c)
target_include_directories(ui_mouse_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(ui_mouse_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME ui_mouse COMMAND ui_mouse_test)
endif()

# pad_glyphs_test: the button pictures' core (pad_glyphs.c over the
# embedded files, font.c's rasteriser): every set's shipped pieces valid and
# the rest missing, the added sets' atlases (a cell per shipped piece, each
# place's file by its colour), the reader's paths, shared rules and line
# caps on synthetic files, broken files given through the test entry are refused and make
# their set incomplete (it can then not be the style in force), the absolute
# and relative path forms draw alike, and the rasters at 24 and 96 rows: the
# fill inside a letter, the stroke just outside it, the corners clear, the
# evenodd holes of the Xbox A and B without fill, the 40 x 24 and 24 x 32
# sizes; the first three sets' texels as before gradients and more paths
# were read (hashes); the two full-pull pictures (a letter and a radial-gradient
# burst), the reader's new forms and their refusals, and the per-piece
# source override. CPU only (no ICO_RD: no texture is made).
add_executable(pad_glyphs_test test/pad_glyphs_test.c pad_glyphs.c font.c ${_ui_pad_glyph_data}
    ${_ui_font_srcs})
target_include_directories(pad_glyphs_test PRIVATE "${CMAKE_SOURCE_DIR}/port/third_party/stb")
# port/ui by -iquote, so <strings.h> stays the C library's
target_compile_options(pad_glyphs_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS}
                       -iquote "${CMAKE_CURRENT_SOURCE_DIR}")
if(NOT WIN32)
    target_link_libraries(pad_glyphs_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME pad_glyphs COMMAND pad_glyphs_test)
endif()

# touch_disc_cache_test: the touch buttons' kept pictures as a file's bytes
# (touch_disc_cache.c over port/render's XXH3-64): the round trip, the
# file's size and every refusal (another disc's, version's, texture pack
# state's or layout's; damage). CPU only, no disc, no device.
add_executable(touch_disc_cache_test test/touch_disc_cache_test.c touch_disc_cache.c
    "${CMAKE_SOURCE_DIR}/port/render/xxh3.c")
target_include_directories(touch_disc_cache_test PRIVATE "${CMAKE_SOURCE_DIR}/port/render")
target_compile_options(touch_disc_cache_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS}
                       -iquote "${CMAKE_CURRENT_SOURCE_DIR}")
if(ICO_RUN_TESTS)
    add_test(NAME touch_disc_cache COMMAND touch_disc_cache_test)
endif()

if(NOT TARGET ico_render)
    message(STATUS "ico: ui_test not built (needs port/render)")
    return()
endif()

# font.c and the embedded font alone, with ICO_RD: rd_present_test's overlay
# check (port/render/CMakeLists.txt) draws a glyph through its
# overlay mode; rd_replay_tool's overlay test draws text through it;
# rd_sheet_bake_test rasterises its strips with it; start_screen_present_test
# draws the start-up screen's word and lines; rd_mesh_test's letters_disc
# case rasterises the title letters with it; font_edge_test (below) draws
# both
add_library(ico_ui_font_rd OBJECT font.c ${_ui_font_srcs})
target_include_directories(ico_ui_font_rd PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
                           PRIVATE "${CMAKE_SOURCE_DIR}/port/third_party/stb")
target_compile_definitions(ico_ui_font_rd PRIVATE ICO_HOST=1 ICO_RD=1)
target_compile_options(ico_ui_font_rd PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(ico_ui_font_rd PUBLIC ico_render)
foreach(_t rd_present_test rd_replay_tool rd_sheet_bake_test start_screen_present_test rd_mesh_test)
    if(TARGET ${_t})
        target_sources(${_t} PRIVATE $<TARGET_OBJECTS:ico_ui_font_rd>)
        target_include_directories(${_t} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
endforeach()

# start_letters_test: the start-up screen's title letters
# (port/platform/start_letters.h) on inputs it builds: a model and a
# placement file parsed, the CPU drawing through this font's rasteriser
# (ui__raster_polys; size, centring, alpha, texture), the cache file's rules.
# With a disc image (start_letters_disc_<disc>, 77 without it): the whole read,
# the title's pack from the boot ELF's stage table (port/data/tables.c, as
# tables_test loads it), a picture or a failure that names its step; the
# European disc must give the picture.  CPU only (no ICO_RD in font.c).
set(_sl_dir "${CMAKE_SOURCE_DIR}/port/platform")
add_executable(start_letters_test "${_sl_dir}/test/start_letters_test.c"
    "${_sl_dir}/start_letters_parse.c" "${_sl_dir}/start_letters_draw.c"
    "${_sl_dir}/start_letters_disc.c" "${_sl_dir}/start_letters_pack.c" font.c ${_ui_font_srcs}
    "${CMAKE_SOURCE_DIR}/port/data/tables.c" ${ICO_TABLE_SOURCES})
ico_include_dirs(sugipon _ico_sl_incs)
target_include_directories(start_letters_test PRIVATE ${_ico_sl_incs} "${_sl_dir}"
                           "${CMAKE_SOURCE_DIR}/port/data" "${CMAKE_SOURCE_DIR}"
                           "${CMAKE_SOURCE_DIR}/port/third_party/stb")
# port/ui by -iquote, so <strings.h> stays the C library's
target_compile_options(start_letters_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS} -iquote "${CMAKE_CURRENT_SOURCE_DIR}")
set(_sl_defs ${ICO_GAME_DEFINITIONS})
list(REMOVE_ITEM _sl_defs ICO_RD=1)
target_compile_definitions(start_letters_test PRIVATE ${_sl_defs} ICO_HOST=1)
set_source_files_properties(${ICO_TABLE_EE_SYMBOLS} TARGET_DIRECTORY start_letters_test
                            PROPERTIES COMPILE_DEFINITIONS ICO_EE_SYMBOLS_STUBS=1)
target_link_libraries(start_letters_test PRIVATE ico_render ico_texpack_walk ico_start_screen
                      ico_port_data ico_region)
if(NOT WIN32)
    target_link_libraries(start_letters_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME start_letters COMMAND start_letters_test)
    add_test(NAME start_letters_disc_pal COMMAND start_letters_test --disc "${ICO_DISC_IMAGE}" pal
                                                 --require)
    set(_sl_tests start_letters_disc_pal)
    foreach(_slug jpn kor ntsc aug6 jun26 cn)
        string(TOUPPER "${_slug}" _up)
        add_test(NAME start_letters_disc_${_slug}
                 COMMAND start_letters_test --disc "${ICO_DISC_IMAGE_${_up}}" ${_slug})
        list(APPEND _sl_tests start_letters_disc_${_slug})
    endforeach()
    set_tests_properties(${_sl_tests} PROPERTIES SKIP_RETURN_CODE 77)
endif()

# --- Tests ----------------------------------------------------------------------
# ui_test: the atlas and glyph metrics, UTF-8, measuring, the string tables,
# the layout extension through the real layout_texture.c (with GifPacket.c,
# DisplayList.c, DmaPacket.c as the window build has them, the rest of the
# game stubbed) on the recording, then on a Vulkan device (77 without one)
# "ICO" and an accented word drawn through rd: coverage inside the expected
# bounds and the blend of a known colour on a known background.
ico_ui_library(ico_ui_rd ON)
ico_include_dirs(seki _ico_ui_seki_incs)
add_executable(ui_test test/ui_test.c $<TARGET_OBJECTS:ico_ui_rd>
    "${CMAKE_SOURCE_DIR}/ico2/common/src/layout_texture.c"
    "${CMAKE_SOURCE_DIR}/ico2/seki/src/GifPacket.c"
    "${CMAKE_SOURCE_DIR}/ico2/seki/src/DisplayList.c"
    "${CMAKE_SOURCE_DIR}/ico2/seki/src/DmaPacket.c")
target_include_directories(ui_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" ${_ico_ui_game_incs}
                           ${_ico_ui_seki_incs} "${CMAKE_SOURCE_DIR}/port/shaders"
                           "${CMAKE_SOURCE_DIR}/port/math" "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_definitions(ui_test PRIVATE ICO_HOST=1 ICO_RD=1)
target_compile_options(ui_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
# the menus' sheet strips checked against
# font_sheet_ps's CPU reference (port/render/test/sheet_ref.h)
target_link_libraries(ui_test PRIVATE ico_render ico_math ico_sheet_ref ico_region)

# settings_render: settings_photo_test.c with SETTINGS_RENDER, the Settings
# screens through the real layout code and rd on a Vulkan device, each
# screen's SCENE written as settings_<screen>.png beside it (exit 77 without a
# device)
ico_ui_library(ico_ui_settings_rd ON)
ico_ui_settings(ico_ui_settings_rd)
# the touch overlay's drawing: its button pictures with a set of another
# controller's in force (settings_photo_test.c testTouchArt)
target_sources(ico_ui_settings_rd PRIVATE touch_ui.c touch_disc_cache.c ui_prims.c)
add_executable(settings_render test/settings_photo_test.c test/settings_fixture.c
    $<TARGET_OBJECTS:ico_ui_settings_rd>
    "${CMAKE_SOURCE_DIR}/ico2/common/src/layout_texture.c"
    "${CMAKE_SOURCE_DIR}/ico2/seki/src/GifPacket.c"
    "${CMAKE_SOURCE_DIR}/ico2/seki/src/DisplayList.c"
    "${CMAKE_SOURCE_DIR}/ico2/seki/src/DmaPacket.c"
    "${CMAKE_SOURCE_DIR}/port/game/gamestate.c"
    "${CMAKE_SOURCE_DIR}/port/platform/host_config.c")
target_include_directories(settings_render PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" ${_ico_ui_game_incs}
                           ${_ico_ui_seki_incs} "${CMAKE_SOURCE_DIR}/port/shaders"
                           "${CMAKE_SOURCE_DIR}/port/math" "${CMAKE_SOURCE_DIR}/port/rhi"
                           "${CMAKE_SOURCE_DIR}/port/platform" "${CMAKE_SOURCE_DIR}/port/include")
target_compile_definitions(settings_render PRIVATE ICO_HOST=1 ICO_RD=1 SETTINGS_RENDER=1)
target_compile_options(settings_render PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(settings_render PRIVATE ico_render ico_math ${_ui_settings_deps}
                      ico_platform ico_region)
# menu_text_test: the menu text table (against the disc's
# texProperty when the image is there), the strings, the hook through the real
# layout_texture.c (the table's rows a text strip, the others their texture
# sprite) on the recording, the page cache's shelf reclaim under a string
# that changes every frame (issue 136), then a port row into SCENE on a Vulkan
# device (exit 77 without one)
add_executable(menu_text_test test/menu_text_test.c $<TARGET_OBJECTS:ico_ui_rd>
    "${CMAKE_SOURCE_DIR}/ico2/common/src/layout_texture.c"
    "${CMAKE_SOURCE_DIR}/ico2/seki/src/GifPacket.c"
    "${CMAKE_SOURCE_DIR}/ico2/seki/src/DisplayList.c"
    "${CMAKE_SOURCE_DIR}/ico2/seki/src/DmaPacket.c")
target_include_directories(menu_text_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                           "${CMAKE_CURRENT_SOURCE_DIR}/test" ${_ico_ui_game_incs}
                           ${_ico_ui_seki_incs} "${CMAKE_SOURCE_DIR}/port/shaders"
                           "${CMAKE_SOURCE_DIR}/port/math" "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_definitions(menu_text_test PRIVATE ICO_HOST=1 ICO_RD=1)
target_compile_options(menu_text_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(menu_text_test PRIVATE ico_render ico_math ico_sheet_ref ico_region)
# font_coverage_test: every character of the
# text the port draws (the languages' tables, the community translations'
# subtitles, the port's roll lines and the corpus, test/font_corpus) has a glyph in one of the embedded subsets
# (Arimo, Noto Sans JP), a Japanese character the second's own; with the
# base ELF, the sound names too. CPU only. The strings and
# the font are compiled again here (font.c from ico_ui_font_rd) so the test
# needs nothing of the game but the ELF's table loader.
ico_include_dirs(common _ico_cov_incs)
ico_include_dirs(sugipon _ico_cov_data_incs)
add_executable(font_coverage_test test/font_coverage_test.c $<TARGET_OBJECTS:ico_ui_font_rd>
    ${_ui_string_srcs} "${CMAKE_SOURCE_DIR}/port/game/subtitles_ru_bobttz.c"
    "${CMAKE_SOURCE_DIR}/port/game/subtitles_ru_cobra838.c"
    "${CMAKE_SOURCE_DIR}/port/game/subtitles_pt_br.c"
    "${CMAKE_SOURCE_DIR}/port/game/credits.c" "${CMAKE_SOURCE_DIR}/port/platform/host_config.c")
target_include_directories(font_coverage_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                           "${CMAKE_CURRENT_SOURCE_DIR}/test" ${_ico_cov_incs} "${CMAKE_SOURCE_DIR}/port/include"
                           "${CMAKE_SOURCE_DIR}/port/game" "${CMAKE_SOURCE_DIR}/port/platform")
set_source_files_properties(test/font_coverage_test.c PROPERTIES COMPILE_OPTIONS
                            "-Wno-strict-prototypes")
target_compile_definitions(font_coverage_test PRIVATE ICO_HOST=1)
target_compile_options(font_coverage_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_GAME_WARNINGS})
target_link_libraries(font_coverage_test PRIVATE ico_render ico_config ico_platform ico_region)
set(_ico_cov_elf "")
if(DEFINED ICO_BASE_ELF AND EXISTS "${ICO_BASE_ELF}")
    set(_ico_cov_elf "${ICO_BASE_ELF}")
    target_sources(font_coverage_test PRIVATE
        "${CMAKE_SOURCE_DIR}/port/data/tables.c" ${ICO_TABLE_SOURCES})
    set_source_files_properties(${ICO_TABLE_EE_SYMBOLS} PROPERTIES
                                COMPILE_DEFINITIONS ICO_EE_SYMBOLS_STUBS=1)
    target_include_directories(font_coverage_test PRIVATE ${_ico_cov_data_incs}
                               "${CMAKE_SOURCE_DIR}/port/data" "${CMAKE_SOURCE_DIR}")
    target_compile_definitions(font_coverage_test PRIVATE FONT_COVERAGE_ELF=1
                               ${ICO_GAME_DEFINITIONS})
    target_link_libraries(font_coverage_test PRIVATE ico_port_data)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME font_coverage
             COMMAND font_coverage_test "${CMAKE_CURRENT_SOURCE_DIR}/test/font_corpus"
                     ${_ico_cov_elf})
    set_tests_properties(font_coverage PROPERTIES SKIP_RETURN_CODE 77)
endif()
# menu_look: the menus' Arimo text against the game's
# menu sheets: the sheets read from the disc (test/menu_sheets.c, a TIM2
# reader), the item strips (menu_font.c
# ui__menu_strip_raster) through the shader's CPU reference (ico_sheet_ref),
# compared per item in the five languages, with the survey that pinned the
# sheet constants.  Needs the base ELF to configure, and the disc image to
# run (exit 77 without it, so a worktree skips it); writes its pictures to
# <build>/menu_look/<lang>/.  ICO_MENU_LOOK_FIT=1 runs the constants' search;
# ICO_MENU_LOOK_REF46=1 measures the title's publisher plate and
# ICO_MENU_LOOK_OUTLINE=1 draws candidate outline looks beside it (ico_miniz:
# their pictures compressed).
if(_ico_cov_elf AND TARGET ico_sheet_ref)
    add_executable(menu_look_test test/menu_look_test.c test/menu_sheets.c menu_font.c menu_text.c
        menu_text_discs.c
        ${_ui_string_srcs} $<TARGET_OBJECTS:ico_ui_font_rd>
        "${CMAKE_SOURCE_DIR}/port/data/tables.c" ${ICO_TABLE_SOURCES})
    # ee_symbols.c's ICO_EE_SYMBOLS_STUBS and menu_font.c/menu_text.c's
    # -Wno-strict-prototypes are set above, in this directory
    set_source_files_properties(test/menu_look_test.c test/menu_sheets.c
                                PROPERTIES COMPILE_OPTIONS "-Wno-strict-prototypes")
    target_include_directories(menu_look_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                               "${CMAKE_CURRENT_SOURCE_DIR}/test" ${_ico_cov_incs}
                               ${_ico_cov_data_incs} "${CMAKE_SOURCE_DIR}/port/data"
                               "${CMAKE_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/port/include"
                               "${CMAKE_SOURCE_DIR}/port/platform" "${CMAKE_SOURCE_DIR}/port/render"
                               "${CMAKE_SOURCE_DIR}/port/rhi" "${CMAKE_SOURCE_DIR}/port/shaders"
                               "${CMAKE_SOURCE_DIR}/port/math")
    target_compile_definitions(menu_look_test PRIVATE ICO_HOST=1 ${ICO_GAME_DEFINITIONS})
    target_compile_options(menu_look_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                           ${ICO_GAME_WARNINGS})
    target_link_libraries(menu_look_test PRIVATE ico_render ico_sheet_ref ico_port_data ico_platform
                          ico_region ico_miniz)
    if(NOT WIN32)
        target_link_libraries(menu_look_test PRIVATE m)
    endif()
    if(ICO_RUN_TESTS)
        add_test(NAME menu_look COMMAND menu_look_test "${_ico_cov_elf}" "${ICO_DISC_IMAGE}"
                 "${CMAKE_CURRENT_BINARY_DIR}")
        set_tests_properties(menu_look PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()
# menu_region_test: the Japanese and Korean discs' menus as the port reads
# them, over the disc's boot ELF's tables (the loader's set of that disc):
# text, the layouts the region table names run their procedures, the title,
# pause and memory card rows and the glyph rows are where
# port/core/region_<slug>.c says, then as rows; rows (the USA disc and the
# 2001 discs; the text mode ends with the same check on the Japanese, Korean
# and Asian discs), the disc's own menu text table (menu_text_discs.c) against
# its rows, drawn only with a community translation in force; look, with the disc image: each glyph rectangle holds a
# picture, the sheets' light ink measured and held to menu_font.c's
# kSheetInk[the row's menu_sheet] (UI_SHEET_JA, UI_SHEET_KO), and the port's
# words' geometry held to the disc's. Exit 77 without the ELF (or, for look,
# the disc).
if((ICO_BASE_ELF_JPN OR ICO_BASE_ELF_KOR OR ICO_BASE_ELF_NTSC) AND TARGET ico_sheet_ref)
    add_executable(menu_region_test test/menu_region_test.c test/menu_sheets.c menu_font.c menu_text.c
        menu_text_discs.c
        ${_ui_string_srcs} $<TARGET_OBJECTS:ico_ui_font_rd>
        "${CMAKE_SOURCE_DIR}/port/data/tables.c" ${ICO_TABLE_SOURCES})
    set_source_files_properties(test/menu_region_test.c PROPERTIES COMPILE_OPTIONS
                                "-Wno-strict-prototypes")
    target_include_directories(menu_region_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                               "${CMAKE_CURRENT_SOURCE_DIR}/test" ${_ico_cov_incs}
                               ${_ico_cov_data_incs} "${CMAKE_SOURCE_DIR}/port/data"
                               "${CMAKE_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}/port/include"
                               "${CMAKE_SOURCE_DIR}/port/platform" "${CMAKE_SOURCE_DIR}/port/render"
                               "${CMAKE_SOURCE_DIR}/port/rhi" "${CMAKE_SOURCE_DIR}/port/shaders"
                               "${CMAKE_SOURCE_DIR}/port/math")
    target_compile_definitions(menu_region_test PRIVATE ICO_HOST=1 ${ICO_GAME_DEFINITIONS})
    target_compile_options(menu_region_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                           ${ICO_GAME_WARNINGS})
    target_link_libraries(menu_region_test PRIVATE ico_render ico_sheet_ref ico_port_data
                          ico_platform ico_region)
    if(NOT WIN32)
        target_link_libraries(menu_region_test PRIVATE m)
    endif()
    if(ICO_RUN_TESTS)
        add_test(NAME menu_text_jpn COMMAND menu_region_test text jpn "${ICO_BASE_ELF_JPN}")
        add_test(NAME menu_look_jpn COMMAND menu_region_test look jpn "${ICO_BASE_ELF_JPN}"
                 "${ICO_DISC_IMAGE_JPN}")
        add_test(NAME menu_text_kor COMMAND menu_region_test text kor "${ICO_BASE_ELF_KOR}")
        add_test(NAME menu_look_kor COMMAND menu_region_test look kor "${ICO_BASE_ELF_KOR}"
                 "${ICO_DISC_IMAGE_KOR}")
        add_test(NAME menu_text_cn COMMAND menu_region_test text cn "${ICO_BASE_ELF_CN}")
        add_test(NAME menu_look_cn COMMAND menu_region_test look cn "${ICO_BASE_ELF_CN}"
                 "${ICO_DISC_IMAGE_CN}")
        add_test(NAME menu_text_ntsc COMMAND menu_region_test rows ntsc "${ICO_BASE_ELF_NTSC}")
        add_test(NAME menu_text_aug6 COMMAND menu_region_test rows aug6 "${ICO_BASE_ELF_AUG6}")
        add_test(NAME menu_text_jun26 COMMAND menu_region_test rows jun26 "${ICO_BASE_ELF_JUN26}")
        set_tests_properties(menu_text_jpn menu_look_jpn menu_text_kor menu_look_kor menu_text_cn
                             menu_look_cn menu_text_ntsc menu_text_aug6 menu_text_jun26
                             PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()
# font_edge_test: an overlay line of text presented at Enhanced
# 1920 x 1080 and 3840 x 2160, each glyph edge at most one pixel between
# background and ink, and the mirror mode
add_executable(font_edge_test test/font_edge_test.c $<TARGET_OBJECTS:ico_ui_font_rd>)
target_include_directories(font_edge_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                           "${CMAKE_SOURCE_DIR}/port/rhi")
target_compile_definitions(font_edge_test PRIVATE ICO_HOST=1 ICO_RD=1)
target_compile_options(font_edge_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(font_edge_test PRIVATE ico_render)
ico_copy_sdl3_dll(font_edge_test ui_test start_letters_test)
if(ICO_RUN_TESTS)
    add_test(NAME ui COMMAND ui_test WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(ui PROPERTIES SKIP_RETURN_CODE 77)
    # the glyphs and the pad convention on the Japanese and Korean discs (CPU)
    add_test(NAME ui_jpn COMMAND ui_test jpn WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME ui_kor COMMAND ui_test kor WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME ui_cn COMMAND ui_test cn WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME settings_render COMMAND settings_render "${CMAKE_CURRENT_BINARY_DIR}"
             WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(settings_render PROPERTIES RESOURCE_LOCK settings_toml)
    set_tests_properties(settings_render PROPERTIES SKIP_RETURN_CODE 77)
    # the Japanese and Korean discs' title and main page (the fixture at their numbers)
    add_test(NAME settings_render_jpn COMMAND settings_render "${CMAKE_CURRENT_BINARY_DIR}" jpn
             WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME settings_render_kor COMMAND settings_render "${CMAKE_CURRENT_BINARY_DIR}" kor
             WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    add_test(NAME settings_render_cn COMMAND settings_render "${CMAKE_CURRENT_BINARY_DIR}" cn
             WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    # and the three 2001 discs' (Cross confirms, Circle goes back to the title)
    foreach(_slug ntsc aug6 jun26)
        add_test(NAME settings_render_${_slug}
                 COMMAND settings_render "${CMAKE_CURRENT_BINARY_DIR}" ${_slug}
                 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    endforeach()
    # the touch buttons' pictures from a start's first draw (testTouchBoot:
    # the copy kept in a file under DIR/touch_boot_user)
    add_test(NAME settings_render_touch_boot
             COMMAND settings_render "${CMAKE_CURRENT_BINARY_DIR}" --touch-boot
             WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(settings_render_jpn settings_render_kor settings_render_cn
                         settings_render_ntsc settings_render_aug6 settings_render_jun26
                         settings_render_touch_boot PROPERTIES
                         RESOURCE_LOCK settings_toml SKIP_RETURN_CODE 77)
    add_test(NAME menu_text COMMAND menu_text_test "${ICO_DISC_IMAGE}"
             WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(menu_text PROPERTIES SKIP_RETURN_CODE 77)
    # a counter once its numbers have come round, a sheet's geometry a test
    set(_n 0)
    foreach(_sheet european japanese japanese_title korean chinese)
        add_test(NAME menu_text_warm_${_sheet} COMMAND menu_text_test --warm ${_n}
                 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
        math(EXPR _n "${_n} + 1")
    endforeach()
    add_test(NAME font_edge COMMAND font_edge_test "${CMAKE_CURRENT_BINARY_DIR}")
    set_tests_properties(font_edge PROPERTIES SKIP_RETURN_CODE 77)
    set(_ico_vvl "${ICO_DEPS_DIR}/vulkan-validation")
    set(_env "")
    if(NOT WIN32 AND EXISTS "${_ico_vvl}/VkLayer_khronos_validation.json")
        set(_env "VK_ADD_LAYER_PATH=${_ico_vvl}" "ICO_VK_VALIDATION=1")
    endif()
    # the Vulkan driver's leak at vkDestroyInstance (port/rhi/CMakeLists.txt)
    set(_asan_env "")
    if(ICO_SANITIZE MATCHES "address")
        set(_asan_env "ASAN_OPTIONS=detect_leaks=0")
        # and its disc variants: the same program, the same driver leak
        # (settings_render_aug6 showed the same 2 x 56 bytes on CI's Mesa
        # 25.2.8 in the v0.10.2 run, all in the driver)
        set_tests_properties(settings_render settings_render_jpn settings_render_kor
                             settings_render_cn settings_render_ntsc settings_render_aug6
                             settings_render_jun26 settings_render_touch_boot
                             PROPERTIES ENVIRONMENT "${_asan_env}")
    endif()
    list(APPEND _env ${_asan_env})
    if(_env)
        set_tests_properties(ui menu_text font_edge PROPERTIES ENVIRONMENT "${_env}")
    endif()
endif()

# the place names in the log (place_line.c)
include(place_line.cmake)
