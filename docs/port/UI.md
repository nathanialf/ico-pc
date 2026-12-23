# UI: the port's menus

How the port's own screens are built: the Settings menu, its lists and galleries, the New Game
and Quit screens, photo mode's screen, popups, the touch overlay and the mouse in menus. Every
port screen is a layout in an extension of the game's own layout tables, so the game's layout code
draws, navigates, fades and sounds it; the port supplies the rows, their words and the procs.

## Files

| path | what it holds |
| --- | --- |
| `port/ui/layout_ext.h`, `layout_ext.c` | the layout extension: port layouts and rows past the game's tables, text, glyph and rectangle rows, the text hook, the back buttons, pointer roles |
| `port/ui/settings.h`, `settings.c` | the Settings menu: the pages, the entry rows, the Quit screen, the values and their setters, the saves |
| `port/ui/settings_newgame.h`, `settings_newgame.c` | the New Game screen: Difficulty, Customize, Start and its note, and the Mirror mode and New Game+ choices Customize shows (`ui__newgame_*`) ([The New Game and Quit screens](#the-new-game-and-quit-screens)) |
| `port/ui/settings_difficulty.h`, `settings_difficulty.c` | the New Game's difficulty draft and Customize's pages: the draft's rows, their value text, steps, notes and greying, the pages' tables, the Difficulty row's modes ([Customize: the New Game draft's pages](#customize-the-new-game-drafts-pages)) |
| `port/ui/settings_graphics.h`, `settings_graphics.c` | Settings > Graphics: the Graphics API and Graphics card rows' values and steps, Apply and its countdown |
| `port/ui/settings_desktop.h`, `settings_desktop.c` | Settings > Extras > Add to the applications menu (Linux): the host's handler (`ui_settings_set_desktop_handler`), Cross and the done / failed popups |
| `port/ui/settings_backup.h`, `settings_backup.c` | Settings > Extras > Back up your data and Restore from a backup: the rows' words and notes, Cross, the confirmations, the popups |
| `port/ui/settings_unused.h`, `settings_unused.c` | Settings > Extras > Unused content's host: whether each row and the link show, Cross's open ([Extras > Unused content](#extras--unused-content)) |
| `port/ui/settings_pads.h`, `settings_pads.c` | Controls > Button pictures: the row's value and stepping, the set in force and the full-pull pictures once a frame ([The setting](#the-setting)) |
| `port/ui/settings_stages.h`, `settings_stages.c` | Controls > Trigger stages: the row's query (`ui_settings_set_trigger_stages_query`), whether it shows, its step ([Trigger stages](#trigger-stages)) |
| `port/ui/settings_ra.h`, `settings_ra.c` | Options > Achievements' items after the pop-ups switch (`ui__ach_*`: the account row and the one list's rows with both marks) and the sign-in page: the page's host (`ui_settings_set_ra_host`), its rows by the account's state, the character grid, the fields and their wipes, the window's text input side (`ui_settings_ra_text_*`) ([RetroAchievements](#retroachievements)) |
| `port/platform/window_text.h`, `window_text.c` | the window build's text input for the RetroAchievements page's fields: SDL's text input on and off, the keys and the clipboard ([RetroAchievements](#retroachievements)) |
| `port/ui/settings_kb2.h`, `settings_kb2.c` | Remap controls with Keyboard for player 2 on: the Player row and Yorda's keys ([Remap controls](#remap-controls)) |
| `port/ui/settings_remap.h`, `settings_remap.c` | Remap controls' capture (`ui_remap_capture_start`, `ui_remap_capture_step`) and its rows' texts (a target's name, a device's sources) |
| `port/ui/settings_wrap.h`, `settings_wrap.c` | a menu note broken into lines (`ui__settings_wrap_text`: notes, popups, status lines) |
| `port/ui/settings_language.h`, `settings_language.c` | Main > Language on every disc: its entries (the game's five or the disc's own language, then the community translations), value and step; the language names the Menu language row shares ([Community translations](#community-translations)) |
| `port/ui/settings_step.h`, `settings_step.c` | holding Left or Right on the value rows (the tracker and the rows that repeat), L1/R1 on the Picture colour rows, the colour rows' field and step |
| `port/ui/settings_audio.h`, `settings_audio.c` | the Audio page's gain rows (Music, Effects, Voice volume): each row's `[audio]` key and its category in the gains (`port/audio/mix_gain.h`); the start-up music's row (`[audio] start_music`) |
| `port/ui/settings_variants.h`, `settings_variants.c` | the game variants rows' helpers: which options they are, their value text, the disc's note and whether a row shows on the disc ([Gameplay > Chains and Cutscenes](#gameplay--chains-and-cutscenes)) |
| `port/ui/settings_states.h`, `settings_states.c` | the Save states page's host, cards' texts and pictures, actions on a slot with their second press, and the page shortcut's latch (`settings.c` builds, opens, leaves and ticks the page) |
| `port/ui/settings_pause_rows.h`, `settings_pause_rows.c` | the pause menu's port rows' places (`ui__pause_geom`, End Game's data place), its Achievements row and where the page was opened from, the Achievements page's shortcut (`ui_settings_achievements_key`, its latch) and the shortcuts' blocked test (`ui_settings_shortcut_blocked`) ([Save states](#save-states): Pause rows) |
| `port/ui/ui_list.h`, `ui_list.c` | the scrolling lists (Achievements, Remap, Music, the model viewer's two) and their window marks |
| `port/ui/ui_hint.h`, `ui_hint.c` | a line of button prompts (glyphs and words) |
| `port/ui/strings.h`, `strings.c`, `strings_{en,fr,de,it,es,ja,ko,zh}.c` | the UI strings, one table per language; the serial notes; the Japanese, Chinese and Korean line-break rules |
| `port/ui/strings_ru_bobttz.c`, `strings_ru_cobra838.c`, `strings_pt_br.c` | the community translations' tables: Russian, by bob-ttz, Russian, by cobra838, and Brazilian Portuguese, by Igor Chagas (ichagas7) ([Community translations](#community-translations)) |
| `port/ui/subtitle_text.h`, `subtitle_text.c` | a community translation's subtitles drawn as text in the subtitle band (`jimakuDisp`'s hook) |
| `port/ui/ui_lang.h`, `ui_lang.c` | the port text's language from `[ui] language` and the running disc |
| `port/ui/font.h`, `font.c` | Arimo, then Noto Sans JP, then Noto Sans KR, then Noto Sans TC (first of the three while the language is Chinese), through stb_truetype: atlases, measuring, plain text, the presentation overlay mode, the sheet rasteriser |
| `port/ui/menu_font.h`, `menu_font.c` | the menus' text in the look of the game's menu sheets: strip pages, inks, rims |
| `port/ui/menu_text.h`, `menu_text.c` | the table of the game's menu words, measured from the PAL sheets |
| `port/ui/menu_text_discs.c` | the other discs' rows of those words, every disc but the European (`tools/menu_text_rows.py`) |
| `port/ui/ui_internal.h` | font.c's and menu_font.c's internals shared with `ui_host.c` and the tests |
| `port/ui/embed_font.cmake` | a font file as a C array at build time; the subsets' code points |
| `port/ui/pad_glyphs.h`, `pad_glyphs.c`, `pad_glyphs.cmake` | the button pictures of other controllers: the SVG files embedded, read, rasterised and cached ([Button pictures](#button-pictures)) |
| `port/assets/buttons/<set>/<button>.svg`, `CREDIT.txt` | the button pictures (eighteen sets, each the buttons its controller has a picture for: Xbox, Nintendo, Xbox One / Series, Amazon Luna, First Xbox and NVIDIA SHIELD eleven, Ouya ten, Dreamcast, Nintendo 64 and the Wii Classic Controller and Pro nine, PlayStation 4 / 5 one, the others two to seven) and their credit |
| `port/assets/fonts/Arimo-Regular.ttf`, `OFL.txt` | the font and its licence |
| `port/assets/fonts/NotoSansJP-Regular-subset.ttf`, `NotoSansJP-OFL.txt` | the second font (the characters Arimo lacks) and its licence |
| `tools/subset_font_arimo.py` | makes and checks Arimo's subset |
| `tools/subset_font_ja.py` | makes and checks the second font's subset |
| `port/assets/fonts/NotoSansKR-Regular-subset.ttf`, `NotoSansKR-OFL.txt` | the third font (the Hangul the other two lack) and its licence |
| `tools/subset_font_ko.py` | makes and checks the third font's subset |
| `port/assets/fonts/NotoSansTC-Regular-subset.ttf`, `NotoSansTC-OFL.txt` | the fourth font (the Chinese table's ideographs) and its licence |
| `tools/subset_font_zh.py` | makes and checks the fourth font's subset |
| `port/ui/popup.h`, `popup.c` | the notification popups |
| `port/ui/settings_dumps.h`, `settings_dumps.c` | the bug-report dumps folder by its full path: the row's note and popup, the notice after F12 (issue 258) |
| `port/ui/soft_notice.h`, `soft_notice.c` | the words of the start's notice that the processor draws every picture, by cause (issue 243) |
| `port/ui/touch_ui.h`, `touch_ui.c` | the touch overlay's drawing |
| `port/ui/ui_fps.h`, `ui_fps.c`, `ui_fps_text.c` | the Frame rate counter: its text on the top layer in its two forms and the calls that feed its number (`port/platform/fps_counter.h`) |
| `port/ui/ui_mouse.h`, `ui_mouse.c`, `ui_mouse_geom.h`, `ui_mouse_geom.c` | the mouse pointer in menus: the glue and the arithmetic |
| `port/ui/gallery.h`, `gallery.c`, `gallery_play.c` | Extras > Music: the list and its engine |
| `port/ui/photo_ui.h`, `photo_ui.c` | photo mode's screen and its help panel |
| `port/ui/ui_host.h`, `ui_host.c` | port/ui wired to the game and rd in the window build |
| `port/game/title_logo.h`, `title_logo.c` | the title's logo hidden under the menus; the title's full-frame models |
| `ico2/common/src/layout_texture.c`, `layout_action.c`, `kanban.c` | the game's side: the table lookups, the text hook, the procs' hooks |
| `port/ui/CMakeLists.txt` | the libraries (`ico_ui`, `ico_gallery_live`, `ico_ui_cpu`, `ico_ui_rd`, ...), the embedded font, the tests |

## The layout extension

The game's menus are tables loaded at run time: `texLayout[80]` (a layout: its first and last
property rows, its proc, fades, cursor and link) and `texProperty[436]` (a row: its texture
rectangle, its box on screen, its item links); on the Japanese disc `texLayout[76]` and
`texProperty[412]`, and the extension starts there (`LT_GAME_LAYOUT_COUNT` and
`LT_GAME_PROPERTY_COUNT` are the running disc's, `lt_ext_game_layout_count` and
`lt_ext_game_property_count`; arrays sized at build time take the larger, `_MAX` 80 and 436;
[The Japanese and Korean discs](#the-japanese-and-korean-discs)). Every property row is used, and the empty layout
rows 66..79 sit inside every stage's layout range, whose textures the game initialises at each
stage load, so a port row there would be looked up as a texture file. The port therefore extends
both tables past their ends: layouts `80 ..` and properties `436 ..`, up to
`LT_EXT_MAX_LAYOUTS` (40) and `LT_EXT_MAX_PROPERTIES` (1280) (`port/ui/layout_ext.h`, header
comment). `layout_texture.c` reads both tables through `LT_LAYOUT(i)` and `LT_PROP(i)`, which are
`lt_ext_layout(i)` and `lt_ext_prop(i)`: the game's row below its count, the port's above it, and
a zeroed scratch row for an index in neither, never memory outside the tables
(`ico2/common/src/layout_texture.c`, the `LT_LAYOUT` and `LT_PROP` definitions;
`port/ui/layout_ext.c` (`lt_ext_layout`, `lt_ext_prop`)). No stage range reaches an extension
index, so no texture is looked up for a port row. Link fields may name game or port rows freely.

`lt_ext_add_layout` appends a layout and `lt_ext_add_property` a row with its label; each returns
the new index or -1 when full, logged once as `ui: layout extension full`
(`port/ui/layout_ext.c` (`lt_ext_add_layout`, `lt_ext_add_property`)). `lt_ext_reset` drops every
port row and layout. In developer mode the Settings build logs how much of the extension it
uses (`port/ui/settings.c` (`build`)).

### Rows

A port row is one of three kinds (`port/ui/layout_ext.c` (`ExtRow`)):

- a text row: a label, either a string id (`UiStrId`, which follows the language) or a literal
  UTF-8 text, with an em size (0 is `UI_MENU_TEXT_SIZE`, 27 y units) and an alignment in its box
  (`LtExtText`); `lt_ext_set_text`, `lt_ext_set_str` and `lt_ext_set_size` change it;
- a glyph row: one of the game's button sprites (`LtExtGlyph`: the four face buttons, the four
  shoulder buttons, the Options values' left and right arrows), drawn by the texture path from the
  texture and texel rectangle of the game row that shows it in the PAL tables; with tables that are
  not the PAL ones it draws nothing (`lt_ext_add_glyph`, `lt_ext_glyph_source`);
- a rectangle row: a filled box, `fill` of it from the left, in a colour times the row's colour
  (the music gallery's progress bar, the Characters page's swatches) (`lt_ext_add_rect`,
  `lt_ext_set_fill`, `lt_ext_set_rect_color`);
- an image row: a texture the page owns (an `RdTex` from `rd_create_texture`, released by the page
  with `rd_destroy_texture`, as the font and menu atlases are) drawn over a row's box, its texels
  from (0, 0) to the given size, times the row's colour; texture 0 draws nothing (an empty slot,
  the headless build) (`lt_ext_add_image`, `lt_ext_set_image`).

A row with no width gets 400 x units and one with no height 40 y units, the Options screen's row
height (`lt_ext_add_property`). `lt_ext_set_dim` greys a row: its colour at half whatever the
cursor does, the locked style of Settings > Extras (`lt_ext_set_dim`, `lt_ext_draw_row`). Masks
are the game's own: a row whose `masked` flag is set is not drawn, and the port sets it with the
game's `lt_mask_property` and the row's `defaultMask` (`ico2/common/src/layout_texture.c`
(`display_texture`, `lt_mask_property`); `port/ui/settings.c` (`layoutPage`)).

### The grid

`layout_texture.c` places rows on a 640-pixel by 226-field-line screen centred on (320, 113): a
row's box is `((dispX - 320) * 16, (dispY - 113) * 16)` in 1/16 pixel and 1/16 field line, its
size `dispW` by `dispH` (or the texel size when 0), centred across when `centerX` is set
(`ico2/common/src/layout_texture.c` (`primarySpriteRect`, `display_texture`)). The text API works
on the same grid with half field lines down, so both axes count 4:3 pixels of a 640 x 448 frame:
x 0..640, y 0..452 with the centre at (320, 226); a y unit is 15/14 of an x unit on screen, which
glyph placement corrects (`port/ui/font.h` (`UI_GRID_W`, `UI_GRID_CY`, `UI_X_PER_Y`)). The Settings
geometry is written in grid units: labels right-aligned from x 44 to 344, a stepped value centred
between arrows at 362 and 556, the header at field line 12, notes at 196 (`port/ui/settings.c`
(`LABEL_X`, `ARROW_L_X`, `ARROW_R_X`, `HEADER_Y`, `NOTE_Y`)).

A layout's backdrop and any item whose box spans the whole grid (the pause and End Game bars) are
drawn full frame: on a wide [native frame](ARCHITECTURE.md#terms) the 640-grid helpers scale x by
the frame width over 640, decided on the layout's data (`ico2/common/src/layout_texture.c`
(`LT_FULL_BEGIN`); `ico2/common/include/layout_texture.h` (`lt_rect_spans_grid`)). Everything else
is the centred 4:3 box.

### How the game draws a port row

`display_texture` is the game's row drawer. For each row it asks `lt_ext_is_text_row`: a port text
or rectangle row, a glyph row without its texture, or a game row of the menu text table is drawn as
text; every other row keeps its texture. For a text row the port's draw hook,
`lt_ext_draw_text_row`, runs where the game would call `gif_SpriteSensitiveOffset`, with the box,
texel rectangle and colour the game computed, so the fade, the half colour of an unselected row, the
cursor's sparkle and the selected row's glow are the game's (`ico2/common/src/layout_texture.c`
(`display_texture`, `lt_glow_sprite`, `ltHostTextRow`); `port/ui/layout_ext.h`
(`lt_ext_draw_text_row`)). A game row of the menu text table still transfers its texture, so VRAM
and the packets are the texture path's. The boot screens' prompts go through the same hook from
`kanban.c`'s own `display_texture` (`ico2/common/src/kanban.c`).

`lt_ext_draw_row` places a port label in the box the texture sprite would have had: the capitals'
middle two y units above the box's centre (where the game's 20-texel menu rows have theirs, so a
port row on the game's grid lines up with the game's rows), left, centred or right by the label's
alignment. A label wider than its box is set smaller to fit, down to 60 %, the widest line of a
multi-line label counting; an Options row's stepped value (the box between its arrows, 176 wide,
the row's pointer role `LT_POINTER_STEP`) goes down to `LT_EXT_STEP_FIT_MIN` (35 %), so the
translations' longest values stay between the arrows: Russian (bob-ttz) "Автоматическое
(PlayStation)" needs about 56 %, "Всегда, только кнопка Start в кат-сценах" about 41 %, and every
language's "Português (Brasil) (ichagas7)" was 180 wide at 60 % (`port/ui/test/settings_pads_test.c`
measures them, and the six Auto button-picture values, in every language at the floor). The glow pass maps the label through the same stretch the glow sprite
gets, with the additive blend. Each draw is keyed by the row and the pass, so the presenter
[interpolates](ARCHITECTURE.md#terms) a row that moves or fades (`port/ui/layout_ext.c`
(`ROW_CAPS_ABOVE_CENTRE`, `lt_ext_draw_row`, `rowKey`)).

A port row in a layout chained after the current one with no cursor of its own (the Settings entry
rows after the title's and pause menu's rows) is selected and dimmed by the current layout's
cursor (`ico2/common/src/layout_texture.c` (`display_texture`, `curNo`)).

### Back and pointer roles

`lt_ext_back_buttons` is the pad bits that take the game menus' back action where the game checks
Triangle: Triangle, plus Circle while `[game] circle_back` is on (the default); off, Triangle alone,
the PS2's checks. On the Japanese disc it is Cross alone, that disc's cancel, and `[game]
circle_back` does not apply ([The Japanese and Korean discs](#the-japanese-and-korean-discs)). `layout_texture.c`'s `default_item_select` uses it as `LT_BACK_BUTTONS` and the
procs of `layout_action.c` as `LA_BACK`, except where Triangle is not a cancel or Circle has a
meaning of its own (`port/ui/layout_ext.h` (`lt_ext_back_buttons`);
`ico2/common/src/layout_action.c` (`LA_BACK`)). The port's own screens take Circle as Triangle
always and confirm with Cross; on the Japanese disc they take Cross as Triangle and confirm with
Circle (`port/ui/layout_ext.h` (`lt_ext_port_back_buttons`, `lt_ext_confirm_button`);
`port/ui/settings.c` (`PAD_BACK`, `PAD_OK`)). The option itself is
[GAME_FEATURES.md](GAME_FEATURES.md#circle-back)'s.

Each port row has a pointer role for the mouse: `LT_POINTER_AUTO` (an item is pointed at and a
click is the disc's confirm on it, Cross, or Circle on the Japanese disc), `NONE` (never hit: a list heading, an empty slot), `LEFT` and `RIGHT` (a
value's arrows, padded), `STEP` (a stepped value: a click is Right), `UP` and `DOWN` (a scroll mark: a click or a tap is Up or Down on the page's cursor, which does not move), `SQUARE` (a button prompt, the Continue screen's Save states line: a click or a tap is Square and moves no cursor; taken in a layout with no cursor of its own whatever the current layout has, [Save states](#save-states)) (`port/ui/layout_ext.h`
(`lt_ext_set_pointer_role`)).

## The Settings menu

### Entry

`ui_settings_install`, called from the game's `init_layout_texture`, builds the port layouts once
and points the game's rows at them (`port/ui/settings.h`; `ico2/common/src/layout_texture.c`
(`init_layout_texture`)). The pause menu's Options row (294, layout 57) opens the Main page through
its right link, and a "Photo mode" row is placed under it while a stage runs, Back one pitch lower
(`port/ui/settings.c` (`repoint`, `placePause`)). On the title, an Options row and a "Quit to
desktop" row ("Quit game" on Android) are chained after both title menus (12, Continue / New
Game; 13, New Game) in a one-row port layout on the game layout's link chain
(`port/ui/settings.c` (`buildEntries`, `repoint`)). The game's own Options screen, layout 58, is
reached from nowhere: its settings are on the pages. The tables are checked first; tables that do
not look like the PAL data are left alone with one log line (`port/ui/settings.c` (`repoint`)).

`placeTitle` lays out the title block: Continue at field line 119, New Game, Options and Quit one
game pitch (20 field lines) apart, and the copyright line 19 lines under Quit, so the block fits
between the logo and the picture's end (`port/ui/settings.c` (`placeTitle`, `TITLE_CONTINUE_Y`,
`TITLE_PITCH`, `TITLE_COPYRIGHT_STEP`)). While a page opened from the title is up, the title's logo
is not drawn (`port/game/title_logo.h`; [The title](#the-title)).

### Pages

`build` makes every page from tables of rows, string ids and links; `_Static_assert`s keep the
tables in step and within the `MAX_ROWS` (22, 23 in an rc build) budget of a page (`port/ui/settings.c` (`build`);
`port/ui/settings.h` (`UiSettingsPage`)):

| page | rows |
| --- | --- |
| Main (`UI_PAGE_MAIN`) | Display, Picture (`UI_PAGE_PICTURE`), Effects, Graphics (`UI_PAGE_GRAPHICS`), Graphics driver, Audio, Controls, Gameplay, Language, Menu language, Disc, Achievements, Extras, Save a picture for a bug report, (an rc build on Android: Share a bug report,) Developer (`UI_PAGE_DEVELOPER`), Back |
| Display | Preset, Resolution, Aspect, Window mode, Vsync, Frame rate, Frame rate counter (`UI_OPT_SHOW_FPS`, `[video] show_fps`, Off or On), Video mode, Back |
| Picture | Anti-aliasing, Downsampling (`UI_OPT_DOWNSAMPLE`, `[video] downsample`, Off or To original size), Upscaling (`UI_OPT_UPSCALE`, `[video] upscaling`, Off, FSR 1.0 or FSR 3.1; the stepper skips FSR 3.1 unless `rd_upscale_temporal_supported()` (`ui_settings_set_temporal_query` in tests), and a saved one the device cannot run reads "FSR 3.1 (off: not available)" and is never rewritten), Upscaling quality (`UI_OPT_UPSCALE_QUALITY`, `[video] upscaling_quality`, Native AA / Quality / Balanced / Performance, shown while FSR 3.1 is offered and chosen) and Sharpness (`UI_OPT_UPSCALE_SHARPNESS`, `[video] upscaling_sharpness`, 0..100 in tens, default 80, held at both ends, shown while Upscaling is FSR 1.0 or a runnable FSR 3.1; one note under the three; the Anti-aliasing value says "(off: FSR 3.1)" while FSR 3.1 runs), Full height, Full height, Filtering, Full pixel, Brightness (pause menu only), CRT filter, CRT strength, Gamma, Picture brightness, Contrast, Saturation (`UI_OPT_TONE_GAMMA`..`UI_OPT_TONE_SATURATION`, `[video] gamma`, `brightness`, `contrast`, `saturation`: 1..100, 50 the game's picture, 1 a press (issue 194), Square puts 50 back, one shared note, 18 rows in all), Texture pack, Model pack (title only), Back |
| Effects | the six game effects (Glow between frames, `UI_OPT_EFFECT_GLOW_SMOOTH`, Original or Smooth right after Glow, `[video] effect_glow_mode`, greyed by `glowSmoothLocked` at Frame rate Original or with Glow off, its note `UI_STR_EFFECT_GLOW_SMOOTH_NOTE` swapped for `UI_STR_EFFECT_GLOW_SMOOTH_LOCKED` while greyed; Motion blur Off, Original or Smooth, `UI_OPT_EFFECT_MOTION_BLUR`, stepped round with `stepIndex` and its note `UI_STR_EFFECT_MOTION_BLUR_NOTE`; Motion blur strength right after it, `UI_OPT_EFFECT_MOTION_BLUR_STRENGTH`, 10..100 % in tens held at both ends, `[video] effect_motion_blur_strength`, hidden by `optShown` while Motion blur is Off, its note `UI_STR_EFFECT_MOTION_BLUR_STRENGTH_NOTE`) with Fog, Cinematic bars last, Back (no Water reflections row: the reflections take the scene's scale always, `[video] effect_water_sharp` is retired) |
| Graphics | Graphics API (`UI_OPT_GRAPHICS_API`, shown with two or more renderer names: Automatic, then each name `ui_settings_set_backend_names` was given as Vulkan, OpenGL, Direct3D 12 or Direct3D 11; the shown value and the step base are the config's `video.backend`, an unlinked value shows as written and steps from Automatic; a step writes `video.backend` ("" for Automatic) and sets `s_dirtyConfig`, so the file is written on leaving; the note `UI_STR_GRAPHICS_API_NOTE` says Apply switches now and the choice is otherwise used from the next start), Graphics card (`UI_OPT_GRAPHICS_ADAPTER`, shown with two or more card names: Automatic (`UI_STR_VAL_GRAPHICS_AUTOMATIC`), then each name `ui_settings_set_adapter_names` was given, untranslated and cut to the value box by `gpuFit`; the config's `video.adapter`, a name the list lacks shows as written and steps from Automatic; a step writes it ("" for Automatic) with the line `settings: Graphics card set to <name|automatic> (used from the next start)`; note `UI_STR_GRAPHICS_ADAPTER_NOTE`), Apply (`UI_OPT_GRAPHICS_APPLY`, shown while a `UiGraphicsHost` is set, no switch under way and either the Graphics API value, Automatic counting as the host's `automatic()` (the backend Automatic started this run) or else `vulkan`, is a linked name that is not the host's `running()`, or the Graphics card value, Automatic counting as the card the names marked automatic, is a listed card that is not the host's `runningAdapter()`; note `UI_STR_GRAPHICS_APPLY_NOTE`), Keep and Revert (`UI_OPT_GRAPHICS_KEEP`, `UI_OPT_GRAPHICS_REVERT`, shown only in the countdown, which hides Graphics API, Graphics card and Back), Why is the game slow? (`UI_OPT_GRAPHICS_SOFT_WHY`, between Graphics card and Apply, issue 243: shown while the host's `software()` is 1, its `softNotice` is set and nothing is under way, `ui__gfx_soft_why_shown`; Cross, a click or a tap calls `softNotice()`, which shows the start's notice again, `gfxProc`, `ui__gfx_soft_why`, with the line `settings: Why is the game slow?: the start's notice asked for again`; writes nothing; note `UI_STR_GRAPHICS_SOFT_WHY_NOTE`), Back (the link and the page with two or more renderer names, two or more card names, or the Why is the game slow? row) |
| Graphics driver | Driver, Add a driver, Add from the drivers folder (`UI_OPT_GPU_ADD_FILE`, stepped over `fileName(i)`, shown while `fileCount()` is above 0, Cross calls `installFileBegin`), Remove this driver, Back (Android) |
| Developer | Developer mode, Dump textures, Dump models, Debug menu (`UI_OPT_VAR_DEBUG_MENU`, a press row; the dump rows and Debug menu only with Developer mode on), Keep stage settings between areas (`UI_OPT_STAGE_KEEP`, [developer] keep_stage_settings) and Free movement (`UI_OPT_FREE_MOVEMENT`, [developer] free_movement, with Developer mode on, every disc), Back |
| Audio | Volume, Music, Effects, Voice, Output, Device, Music while the game prepares, Back; a note under Music while the game prepares. Volume (`[audio] volume`, the Master volume) and Music are also the start-up music's volumes ([AUDIO.md](AUDIO.md#the-start-up-screens-music)) |
| Controls | Remap (a list: the pad rows, the Shortcuts heading and its four rows, Ask Yorda for a hint last on the discs with hints: `REMAP_HINTS` in `settings.c`, `ui__remap_items` in `settings_remap.c`), Button configuration, Vibration, Light bar (`UI_OPT_LIGHT_BAR`, `[input] light_bar`, Off / On, shown only while a pad with an RGB light is connected: `ui_settings_set_light_query`, which the window build serves with `ico_input_sdl_light_present`, kept in `settings_light.c`; title and pause, every device; note `UI_STR_LIGHT_BAR_NOTE`),Button pictures (`[input] button_pictures`, every disc, title and pause), Trigger stages (`[input] trigger_stages`, Off / On, every disc, title and pause, only while a controller with an analog trigger is connected: [Trigger stages](#trigger-stages)), Hold type, Zoom type (`[gameplay] zoom_type`, every disc, title and pause), Camera reset (`[gameplay] camera_reset`, every disc, title and pause), Look at Yorda (`[gameplay] yorda_look`, Off / Hold / Toggle, every disc, title and pause), Stick fix, Invert camera left/right and up/down (`UI_OPT_CAMERA_INVERT_X`, `UI_OPT_CAMERA_INVERT_Y`, `[input] camera_invert_x` and `camera_invert_y`, Off / On, every camera input: controller, touch, mouse and keys, every disc and device, phones without a controller included, title and pause, one note `UI_STR_CAMERA_INVERT_NOTE` under each; no Invert mouse up/down row, its `mouse_invert_y` read as `camera_invert_y`), the mouse camera's five rows (not on Android), Circle back, Keyboard for player 2 (`[input] keyboard_p2`, Off / On, every disc, title and pause), Touch screen (a link, with a touch screen only), Back |
| Touch screen (`UI_PAGE_TOUCH`) | Touch controls, Touch size, Touch opacity, Edit layout (`UI_OPT_TOUCH_EDIT`), Snap to grid, Grid size, Reset layout, Reset all layouts, Back |
| Edit layout (`UI_PAGE_TOUCH_LAYOUT`) | no shown rows: the editor's own screen ([The touch layout editor](#the-touch-layout-editor)) |
| Gameplay | Stick fix, Door fix, Second memory card (`UI_OPT_SECOND_CARD`, `[gameplay] second_memory_card`, its note `UI_STR_OPT_SECOND_CARD_NOTE`; the step calls `ico_opt_set_second_memory_card`, whose listener puts the card in at once), Film effect, Players, Light sword colour (`UI_OPT_VAR_SWORD_COLOUR`: Original, Red; hidden on ntsc, aug6 and jun26, `ui__variant_shown`), Stick (`UI_OPT_VAR_WEAPON`: Original, Insect net), Chains (`UI_PAGE_CHAINS`), Cutscenes (`UI_PAGE_CUTSCENES`), Difficulty (a link to `UI_PAGE_CUSTOMIZE`, shown from the pause menu only: `optShown` hides it while `onTitle()`), Back: the three links before Back as Controls' Touch screen; eleven rows once the game is cleared, the window's nine slots scroll. The rows a journey's difficulty holds are Customize's (below) |
| Chains (`UI_PAGE_CHAINS`) | Natural chains, Chain swing speed (`UI_OPT_VAR_CHAIN_SPEED`) and Chain swing slowdown (`UI_OPT_VAR_CHAIN_DAMPING`) (`[variants] chain_swing_speed` and `chain_swing_damping`, `ICO_VARIANT_CHAIN_SWING_SPEED` / `_DAMPING`: the value is the game's number 1 to 10 as text, the game's own 4 reads `UI_STR_VAL_VAR_CHAIN_ORIGINAL`, "4 (original)"; Left and Right wrap 10 and 1; notes `UI_STR_OPT_VAR_CHAIN_SPEED_NOTE` / `_DAMPING_NOTE`; their text is in `settings_variants.c`), Back |
| Customize (`UI_PAGE_CUSTOMIZE`) | Shadows (`UI_PAGE_SHADOWS`), Combat (`UI_PAGE_COMBAT`), Rules (`UI_PAGE_RULES`), Mirror mode (`UI_OPT_NEWGAME_MIRROR`), New Game+ (`UI_OPT_NEWGAME_PLUS`), Back; the two Off/On rows for every difficulty, the New Game screen's choices (`settings_newgame.c` `ui__newgame_opt`, `_value`, `_step`), never rows of the draft; reached from the New Game screen's Customize row (its Back returns there) and, read-only, from the pause menu's Gameplay > Difficulty link (its Back returns to Gameplay, the cursor on the link) ([Customize: the New Game draft's pages](#customize-the-new-game-drafts-pages)) |
| Shadows (`UI_PAGE_SHADOWS`) | Shadow speed, Shadow toughness, Shadow aggression, Peaceful shadows, Shadows never take Yorda (`UI_OPT_YORDA`), Shadows attack together, No Shadows (`UI_OPT_DIFF_NO_SHADOWS`), Back: the New Game draft's rows |
| Combat (`UI_PAGE_COMBAT`) | Automatic guard, Turn to face shadows, Shadows wait while Ico is down, One hit per swing, Shadows never dodge, Queen barrier, Back: the draft's rows |
| Rules (`UI_PAGE_RULES`) | Time to rescue Yorda (`UI_OPT_PIT_TIME`: `"15 s (Original)"` for Original with the base from `ico_opt_pit_base_seconds`, else `"8 s"`; a second a step, held at 4 and 30), Yorda trips, No hints (`UI_OPT_VAR_NO_HINTS`), Knock-down limit (`UI_OPT_DIFF_KNOCK_LIMIT`: Off, 1 .. 9 around), Knock-downs count (`UI_OPT_DIFF_KNOCK_SCOPE`: Each room, Whole journey; greyed while the limit is Off), Permadeath (`UI_OPT_DIFF_PERMADEATH`, never greyed), Back: the draft's rows |
| Cutscenes (`UI_PAGE_CUTSCENES`) | Skip the opening (`UI_OPT_SKIP_OPENING`), No cutscene look-around, Keep zoom between shots (`UI_OPT_ZOOM_KEEP`, `[gameplay] zoom_keep_on_cut`; hidden on the North American disc and the 2001 previews: `settings_zoom_keep.c`), Ignore cutscene cameras (`UI_OPT_VAR_*`), Back |
| Achievements | a list: the popups switch, the account row that opens `UI_PAGE_RA`, the one list (RetroAchievements' 32, two marks a row), Back ([RetroAchievements](#retroachievements)) |
| RetroAchievements (`UI_PAGE_RA`) | no table rows: the page's own rows by the account's state, reached from the Achievements list's account row ([RetroAchievements](#retroachievements)) |
| Extras | Music, Models, Credits, Characters, Unused content (`UI_PAGE_UNUSED`, a link), Add to Steam, Add to the applications menu (`UI_OPT_EXTRAS_DESKTOP`, Linux only), Export textures (`UI_OPT_EXTRAS_EXPORT_TEXTURES`), Back up your data (`UI_OPT_EXTRAS_BACKUP`), Restore from a backup (`UI_OPT_EXTRAS_RESTORE`), Achievement popups, Back |
| Unused content (`UI_PAGE_UNUSED`) | Test room: arena, Test room: climbing, Attract movie (576 lines), Early show title art (`UI_OPT_UNUSED_ARENA` .. `_ART`, press rows), Back ([Extras > Unused content](#extras--unused-content)) |
| Music | the music gallery, a list |
| Characters | nine colour rows, Switch, Randomize, Reset, Back |

**Save a picture for a bug report** is an action row on Main directly above the Developer link
(`UI_OPT_REPORT_PICTURE`), a player's row shown with developer mode on or off while a host handler is set
(`ui_settings_set_frame_dump_handler`: the window host's `report_picture_arm`, which runs F12's
`frame_dump` 3 s later; none headless). Cross calls the handler once, logs `settings: a picture
for a bug report in 3 s` and shows the popup `UI_STR_REPORT_PICTURE_ARMED` ("Picture in 3
seconds") with `UI_STR_REPORT_PICTURE_ARMED_BODY`; its note is `UI_STR_REPORT_PICTURE_NOTE`
(`port/ui/settings.c` (`reportPicture`, `optShown`)).

Its note, its popup and the notice after F12 show the dumps folder's full path
(`port/ui/settings_dumps.c`, [PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md#the-dumps-folders-path-on-the-screen)).

**Share a bug report** (`UI_OPT_SHARE_REPORT`) exists in an rc build alone: the option, its two
strings (`UI_STR_OPT_SHARE_REPORT`, `UI_STR_SHARE_REPORT_NOTE`, all seven tables), the table
entries, its note and its Cross case are inside `#if ICO_RC_TOOLS` (`settings.h` and `strings.h`
default it to 0; [BUILDING.md](../BUILDING.md#release-candidate-tools)), and `MAX_ROWS` is
`22 + ICO_RC_TOOLS`. It sits directly below Save a picture for a bug report and shows on Android
(`ico_video_android`) while a handler is set (`ui_settings_set_share_report_handler`: the window
host's `share_report_arm`; at `ICO_RC_TOOLS` 0 the setter keeps nothing). Cross logs `settings:
share a bug report (an rc build's row)` and calls the handler once, with no popup (the system's
share menu opens over the game). With all seventeen rows shown (the Graphics link too) the page
scrolls in the window as every long page does ([The window](#the-window)).

`buildOptionPage` makes a page: a centred header, then per option a right-aligned label and, for
a stepped option, a centred value row and the two arrow rows owned by the label, with their pointer
roles; then the page's notes, one centred line under the rows shown while its row is selected
(`port/ui/settings.c` (`buildOptionPage`, `addHeader`, `addOption`, `addNote`, `setNote`)). The
navigable rows are linked in a loop as the Options screen's are (`linkRows`), and the page's
layout runs `settingsProc`. The Main page also gets the version row (below); Extras its locked
value for Credits; Characters a colour swatch per row and the viewer's prompt line.
`buildListPage` makes the three list pages over `ui_list` ([Lists](#lists)).

Which rows show depends on where the menu was entered and what the machine has: the game's own
settings (Brightness, Vibration, Button configuration, Film effect, Players) only from
the pause menu (Hold type, Zoom type, Camera reset and Look at Yorda show from the title too: `[gameplay] hold_type`, `zoom_type`, `camera_reset`, `yorda_look`), Film effect and Players once the game is cleared; Video mode, Model pack and Extras'
Music, Models and Credits only from the title (Add to Steam also only where the window host installs
its handler, Add to the applications menu only where the Linux window host installs its own,
`ui_settings_set_desktop_handler`, Export textures only while a `UiTextureExportHost` is set, the backup rows only while a
`UiBackupHost` is set, the window build's but iOS's; none of them is in
`isExtrasOpt`, which is the three rows that leave the stage); the Unused content link only from
the title while the host has any row, and each of its rows only from the title while the host has
that row (`ui__unused_any_shown`, `ui__unused_shown`); the dump rows only in developer mode; the Touch screen link only with a touch screen; the
window and mouse camera rows not on Android; the Graphics link only with two or more renderer names (`ui_settings_set_backend_names`), the Graphics driver link only with a driver host on an
Adreno GPU (`port/ui/settings.c` (`optShown`, `isGameOpt`, `isExtrasOpt`)). `layoutPage` masks the
hidden rows, links the shown ones in a loop and places them in the window.

### The window

A note row (`NOTE_Y` 196, 30 y units high, the notes' size 19) holds two lines above the screen's
last line (225): a third line's baseline is on line 228. Every page's note is worded to take at
most two lines at 580 wide in every language on every disc, with the disc's lettering in force
(ctest `settings_states` and its disc runs: `testPageNotesFit` for the pages' own notes,
`testLiveNotesFit` for those a page writes at run time). One note is longer in every language, the
Graphics driver page's after a loss on the phone's own driver, which names the drivers folder's
path: a shown note of more than two lines stands as many lines higher as it has past two
(`settings.c` `noteRoom`), down to the end of the page's rows, so its last line ends where a
two-line note's does (ctest `settings_adapter` and its disc runs,
`testDriverLossNote`); a note its page has no room for is
logged, `settings: page P note of N lines has room for M (rows to line L): "text" (n)`.

Every Options page places its shown rows in one window: one row a slot, `UI_SETTINGS_WIN_PITCH`
(17) field lines apart from line `UI_SETTINGS_WIN_Y0` (36), at most `UI_SETTINGS_WIN_SLOTS` (9)
slots, each row's box `UI_SETTINGS_ROW_H` (36) y units on every page (`port/ui/settings.h`;
`port/ui/settings.c` (`pagePlaces`, `layoutPage`)). Back's slot, at most line 172, stays a pitch
and more above the line of the cursor row's note (`NOTE_Y` 196; a `_Static_assert` in
`settings.c` holds it), as a short page's last row does: a tenth slot would put Back at 189, under the note's line, where
the note of any row on a page that fills the window (the Main page's Language, Menu language and
Disc rows among them) would cover it. The other spacing, 18 apart from line 40 in
eight slots (Back at 166), is `UI_SETTINGS_WIN_TIGHT 0` in `settings.h`, one edit. Back, the last
row of every table, is pinned in the last slot; a page whose rows before Back are more than the
other eight slots
scrolls them: `Page.offset` is the shown row in the first slot, clamped at every refresh and moved
so the cursor's row is in view (its default's before the layout has a cursor), which covers Back
from a sub-page onto a link out of view (`leaveTo`), `ui_settings_reopen_page` and
`ui_settings_key_config_back`. The rows out of view are masked as the rule-hidden ones are (so the
mouse never hits them, `ui_mouse.c`), their links stay the full loop; the hidden-row relocation
(a cursor or default left on a hidden row moves to the first shown row) applies to rule-hidden rows
only. `entryProc` and `ui_settings_reopen_page` put every window back at the top with the pages'
defaults. The Graphics countdown hides Back: its two rows, nothing pinned, never scroll. The
model viewer's Characters panel keeps `CV_ROW_Y0`/`CV_ROW_PITCH` and has no window.

The game moves the cursor itself after the page's proc (`default_item_select`): the European disc's
arm walks past masked rows, the 2001 discs' arms follow the link onto one. So `scrollMove`, in
`settingsProc` before Triangle's leave, moves the window first on the four edge moves (Down on the
last row in view when more rows follow before Back: one row; Down on Back with rows above out of
view: to the top; Up on the first row in view with rows above: one row; Up on Back with rows below
out of view: to the end), so that the row the cursor's link leads to is in view, and the game then
makes the move as any other, its sound and glow too. It never switches the game's move off for the
tick (`lt_item_select_disable`): the mouse drops its queued wheel notches after such a tick
(`ui_mouse_tick`), and a notch is an Up or Down press, so three notches move three rows across the
window's edge. Every other move is the game's alone (both rows in view).

A page whose table is longer than the slots (Main, Picture, Controls, Extras, Characters) has two
marks, port text rows of the font's U+25B2 and U+25BC at `NOTE_SIZE`, greyed (`lt_ext_set_dim`),
right of the value arrows at x 584, 32 wide (on Characters at x 618, 20 wide, right of the
swatches): the up mark beside the first slot while rows above are out of view, the down mark
beside the last scrolling slot while rows below are (`addMark`, `markShow`). Arimo has neither
glyph; the Japanese font's subset carries them (they are in `font_corpus/en.txt`, so
`tools/subset_font_ja.py` keeps them and `font_coverage` checks them). Their pointer roles are
`LT_POINTER_UP` and `LT_POINTER_DOWN`: a click or a tap is an Up or Down press on the cursor's
row. Characters' swatches follow their rows' masks and places (`charactersRefresh`). The tests
read the window through `ui_settings_page_scroll` (rows shown by the rule, the offset, the rows in
view), `ui_settings_page_marks` and `ui_settings_row_shown` (shown by the rule, in view or not),
so a test can tell a row hidden by its rule from one scrolled out of view.

### Values and saving

A left or right press on a value calls its setter at once: `ico_video_set`, the `ico_opt_set_*`
options, the live binding table, the game's own variables (`NonLinearCameraMove` for the language,
`systemStatus[0]` and `gsResetFunc` for the video mode, `optionScreenMode`, `optionControlType`
(from `[gameplay] hold_type`: `applyHoldType`, also at `ui_settings_install`),
`girlControlMode`, `iosPadActRequestEnable`, the brightness step `systemStatus[11]`)
(`port/ui/settings.h`, header comment; `port/ui/settings.c` (`ui_settings_step`)). The game's own
settings are written by the game's saves, never into `config.toml`, except Hold type, which
`config.toml` keeps (the card's value is written but not read back). A row that cannot step now
(the video mode from the pause menu, the resolution under the CRT filter, a pack row with no pack
installed) shows its value and ignores the press (`canStep`).

Holding Left or Right on a value row keeps stepping it (issue 202; `port/ui/settings_step.c`,
`settings_step.h`). `settingsProc` hands the tracker `pad[0].now` (not the game's `rep` word,
which fires every tick once past its delay, is never filled by the test fixture and is not set by
the stick's d-pad emulation, `lt_analog2Pad`): after `UI_STEP_REPEAT_DELAY` (15) ticks on the same
row and direction, and then every `UI_STEP_REPEAT_EVERY` (3), `ui__step_repeat` answers a
synthetic Left or Right bit that goes into a local step word beside `flags`, so the cursor moves,
Back and the page handlers never repeat. Only `ui__step_repeats` rows repeat (the four colour
rows, CRT strength, Upscaling sharpness, Motion blur strength, Volume, Music, Effects, Voice, the game's
Brightness, Pit time, Mouse sensitivity and Mouse camera speed: all held at both ends); the
enumerations that wrap step once a press. A repeat that leaves the value text as it was (held at
an end) plays no sound; each repeat logs `settings: held step` (the first 8, then every 100th).
L1 and R1 move the four Picture colour rows by `ICO_TONE_STEP_COARSE` (10), held at 1 and 100
(`ui__tone_step`); L1/R1 are used elsewhere only by the gallery and Characters' Switch, pages that
have no colour row.

What changed is written when a page is left (`leaveTo`), before an action that leaves the menu,
and on quit: `ui_settings_save` writes `[video]` through `ico_video_save`, the bindings through
`ico_input_write_bindings`, the rest through `ico_config_save`; `ui_settings_save_on_quit` also
catches setters outside the pages (`port/ui/settings.c` (`ui_settings_save`,
`ui_settings_save_on_quit`)). [CONFIG.md](CONFIG.md) has the file.

### Adding a row

A new option row needs:

1. a `UiSettingsOpt` value in `port/ui/settings.h`; a row with a value to step goes between
   `UI_OPT_PRESET` and `UI_OPT_DEVELOPER`, the range `steppable` treats as stepped
   (`port/ui/settings.c` (`steppable`));
2. its option and its label string in the page's tables in `build`, at the place it shows; each
   page's options, strings (and on Main and Controls, links) are parallel arrays the
   `_Static_assert`s keep in step, and a page holds at most `MAX_ROWS` rows; `addOption` builds
   them and `layoutPage` places the shown ones in the window ([The window](#the-window)): a page
   that grows past the window's slots scrolls, and a table longer than the slots gets the two
   marks;
3. its value text in `rawValue` and its setter in `ui_settings_step`, plus a case in `optShown`
   when it is not always shown and in `canStep` when it cannot always step;
4. a `UI_STR_OPT_*` id in `port/ui/strings.h` and its text in each of the eleven tables,
   `strings_en.c`, `strings_fr.c`, `strings_de.c`, `strings_it.c`, `strings_es.c`,
   `strings_ja.c`, `strings_ko.c`, `strings_zh.c` and the three community tables
   `strings_pt_br.c`, `strings_ru_bobttz.c` and `strings_ru_cobra838.c` (NULL there for a row
   newer than the translation: English at run time) (`strings_complete` fails on a missing
   entry, which would fall back to English without a word); a new CJK character needs
   `tools/subset_font_ja.py`, `_ko.py` and `_zh.py` run (the `font_subset_*` ctests);
5. for a config key, the key in its owner's module ([CONFIG.md](CONFIG.md#adding-a-key)).

A row of a journey's difficulty is not a config key: it is a row of the record
(`port/game/difficulty.h` `IcoDiffRow`, CORE's), an entry in `kRowOpt` and in one of Customize's page
tables in `port/ui/settings_difficulty.c` (its value text in `ui__diff_text`, its note in
`ui__diff_note`, a greying rule in `ui__diff_dimmed`); `settings.c` routes `rawValue`,
`ui_settings_step`, `optShown`, `steppable` and the note to those before its own cases, and builds
the four pages from `ui__diff_page`. Its tests go in `port/ui/test/settings_difficulty_test.c`.

The `settings` test holds each page's rows as fixed lists (`port/ui/test/settings_test.c`
(`testBuild`)), which gain the row; new cases go in `port/ui/test/settings_extra_test.c` (ctest
`settings_extra`, with `checkPageFits` for the page's window: the rows in view exactly one slot
each, at most the window's slots, Back in view and last, the last box inside the 226 lines, every
row the rule shows in view on a page that fits, the marks shown exactly while rows are out of view
that way); `settings_render` draws the page and
`font_coverage` checks the label's characters.

### Back

`settingsProc` runs a page each [Main tick](ARCHITECTURE.md#terms): it sets the menu language
(`ui_settings_apply_language`), refreshes the values, waits for the fade, then handles the pad.
`PAD_BACK` (Triangle or Circle; Triangle or Cross on the Japanese disc) goes to the page's parent, or to the layout the menu was entered from, with
the cursor on the row that led there, saving first (`port/ui/settings.c` (`PAD_BACK`,
`settingsProc`, `leaveTo`); `ico2/common/src/layout_action.c` (`la_host_leave`)).

### The version row

`main_host.c` hands the package label (`ICO_VERSION_LABEL`, set by CMake from the release label)
to `ui_settings_set_version` before the pages are built; `addVersion` puts it small and greyed in
the Main page's top-right corner, right-aligned to x 620 above the header, not selectable and not
in the strings table. A development build's empty label shows nothing (`port/platform/main_host.c`
(`host_main`); `port/ui/settings.c` (`addVersion`, `VERSION_X`, `VERSION_SIZE`);
`port/ui/settings.h` (`ui_settings_set_version`, `ui_settings_version_row`)).

### The New Game and Quit screens

After the game's vibration choice, `la_vibe_select` switches to the port's New Game screen
(`port/ui/settings_newgame.c`): Difficulty at y 46 (a stepped value between two arrows: Easy, Normal,
Hard, and Custom while a customized draft is kept aside), Customize (a link) at 70, a centred Start
row at 100 and the cursor row's note at 182 (30 lines, its bottom at 212). Up and Down go
Difficulty, Customize, Start and round. Mirror mode and New Game+ are Customize's rows, for every
difficulty: their choices (`s_mirrorChoice`, `s_ngpChoice`) stay in `settings_newgame.c`, reset on
entering the screen (Mirror mode Off, New Game+ On from a finished save and Off otherwise) and
applied at Start, and are no rows of the draft, so stepping them leaves its mode and stepping
Difficulty (`ui__diff_step_mode` copies the draft's rows only) leaves them. The cursor
starts on Difficulty at Normal; a cleared save's New Game+ (`gFlagGameClear` set while that save's
record, with a journey, is in force) starts from that save's rows, copied before
`ico_opt_mirror_reset` puts Normal in force and kept while the player goes back to the vibration
screen and here again. On the North American disc and the 2001 discs, whose game never sets
`gFlagGameClear`, the title clears a journey's flag (`ui__newgame_title`, from
`ui_settings_title_mask`; `newgame: the title: New Game+ off (<disc id>)`), so the screen there
always starts Off, and the choice is kept per save slot in `config.toml`'s `[new_game_plus]`
([CONFIG.md](CONFIG.md#new_game_plus)). Left and Right on Difficulty step the mode: a preset replaces the draft's rows,
and a Custom draft is kept aside, so stepping back to Custom restores it (`ui__diff_step_mode`). The
left stick (and the keys and touch stick bound to it) steps it too: the screen's proc runs the game's
d-pad emulation (`lt_analog2Pad`) before it reads the pad word, as `settingsProc` does (the game's own
call is in `default_item_select`, after the proc); one step a push, held or not, as the Settings rows
that wrap (`newgame: Difficulty stepped by the stick (N)`, the first 8 then every 100th). Cross on
Customize opens [Customize](#customize-the-new-game-drafts-pages) on its first row; its Back returns with
the cursor on Customize. Cross on Difficulty moves the cursor to Customize; Cross on Start, or the Start button on any row, confirms: `ico_difficulty_begin` makes the
draft the journey's (a new journey id, its counts 0), then the run's mirror mode and `gFlagGameClear` are
set from Customize's two choices and `la_host_new_game_go` starts the game as the vibration screen did. The notes: the mode's
(`UI_STR_DIFF_*_NOTE`) on Difficulty, `UI_STR_DIFF_CUSTOMIZE_NOTE` on Customize,
`UI_STR_NEWGAME_START_SCREEN` on Start; `UI_STR_MIRROR_SCREEN` and `UI_STR_NEWGAME_PLUS_SCREEN` are
Customize's two rows' notes.
The title's lettering is left alone on the screen (the game's own title animation has taken it away by
the vibration screen; `ui_settings_covers_title` does not count the screen, which is not a page). The
rows are port props, so the mouse and touch take them with no extra code; there a hover moves nothing
and a click does (`ui_mouse.c`), a click on Difficulty's arrows is Left or Right and on its value Right.
Triangle goes back to the vibration screen. Log lines: `newgame: the screen opened: Difficulty <mode>
(<the preset|the cleared save's rows, journey <id>>), New Game+ <on|off>`, `newgame: Difficulty <Mode>
(was <Mode>...)`, `newgame: Customize opened on Difficulty <mode>`, `newgame: back from Customize:
Difficulty <mode>`, `newgame: Customize: <Mirror mode|New Game+> <on|off> (Difficulty stays <mode>)`
(the first 8 then every 100th), `newgame: start: Difficulty <mode>, Mirror mode <on|off>, New Game+ <on|off>`, then
the record's own `difficulty: <Mode> in force (a New Game; ...)` (`port/ui/settings.h`
(`ui_new_game_screen_enter`, `ui_new_game_screen_difficulty`, `ui_new_game_screen_customize`,
`ui_new_game_screen_draft`); `ico2/common/src/layout_action.c` (`la_host_new_game_screen`,
`la_host_new_game_go`)).

Cross on the title's Quit row opens "Quit to desktop?" with Yes and No, the cursor on No. Yes writes
what is pending and calls the quit handler: the [window build](ARCHITECTURE.md#terms)'s posts
`SDL_EVENT_QUIT`, so the run ends the way closing the window ends it; with no handler (the
[headless build](ARCHITECTURE.md#terms)) it calls `exit(0)` (`port/ui/settings.h`
(`ui_settings_set_quit_handler`); `port/ui/settings.c` (`requestQuit`); `port/ui/ui_host.c`
(`hostQuit`)).

### Hosts

The menu knows nothing of the platform; the window host installs what the pages ask: the window
mode query, the anti-aliasing list and block, the texture and model pack counts, the touch query,
the touch editor's host (`UiTouchEditHost`), the Quit word, the Graphics driver host (`UiGpuDriverHost`), the renderer names (`ui_settings_set_backend_names`, filled from `rhi_backend_name` in `ico_window_open`, so port/ui never links the RHI), the graphics card names (`ui_settings_set_adapter_names(names, n, current, automatic)`: the suitable entries of `rhi_adapter_list`, the card running and the one Automatic picks, copied; `port/platform/window_switch.c` (`installAdapters`) at the start and after every switch), the Graphics page's Apply host (`UiGraphicsHost`, below), the Steam handler, the texture export host (`UiTextureExportHost`, below), the backup host (`UiBackupHost`, below), the Save states host (`UiStatesHost`, below), the models
handler, the Characters host (the model viewer's panel) (`port/ui/settings.h`
(`ui_settings_set_*`)). A page whose host is missing hides its row.

### Graphics > Apply

`UiGraphicsHost` (`port/ui/settings.h`) is set by `port/platform/window_switch.c`
(`ico_window_switch_install`): `running()` names the backend running as the config names it,
`runningAdapter()` (may be NULL) the card it runs on, `switchBegin(name, adapter, why)` asks for a
switch to name on the card adapter (`""` automatic; `UI_GFX_WHY_APPLY`, `_REVERT`, `_TIMEOUT`) and answers
`UI_GFX_SWITCH_PENDING` (then `switchPoll()` is asked every frame and every vsync until it is not),
`_DONE`, `_FAILED` (the name did not start, the backend that ran is back) or `_REFUSED`; `kept()` is
Keep, which the window logs; `automatic()` (may be NULL) names the backend Automatic started this
run (its fallback or a restart's), NULL for Vulkan or a start the player chose. The rows' values
and the switch are `port/ui/settings_graphics.c` (`settings_graphics.h`, the `ui__gfx_*` calls
`port/ui/settings.c` makes); the page's state is its `s_gfx`: idle, applying, countdown,
reverting.

- Cross on Apply records the backend and card running and asks for the rows' (`ui__gfx_apply`:
  the Graphics API value's backend, or the one running when only the card differs, and the
  Graphics card value as written, `""` for Automatic); the rows' values move to `s_gfx.trial` and
  `s_gfx.trialAdapter` and `video.backend` and `video.adapter` hold the values the page found
  until Keep, so every save in between (`ui_settings_save`, the close button's
  `ui_settings_save_on_quit`, any `ico_config_save`) writes those; the rows show the trials while
  applying and in the countdown (`backendValue`, `ui__gfx_adapter_value`). While a switch is
  under way the page takes no input (`gfxProc`).
- Done: the countdown, `UI_GFX_KEEP_SECONDS` (10) times the popups' vsync rate
  (`ui_popup_vsync_hz`), counted by `ui_settings_vsync` (`ui_host_vsync` calls it after
  `ui_popup_vsync`); the cursor goes to Revert (`gfxRefresh`), so a second Cross meant for Apply
  goes back. Keep and Revert share one note, `UI_STR_GRAPHICS_KEEP_ASK` with one `%d`, the
  seconds left rounded up, written each refresh (`gfxNote`, outside `setNote`'s cache).
- A long switch: when the host's `switchSeconds()` (the window's `hostSwitchSeconds`, the time
  of the switch Apply asked for: the device's start and its shaders) is over
  `UI_GFX_KEEP_LONG_SWITCH_SECONDS` (10, `settings.h`), the countdown does not count until the
  first button on the page (`gfxProc` calls `ui__gfx_input` with any flags; `ui__gfx_waiting`)
  or the first tap on the touch screen anywhere, on a control, a row or neither
  (`ui__gfx_vsync` sees `ico_pointer_touch_downs()`, `port/input/pointer.h`, change from the
  count it took when the wait began; a phone player may have nothing else to press);
  the note is then `UI_STR_GRAPHICS_KEEP_WAIT` (one `%d`, `UI_GFX_KEEP_SECONDS`). A player who
  waited minutes for OpenGL's shaders on a slow driver may not be watching when they end, and a
  timed-out switch back costs another start of the old renderer; a picture that never came is
  still left by any button and the 10 s. The log says `settings: the keep countdown waits for the
  first button (the switch took 200.4 s, over 10 s)` and, at the button, `settings: the keep
  countdown starts (10 s; the first button after a switch of 200.4 s)` (`a tap on the touch
  screen` for a tap). A host without
  `switchSeconds` (NULL) counts at once.
- An rc build's remote (`graphics-api`, [ANDROID_REMOTE.md](ANDROID_REMOTE.md#the-commands)):
  `ui_settings_graphics_remote` (`settings.h`) sets the row and chooses Apply as the page does
  (refused while a switch runs, for a name the build lacks and for the renderer running, the
  setting then untouched), or Keep or Revert in the countdown;
  `ui_settings_graphics_remote_state` says pending, on trial or done. The line is `settings:
  Graphics API set to <name> (the remote)`.
- Keep: the trials into `video.backend` and `video.adapter` and `s_dirtyConfig` (written on
  leaving), the host's `kept()`.
- Revert, Circle (`PAD_BACK`) or 0: `video.backend` and `video.adapter` back to the values the
  page found (`gfxEntry`: taken at the first step or Apply after the page is entered),
  `switchBegin` with the backend and the card that ran (the card by its name).
- Failed: a popup, `UI_STR_GRAPHICS_FAILED` with two `%s` (the backend that did not start, the
  one kept, by their proper names), or `UI_STR_GRAPHICS_ADAPTER_FAILED` (the card that did not
  start, the one kept) when only the card changed; after Apply the two keys keep the values the
  page found, as Revert puts them back, so the file names a renderer and card that start.
  Refused: nothing, the trials back in the keys.

ctest `settings_extra` (`testGraphicsApply`); `settings_adapter` (`settings_adapter_test.c`: the
Graphics card row, its link, Apply, Keep, Revert and a card that did not start, and the
countdown after a long switch).

### Extras > Export textures

`UiTextureExportHost` (`port/ui/settings.h`) is set by `port/platform/window_host.c` in
`ico_window_open` (`s_texExportHost`: `begin` and `cancel` are `texpack_export_begin` and
`texpack_export_cancel`, `poll` is `tex_export_poll`, which copies `texpack_export_poll`'s state,
`done`, `total` and `written` and writes `dir` as `textures/<pack_serial>/dumps`, the folder as the
player reads it; the states are asserted equal, `UI_TEXEXPORT_*` = `TEXPACK_EXPORT_*`) and cleared
in `ico_window_close`, which then calls `texpack_export_shutdown` before `rd_shutdown`;
`main_host.c` also registers `texpack_export_shutdown` with `at_shutdown` after
`texpack_shutdown`, so the worker joins before the pack closes ([PACKS.md](PACKS.md)). The headless
build installs no host, so the row stays hidden there and in the UI tests without a fake.

- The row shows from the title only (`optShown`), after Add to Steam and Add to the applications menu; its note is
  `UI_STR_EXPORT_TEXTURES_NOTE`. Dump textures does not hide it (the same names, a file already
  there is kept).
- Cross (`texExportPress`): while the host's state is `UI_TEXEXPORT_RUNNING`, `cancel()` (log
  `extras: export textures: stop asked at D of T`); otherwise `begin()`: 0 sets
  `s_texExportPending` (log `extras: export textures: started`), -1 shows the failed popup at once
  (log `extras: export textures: could not start`; the core logs its reason).
- Each refresh (`refreshPage`) polls the host: running, the label is `UI_STR_EXPORT_TEXTURES_STOP`
  and the note `UI_STR_EXPORT_TEXTURES_PROGRESS` (two `%d`: done, total), written by
  `texExportNote` outside `setNote`'s cache, as `gfxNote`; else `UI_STR_EXTRAS_EXPORT_TEXTURES` and
  the note.
- The end (`texExportEnd`, from `ui_settings_vsync`, so on any screen, the menu left or a game
  started): pending and the state DONE, STOPPED or FAILED clears pending, logs `extras: export
  textures ended: state S, D of T, W written` and pushes `UI_STR_EXPORT_TEXTURES_DONE` with
  `_DONE_BODY` (`%d` the files written, `%s` the folder), `_STOPPED` with `_STOPPED_BODY` (`%d`
  written) or `_FAILED` with `_FAILED_BODY` (`%s` the folder).
- The bodies and the progress are filled by `fmtText`, which copies a table string's `%d` and
  `%s` in without handing the table to printf and falls back to the English string when a
  translation's conversions are not the expected ones (`strings_complete` already requires them
  equal).

ctest `settings_extra` (`testExportTextures`, a fake host), `settings_extras` (the rows hidden
without a host and on the pause menu).

### Extras > Back up your data and Restore from a backup

`UiBackupHost` (`port/ui/settings.h`) is set by `port/platform/backup_host.c`
(`ico_backup_host_install`, from `main_host.c` `setup_states` with the Save states host; not on
iOS) and drives [the backup](PLATFORM.md#backups) behind the two rows. The rows show from the
title only, after Export textures (`optShown`: `onTitle() && ui__backup_hosted()`). Their words,
Cross and the popups are `port/ui/settings_backup.c` (`settings_backup.h`, the `ui__backup_*`
calls `settings.c` makes in `refreshPage`, the Cross case and `ui_settings_vsync`). The host's
`begin`, `proceed` and `cancel` only set its state; `pump()`, called once a vsync from
`ui_settings_vsync` (the window's per-vsync step, outside the game's fibers, as SDL's dialogs
require), opens the dialog, starts the work and ends the run; `poll()` fills a `UiBackupStatus`
(`job`, `state`: `UI_BACKUP_IDLE`, `_CHOOSING`, `_WORKING`, `_ASK`, `_DONE`, `_FAILED`,
`_CANCELLED`; `done`, `total`, `why`: `UI_BACKUP_WHY_*`; `restarts`; and for `_ASK` the backup's
`version`, `date`, `discs` and `otherDisc`).

- Back up your data (`UI_STR_EXTRAS_BACKUP`, note `UI_STR_BACKUP_NOTE`): Cross calls
  `begin(UI_BACKUP_JOB_SAVE)` (log `extras: back up your data: started`); the note is
  `UI_STR_BACKUP_CHOOSING` while the dialog is open and `UI_STR_BACKUP_PROGRESS` (two `%d`, done
  and total) while the zip is written, written outside `setNote`'s cache (`liveNoteText`).
- Restore from a backup (`UI_STR_EXTRAS_RESTORE`, note `UI_STR_RESTORE_NOTE`): the first Cross
  asks nothing of the host: the popup `UI_STR_RESTORE_CONFIRM_TITLE` with `_CONFIRM_BODY` (what is
  replaced, the restart) and the label `UI_STR_RESTORE_AGAIN`; a second Cross within
  `RESTORE_CONFIRM_SECONDS` (8) calls `begin(UI_BACKUP_JOB_RESTORE)`; the first press ends when
  the cursor leaves the row (the row's refresh with the cursor elsewhere) or the time runs out.
  The note is `UI_STR_RESTORE_CHOOSING`, then `UI_STR_RESTORE_READING`. When the host has read
  the backup (`_ASK`), `ui__backup_vsync` shows `UI_STR_RESTORE_ASK_TITLE` once with the lines
  `UI_STR_RESTORE_VERSION`, `_SAVED`, `_DISCS` (one `%s` each), `_OTHER_DISC` when another disc
  made it, `_PRESS`; the label is `UI_STR_RESTORE_THIS` and the note `UI_STR_RESTORE_ASK_NOTE`
  (the version). Cross calls `proceed()` (the progress `UI_STR_RESTORE_PROGRESS`); the cursor
  leaving the row, or `RESTORE_ASK_SECONDS` (60), calls `cancel()` (log `extras: restore from a
  backup: not restored (<why>)`).
- The end (from `ui_settings_vsync`, on any screen, once): `_DONE` pushes `UI_STR_BACKUP_DONE`
  with `_DONE_BODY` (`%d` files, `%s` the file's name), or for a restore `UI_STR_RESTORE_DONE`
  with `_DONE_RESTART` or `_DONE_CLOSE` (the host's `restarts`); `_FAILED` pushes
  `UI_STR_BACKUP_FAILED` or `UI_STR_RESTORE_FAILED` with the reason `UI_STR_BACKUP_WHY_*`; a
  closed dialog (`_CANCELLED`) pushes nothing. Log `extras: <row> ended: state S, D of T files,
  reason R`. While a job is under way (and after a restore is done, until the run ends) Cross on
  either row asks nothing (`NEGATIVE_SE`).
- The bodies go through `fmtText` (`ui__settings_fmt`).

ctest `settings_backup` (`settings_backup_test.c`, a fake host; `_jpn`, `_kor`, `_cn`: the rows on
those discs' numbers and confirm button), `settings_extras` and `settings_extra` (the page's
eleven rows, the backup rows hidden without a host).

## Strings and languages

Every word the port draws is a `UiStrId` into one table per language, `strings_en.c`, `fr`, `de`,
`it`, `es`, `ja`, `ko` and `zh`, `UI_LANG_COUNT` tables of `UI_STR_COUNT` UTF-8 entries written with designated
initialisers; the tables also hold the game's own menu words (`UI_STR_MT_*`) as each disc's sheets
letter them (`port/ui/strings.h`, header comment). `ui_str` answers in the current language and
falls back to English for a missing entry (`port/ui/strings.c` (`ui_str_in`)); ctest
`strings_complete` fails on a missing or empty entry, and on an entry whose printf conversions are
not the English one's, so the fallback never shows (`port/ui/test/strings_complete_test.c`); a
community translation's table is the exception ([Community translations](#community-translations)).
Every table names the languages in their own words (English, Français, Deutsch, Italiano, Español,
日本語, 한국어, 繁體中文, Русский (bob-ttz), Русский (cobra838), Português (Brasil) (ichagas7)), so a player finds theirs whatever the menus are in.

The first five languages, `UI_LANG_PAL_COUNT`, are the European disc's, in the order of the game's
language numbers; Japanese (`UI_LANG_JA`), Korean (`UI_LANG_KO`) and Traditional Chinese (`UI_LANG_ZH`) are the
port's own text, the Japanese, Korean and Asian discs' words being their sheets. The current language is set by `ui_settings_apply_language`, which every screen of the
port calls before it draws its words (`settingsProc`, `ui_host.c`'s sync, photo mode, the model
viewer, the New Game and Quit screens, the pause menu's lines; also `select_disc`, since on
Android the UI is up before the disc is chosen): the language of the rule below
(`ui_set_language`) and the sheet language (`ui_set_sheet_language`: the disc's region row's
`menu_sheet`, `UI_SHEET_JA` on the Japanese disc, `UI_SHEET_KO` on the Korean one and `UI_SHEET_ZH` on the Asian one, else, -1,
the game's own language; `port/core/region.h` (`IcoRegionInfo`)) (`port/ui/settings.h` (`ui_settings_apply_language`);
`port/ui/ui_host.c` (`sync`); `port/platform/main_host.c` (`select_disc`)). The game's own
language is `NonLinearCameraMove`, 2..6 after the boot on the European disc (English, French,
German, Italian, Spanish), mapped by `ui_lang_from_game`; the Language row changes it, so the
menus follow at once while the menu language is Auto, and writes `[game] language`
(`port/config/sysconf.h` (`ico_sysconf_set_language`)). The Japanese disc has no game language:
the row lists the disc's own language and the community translations there and the port never
writes the word (`ui__game_language` is -1, `port/ui/settings_language.c`); `Main` sets it
from `ico_boot_language`, which gives 0 on that disc (`port/config/sysconf.c`), so it stays 0.

The menu language, `[ui] language` (`auto`, `en`, `fr`, `de`, `it`, `es`, `ja`, `ko`, `zh`,
`ru-bobttz`, `ru-cobra838` or `pt-br`;
`port/game/options.h` (`ico_opt_ui_language`)), is resolved by `ui_settings_resolve_language`: a
chosen language wins on every disc; `auto`, the default, follows the disc: the language its region
row names (`IcoRegionInfo.ui_lang_default`: `UI_LANG_JA` on the Japanese disc, `UI_LANG_KO` on the
Korean one, `UI_LANG_ZH` on the Asian one), else the game's own language on a disc whose game picks one
(`IcoRegionInfo.has_game_language`, the European disc, whose row names none, -1), else English.
The two region fields are plain numbers (`port/core` does not include `port/ui`'s headers);
`strings_complete` holds every row's to the `UiLang` and sheet ids. The host's system language is not consulted
(`port/ui/ui_lang.h`; the rule over its inputs is `ui_lang_resolve`, which `strings_complete`
tests).

The sheet language is kept apart from the port text's: the language of the sheets the game's
menus show, one of the European disc's five, `UI_SHEET_JA` (the Japanese disc's sheets) or
`UI_SHEET_KO` (the Korean disc's) or `UI_SHEET_ZH` (the Asian disc's; `UI_LANG_SHEET_COUNT` in all, 8; `UI_SHEET_JA_TITLE`, the Japanese title's geometry, is 8 too, not a sheet language). The look of the port's text in the sheets' style and the game's
menu words follow it whatever the port's text is in; until `ui_set_sheet_language` is called it
follows the port's language while that is a European one, else English (`port/ui/strings.h`
(`ui_set_sheet_language`, `ui_sheet_language`)).

Four strings name the running disc's pack folder, its PCSX2 serial (SCES-50760, SCPS-11003): the
texture and model pack notes and the two dump notes. Their entries are printf formats with one
`%s`; `ui_str_serial` writes one in the current language with the selected region's
`pack_serial` (`port/core/region.h`), and `ui_str_takes_serial` names the four
(`port/ui/strings.c`); the Settings notes are written through it (`port/ui/settings.c`
(`noteText`, `setNote`)).

The Japanese text has no spaces to break at. The notes' wrap (`port/ui/settings.c` (`wrapText`))
and a popup body wider than the panel (`port/ui/popup.c` (`wrapWide`)) also break between two
characters where `ui_break_before` allows: a wide character on either side (`ui_wide_char`: the CJK
blocks and the fullwidth forms), never before closing punctuation, the prolonged sound mark, the
middle dot, the ellipsis, a sound or iteration mark or a small kana, never after an opening
bracket (`port/ui/strings.h` (`ui_break_before`)). Latin text breaks at its spaces only, as
before: two Latin characters never give a break, so the European languages' lines are unchanged.

Korean is written with spaces between its words and breaks at them as Latin text does: Hangul
(`ui_hangul_char`: the jamo, the compatibility and extended jamo, the syllables) is not a wide
character, so `ui_break_before` gives no place between two Hangul characters. A Korean word alone
wider than the line breaks between two of its syllables, the only place the wrappers break inside
a word (`wrapText`'s and `wrapWide`'s `lastInWord`); a popup's text breaks at a space after a
Hangul character, the space becoming the line break (`port/ui/popup.c` (`wrapWide`)), and its
Latin lines are kept as written unless one is wider than the panel ([Popups](#popups)). The achievements' popup wrap counts a Hangul character two
columns, as a wide one (`port/game/achievements.c` (`columns`)). `strings_complete` holds the
rules; `ui_test` holds a Korean popup body and a 40-syllable word to the panel's width.

The Japanese table (`strings_ja.c`) takes the Japanese disc's own word wherever its menu sheets
letter one for the same thing (`Tex_menu01/option.tm2`, `title.tm2`, `mc01.tm2`, `mc02.tm2`,
`mc04.tm2`): はじめから and つづきから, オプション, もどる, キーコンフィグ, 手つなぎ設定,
バイブレーション, ノイズレベル (the film effect, photo mode's too), 明るさ調整, プレイ人数,
こうげき, おりる, てをつなぐ／よぶ, 決定, ゲーム終了, and the memory card messages' wording; the
port's rows for the same settings use the same words, and every "back" a button or prompt names
is もどる. Otherwise it is a console menu's register: nouns for rows, the katakana loanwords
Japanese games use, the sticks as 左スティック and 右スティック, the PlayStation buttons as
○ボタン, ×ボタン, □ボタン and △ボタン in sentences and the bare marks on buttons and prompts,
and full-width brackets with no space before them. A popup title is best one line, so the titles
are short. The disc's save screen names no places (it shows the stage number), so the area names
(`UI_STR_MT_LOC_*`) are the port's own.

The Korean table (`strings_ko.c`) does the same with the Korean disc's sheets, which are lettered
in Hangul (the same `Tex_menu01` members, decoded from SCPS-56001's archive): 새로 시작하기 and
불러오기 (title), 옵션 and 게임으로 (the pause menu's back), 게임으로 돌아감 and 게임을 종료함,
조작 설정 (the button configuration), 잡기 설정 (the hold type), 진동 기능 with 켜기 and 끄기,
노이즈레벨, 음향, 스테레오 and 모노, 밝기 조정, 플레이어 수 with 1명 and 2명, 점프, 공격, 액션, 놓기,
손 잡기/부르기, 줌, 기본설정으로, 결정 (confirm), 네 and 아니오, the memory card messages with
their line breaks (메모리 카드(PS2)가 / 꽂혀 있지 않습니다, 저장하시겠습니까?, 액세스 중) and the
stage sheet's place names (낡은 다리, 광차 1, 정문, 서쪽 우상의 계단, 모래사장). Its own rows are
in the polite register the sheets use (…하시겠습니까?, …해 주십시오, 합니다 in the notes), the
achievements' descriptions as goals in the plain present (…에 도착한다.), the
PlayStation buttons the bare marks as in the Japanese table, the sticks 왼쪽 스틱 and 오른쪽
스틱, and ASCII brackets and colons with the spacing Korean takes. Every "back" a button or
prompt names is 돌아가기. A placeholder takes a noun after it (`%s 폴더를`), so no particle
depends on the serial's last sound.

The Chinese table (`strings_zh.c`, Traditional Chinese as written in Taiwan) does the same with
the Asian disc's sheets (`Tex_menu01`, decoded from SCPS-55001's archive; the numerals, SLOT 1 and
2, L1 to R2 and the button glyphs are kept as on the Japanese sheets, and a Japanese よろしいですか?
is left on the memory card sheet, which the port does not draw): 選項 (Options), 返回 (back),
按鈕設定 (the button configuration), 牽手設定 (the hold type), 聲音, 立體聲 and 單聲道, 調整明暗度
with 用方向按鈕調整明暗度, 跳躍, 攻擊, 行動, 手放開, 牽手 / 呼喚, 焦點 (zoom), 回到預設, 暗淡 and 明亮,
決定 (confirm), 是 and 否, 震動功能 with 開 and 關, 重新開始 and 途中開始 (the title), 遊玩人數 with 1人
and 2人, 回到遊戲 and 遊戲終了 (the pause menu's other rows), the memory card messages with their line
breaks (記憶卡(PS2專用) / 並未插在主機上, 您要保存嗎?, 存取中, 資料保存失敗) and the stage sheet's place
names (舊橋, 臺車 1, 正門, 西方偶像階梯, 沙灘). Its own rows are in the plain formal register the
sheets use (您…嗎?, 請…), the achievements' descriptions as goals (抵達…。), the PlayStation buttons
the bare marks as in the Japanese table, and ASCII brackets for the disc's own words but fullwidth
punctuation (，。？！：) in the port's sentences, which break between any two ideographs and never
before the closing marks, as the Japanese text does (`ui_break_before`). Ico and Yorda stay in
Latin letters, as the sheets never spell them. The language is named 繁體中文 in every table.

### Community translations

A community translation ([TRANSLATING.md](../TRANSLATING.md)) is a table past the eight complete ones:
`UI_LANG_COMMUNITY_FIRST` (= `UI_LANG_COUNT`) to `UI_LANG_TABLES`, today `UI_LANG_RU_BOBTTZ`
(`port/ui/strings_ru_bobttz.c`, converted once by hand from bob-ttz's CSV) and
`UI_LANG_RU_COBRA838` (`port/ui/strings_ru_cobra838.c`, converted once from the complete
`strings_ru.c` of cobra838's pull request 180: his rows left in English, the ids newer than his
table, the one whose English changed since, the two notes over 255 bytes, a note that says
something else than the English and his Korean and Chinese names, which every table gives in their
own script, are NULL; his pit-time values were dropped when the row became seconds) and
`UI_LANG_PT_BR` (`port/ui/strings_pt_br.c`, converted once from Igor Chagas's CSV, issue 157: his
empty rows, the rows the same as the English, the ids newer than his CSV, the one whose English
changed since, three notes whose second half his spreadsheet lost, three rows without the
English's `%s`, and six notes over two lines are NULL; where his sheet split a note at the
English's `;` the two halves are joined; then 62 rows taken from cobra838's copy of the same
table in PR 180, each marked `/* [cobra838] */`: 7 corrections (the Shadow's "Sombra", the
leading space `UI_STR_AA_UNAVAILABLE` is appended with, the mouse range's "Total", Full pixel's
name, the water note's value name, the full stop of the AA note, "nativo" for the device's own
driver) and 55 fills (colours, CRT values, hold type, the graphics card and API rows, the driver
messages, two of the three half notes and one of the `%s` rows whole); 569 of 707 translated, 138
NULL). Its table names every
`UiStrId` but leaves NULL the ids it has not translated: the CSV's empty rows (the language,
disc and button names, the units, the test popup, the digit and letter tiles), the ids newer than
the CSV, a row whose English changed after the translation and the notes longer than a note's two
lines and 255 bytes ([TRANSLATING.md](../TRANSLATING.md#what-the-maintainer-checks)); those are
English at run time (`ui_str_in`). `strings_complete` holds such a table to its own rule: every
entry it has non-empty with the English one's conversions, at least half translated, its name in
every table. The tests that hold every table to a word of its own (the notes' fit aside, which
`settings` checks for it too) walk the first `UI_LANG_COUNT`; `font_coverage` and `font_audit`
walk every table and its subtitles.

The Menu language row offers the community translations after the eight (`[ui] language`
`ru-bobttz`, `ru-cobra838`, `pt-br`), and its Auto resolves to the one in force on any disc, before
the disc's own language (`port/ui/ui_lang.h` (`ui_settings_text_language`): the Language row's
community entry, `[game] text_language`; in force on the six discs without a game language of
their own whenever set, whatever their language word holds, and on the European disc with the
game in English). The Language row shows on every disc (`port/ui/settings_language.c`): on the
European disc the game's five languages then the three translations; on the others the disc's own
language, named in its own words as the Menu language row names it (English, 日本語, 한국어,
繁體中文), then the three translations. There a step writes `[game] text_language` only, never the
game's language word or `[game] language`; one key for every disc, so a translation chosen on one
disc is in force on the others too. Two languages are then apart: the Language row's
translation (the subtitles, the game data stays the disc's) and the Menu language (every menu word).
While a translation is in force `ui_settings_apply_language` sets the menu words' language to the
Menu language (`ui_set_menu_words_language(ui_get_language())`; Auto is the translation itself),
so the game's menu words over the sheets (New Game, Continue, the save tiles' words) are
that language's `UI_STR_MT_*` strings, as the port's rows beside them are, with the English
sheet's geometry: an item's strip carries its string language (`textLang`) apart from its sheet
language (`lang`, which picks the em, width, anchor and halo), is hashed with `textLang` when the
two differ so the five sheets' own strips stay byte for byte, and its draw key is made from the
words it draws (`port/ui/menu_font.c` (`rasterItem`, `itemStrip`, `ui_menu_word_draw`); cobra838's
fix on PR 180). `ui_menu_words_language` gives the words' language over any sheet language while
one is set; which discs' sheets get the words at all is `port/ui/menu_text.c`'s
(`ui_menu_text_applies`: the European disc's table, and every other disc's own table while a
translation is in force ([The game's own menu words](#the-games-own-menu-words))). With no translation in force a disc language keeps the sheets' own words
whatever the Menu language. The log names each change: `settings: the game's menu words in <lang> (...)`.
Ctests `subtitles_ru`, `subtitles_ru_cobra838` (`testMenuWordsApart`: Language his Russian, Menu
language English or German), `subtitles_pt_br` (each with a run per other disc,
`_jpn`, `_kor`, `_cn`, `_ntsc`, `_aug6`, `_jun26`: the row, the key, the subtitles' words),
`strings_complete`. Its subtitles are drawn by `port/ui/subtitle_text.c`
([GAME_FEATURES.md](GAME_FEATURES.md#community-translations)).

## Text: the font and the sheet look

### The font

The port's text is Arimo Regular (SIL OFL 1.1), embedded in the program: `embed_font.cmake` turns
`port/assets/fonts/Arimo-Regular.ttf` into `ui_font_ttf[]` at build time, so no file sits beside
the program (`port/ui/embed_font.cmake`; `port/ui/CMakeLists.txt`). The font is a subset (48,336
bytes, 596 code points: ASCII, Latin-1, Latin Extended-A, Cyrillic U+0400-04FF and the
typographic punctuation the tables use); the code points it holds are listed on the `subset:` line
of `embed_font.cmake`, which `tools/font_audit.py` checks the port's text against.

A character Arimo has no glyph for is drawn from a second embedded font, a subset of Noto Sans JP
Regular (SIL OFL 1.1; `port/assets/fonts/NotoSansJP-Regular-subset.ttf` into `ui_font_ja_ttf[]`,
150,760 bytes, 782 code points): the Japanese table, the language names and the PlayStation
button marks □ △ ○ (`port/ui/font.c` (`fontGlyph`)). Its metrics are scaled to Arimo's em (`jaK`),
a pair across the two fonts has no kerning, and every line keeps Arimo's ascent and line height,
so Latin text draws as before; the sheet rasteriser (`ui__sheet_raster_line`, the menus' look)
takes the same glyphs. A character neither has (Hangul) is drawn from a third embedded font, a
subset of Noto Sans KR Regular (SIL OFL 1.1; `port/assets/fonts/NotoSansKR-Regular-subset.ttf`
into `ui_font_ko_ttf[]`, 89,068 bytes, 681 code points: the Hangul of every table, 한국어 being
in all of them, and the Korean table's other characters outside Arimo), scaled to Arimo's em in
the same way (`koK`; `port/ui/font.c` (`fontGlyph`)). A fourth, a subset of Noto Sans TC Regular
(SIL OFL 1.1; `port/assets/fonts/NotoSansTC-Regular-subset.ttf` into `ui_font_zh_ttf[]`, 222,372
bytes, 903 code points: the Chinese table's and corpus' characters outside Arimo, Hangul left to
Noto Sans KR), holds the ideographs of the Chinese table (`zhK`). The order is Arimo, Noto Sans JP,
Noto Sans KR, Noto Sans TC, so a character two fonts hold (the button marks, the CJK punctuation)
comes from the same font whatever the language, and the Japanese and Korean text draw exactly as
before, except that while the port's language is Chinese (`ui_settings_apply_language` calls
`ui__font_prefer_chinese`) Noto Sans TC comes right after Arimo: a code point both Chinese and
Japanese text use (返, 選) is then drawn in its Traditional form, not the Japanese font's. The
glyph cache keeps both (its key carries the face order's bit), and the menus' strips are hashed
with it, so changing the Menu language between Japanese and Chinese draws each anew. The language
name 繁體中文 every table holds is in the Japanese subset too (`subset_font_ja.py` reads every table
but the Chinese one), so it is drawn from one font in every language. The fonts draw the port's own
text and the European disc's menu words ([The game's own menu words](#the-games-own-menu-words)); the
game's subtitles stay the disc's own pictures, except under a community translation
([Community translations](#community-translations)), whose subtitles are drawn with Arimo.

Arimo's subset is made the same way as the three below: `tools/fetch_deps.sh` (section 8c,
`SKIP_ARIMO=1` skips it) fetches the variable `Arimo[wght].ttf` of `google/fonts` at a pinned
commit into `tools/toolchain/deps/arimo/`, SHA-256 checked; `tools/subset_font_arimo.py` makes the
wght 400 instance of the ranges it lists (`BASE_RANGES`) and every other character of a community
translation's tables (`port/ui/strings_<lang>_<translator>.c`, `port/game/subtitles_*.c`), hinting
dropped, the kerning feature kept (GPOS pair adjustments, which stb_truetype reads; an extension
lookup is unwrapped), the name table whole and the source's timestamps, and writes the `subset:`
line; `--check` (ctest `font_subset_arimo`) makes the same three comparisons as the Noto scripts'.

The subset pipeline: `tools/fetch_deps.sh` (section 7, `SKIP_NOTO_JP=1` skips it) fetches the
variable `NotoSansJP[wght].ttf` of `google/fonts` at a pinned commit into
`tools/toolchain/deps/noto-sans-jp/`, SHA-256 checked; `tools/subset_font_ja.py` makes the subset
from it with fontTools 4.63.0: the wght 400 instance, ASCII, the CJK punctuation, hiragana and
katakana, the fullwidth forms, the button marks and every character of the string tables, the
model viewer's names and the font corpus outside Arimo's subset, hinting and the layout tables
dropped, the source's timestamps kept so the same input makes the same bytes. It writes the
`subset-ja:` line of `embed_font.cmake`, which `font_audit.py` checks together with the `subset:`
line. After a change to a table, `tools/subset_font_ja.py --check` (ctest `font_subset_ja`) fails
until the tool is run again: it compares the recorded line with the characters the tables use,
the committed font's cmap with the line, and, with the download, the committed font with the
tool's output byte for byte. The build reads only the committed subset, never the download. The
Japanese subset leaves Hangul out (`tools/font_audit.py` (`HANGUL`)), so the Korean table does not
change it.

The Korean subset is made the same way: `tools/fetch_deps.sh` (section 8, `SKIP_NOTO_KR=1` skips
it) fetches the variable `NotoSansKR[wght].ttf` of `google/fonts` at a pinned commit into
`tools/toolchain/deps/noto-sans-kr/`; `tools/subset_font_ko.py` makes the wght 400 subset of
ASCII, the CJK punctuation, the fullwidth forms, the button marks, every Hangul character of the
tables, the model viewer's names and the corpus, and every other character of the Korean table and
`font_corpus/ko.txt` outside Arimo's subset, and writes the `subset-ko:` line of
`embed_font.cmake`; `--check` (ctest `font_subset_ko`) makes the same three comparisons.

The Chinese subset likewise: `tools/fetch_deps.sh` (section 8b, `SKIP_NOTO_TC=1` skips it) fetches
the variable `NotoSansTC[wght].ttf` of `google/fonts` at a pinned commit into
`tools/toolchain/deps/noto-sans-tc/`; `tools/subset_font_zh.py` makes the wght 400 subset of ASCII,
the CJK punctuation, the fullwidth forms, the button marks, and every character of the Chinese
table and `font_corpus/zh.txt` outside Arimo's subset but Hangul, and writes the `subset-zh:` line
of `embed_font.cmake`; `--check` (ctest `font_subset_zh`) makes the same three comparisons.

`font.c` rasterises it with stb_truetype into 8-bit coverage atlases, one set per pixel size, built
on demand; up to 32 size sets live at once, the one drawn least recently going once 4
[rd](ARCHITECTURE.md#terms) frames have closed since its last draw (`port/ui/font.c` (`MAX_SIZES`,
`EVICT_FRAMES`, `PAGE_MIN`, `PAGE_MAX`)). `ui_draw_text` records [GS](ARCHITECTURE.md#terms) sprites
into the current rd [list](ARCHITECTURE.md#terms) with the standard sprite blend; `ui_measure_text`
and `ui_font_metrics` measure in grid units (`port/ui/font.h`). Built without `ICO_RD` (the headless
build) the draw calls only measure.

Between `ui_begin_overlay` and `ui_end_overlay`, inside an rd overlay callback, the same calls
draw on the output at its resolution instead: the grid maps onto the 4:3 part of the presentation
box, text is rasterised at the output's pixel size and drawn texel for pixel, and nothing is
mirrored (`port/ui/font.h` (`ui_begin_overlay`)). Popups, photo mode's panel and the touch overlay's
words use it.

### The menus' look

Every word a menu shows, the game's own and the port's, is drawn in the look of the game's
pre-rendered menu sheets (`port/ui/menu_font.h`, header comment). A sheet texel is one x unit wide
and one field line tall; the menu rows' em is 13.5 texels, 27 y units. A text is rasterised on
that grid, its lettering 0.8 as wide as the typeface (`UI_SHEET_WIDTH`, the sheets having been
lettered for the GS's 512-wide frame) and a little heavier (`UI_MENU_BOLD_X`, `UI_MENU_BOLD_Y`),
then drawn with rd's sheet [shader](SHADERS.md): an outline round the letters and the antialiasing
quantised against a fixed dither (`port/ui/menu_font.h`;
`port/ui/ui_internal.h` (`UI_SHEET_WIDTH`, `UI_MENU_BOLD_X`)). At 1x rd computes a page's finished
texels on the CPU when it uploads the strips placed on it, and the shader reads four of them a pixel
([SHADERS.md](SHADERS.md#sheet_texthlsli), **The 1x bake**): a 1x page is 1038 x 1034 RGBA8 on the
graphics card (4.3 MB, the page and its apron) where its coverage is 1 MB, and a placed strip costs
its rectangle and the rim's reach round it once; a language change bakes the light and faint pages
again whole. At 2x (the strips of a scene twice the PS2's height or a little more: the phone at
Resolution Auto or 2x) rd bakes the pages the same way ([SHADERS.md](SHADERS.md#sheet_texthlsli),
**The 2x bake**): a 2x page is 2062 x 1034 RGBA8 (8.5 MB, the 2048 x 1024 texture and its apron)
where its coverage and rim are 2 MB; at 3x and 4x the shader rebuilds each pixel.

The outline is the one the user picked on the Menu Outline Lab, a page that drew the menus'
words in candidate looks beside the title screen's lettering (ctest `menu_look`'s
`ICO_MENU_LOOK_OUTLINE` and `ICO_MENU_LOOK_COVERAGE` modes made its material): a solid dark-grey
band (grey 100 on every European language) four texels across and two field lines down, then a
quick fade (`ICO_SHEET_WX` 1000 1000 1000 1000 90 0 0, `ICO_SHEET_WY` 1000 1000 700 350 100 per
mille), like the lettering at the foot of the title screen. A texel whose alpha is at least
`ICO_SHEET_SOLID_ABOVE` (32 of 255) is rounded to the eight levels with no dither, so the band is
solid and only its faint fringe carries the Bayer grain; above 1x the outline is magnified as
blocks, each strip texel the level of the sheet texel it lies in, so the band and the grain are the
1x strip's at any resolution (`port/shaders/shader_consts.h`, `port/shaders/sheet_text.hlsli`
(`sheet_solid_threshold`), `port/shaders/font.hlsl` (`sheet_scaled`)). It is the port's look, not
the menu sheets': their outline is a soft halo, which `menu_look`'s survey measures (the alpha
falling off over six texels across and four down, a rim grey per language from 24 to 62); the
survey's numbers are the record in `port/ui/menu_font.c` (above `kSheetInk`), and `menu_look`'s
picture limits pin the port's look, not a match to the sheets.

The strips are rasterised at the [scene scale](ARCHITECTURE.md#terms), the scene's texels per GS
line rounded to whole strip texels per sheet texel, from 1 up to `ICO_SHEET_SCALE_MAX` (on the
overlay, the output's pixels per y unit), so the letters are sharp at every resolution while the
quad and the look stay the 1x strip's (`port/ui/menu_font.c` (`mfScale`); `port/ui/menu_font.h`
(`ui_draw_menu_text`)). Each drawn text is one strip in a page cache of four pages per style for
four styles, a page 1024 x 1024 at 1x and up to 4096 x 2048 at 4x (`port/ui/menu_font.c`
(`MF_PAGE`, `MF_PAGES`)). A page is filled in shelves, bands of rows packed left to right, each
holding its rows, its cursor, its strip count and the rd frame number at which one of its strips
was last drawn or placed (`MfShelf`, at most `MF_SHELVES` 128 a page; every cache hit marks the
strip's shelf). A new strip goes, in order, on the open shelf (the last one, which grows down to
its tallest strip), in a band an emptied shelf left (a strip no taller than the band), or on a new
shelf below the last (`shelfFit`). When no page of the strip's scale has room, every shelf of those
pages with strips that no frame has drawn for `MF_EVICT_FRAMES` (4) frames is emptied
(`reclaimStale`, `reclaimShelf`): its strips are forgotten, its coverage rows and, above 1x, its rim
rows (the band and one sheet texel above and below, which `placeCoverage` writes; the 5-texel
`MF_GAP_Y` keeps them clear of the neighbouring shelves') are cleared across the page, and empty
shelves at the bottom are dropped. The texture is kept. At 1x the cleared rows are replaced in it
with `rd_update_texture_rect` (about 30 KB: there is no rim plane, and the 1x shader draws the rim
from the coverage 6 and 4 texels round a strip, so the band must read empty). Above 1x the texture
is not touched by the reclaim: rd keeps one rectangle per texture to upload, and the coverage band
and the rim band, `p->h` rows apart, would make it most of the page (about 2.6 MB at 3x, the
whole texture when two shelves are emptied at once). No quad samples a reclaimed band, and
`placeCoverage` uploads each new strip's coverage and rim over the strip and the one sheet texel
round it (`[x - scale, x + w + scale) x [y - scale, y + h + scale)`), the border its bilinear read
takes, so the cleared texels a new strip needs reach the texture with it; ctest `menu_text`
checks those texels against the coverage on every frame of the 3x counter stream and that a frame
that empties shelves uploads under a quarter of the texture. Four frames is the
whole-page rule's margin: `RD_FRAME_RING` keeps three frames, so none can still name a cleared
texel. Only after that does the cache open a new page, then drop the page drawn least recently once
no recent frame can name it. A full strip table (`MF_STRIPS`, 1024) empties the stale shelves of
every style and scale before it drops a page. A screen with a string that changes every tick (the
Models viewer's "Frame N / M", issue 136) so keeps its steady rows in place and recycles the
counter's bands, where a whole-page rule alone finds every page drawn each frame and draws every
new word with the plain font once the pages are full. A word still falls back to the plain font only when every
shelf of every page of its scale holds a strip drawn in the last four frames; the log counts those
(`ui: menu text: N words drawn with the plain font so far (S strips cached, M shelves reclaimed)`)
and the reclaims (`ui: menu text: M shelves reclaimed so far (S strips cached, N words drawn with
the plain font)`), each at its first, tenth, hundredth and every further power of ten, beside the
once-a-run `ui: the menu text pages are full` (`ui_menu_font_fallbacks`,
`ui_menu_font_shelf_reclaims`; ctest `menu_text` draws the counter for 600 frames at 3x and 1x).

The inks (`UiMenuTextInk`): light letters with the dark rim (the menu rows; the port's text has
the full rim, except a port row lettered as a game row: `lt_ext_set_rim_of` gives it that row's
rim on the running disc's sheet in the sheet language, in both passes, as the pause menu's rows take
Options', and a row given a rim of its own: `lt_ext_set_rim` names it (`UI_RIM_NONE`: the light
letters without an outline; no row asks for it now) and wins over `lt_ext_set_rim_of`), and dark, plain and grey letters without one (the white panel's prompts, the
save screens' play time and slot numbers). The light ink's rim level and fill are per sheet
language (`kSheetInk`, `ui_menu_sheet_ink`: the European disc's five the outline's grey 100 and the
sheets' white 255, `menu_look` pinning both, and `UI_SHEET_JA`, the Japanese disc's, measured by `menu_look_jpn` on the pause and
title words of `Tex_menu01`'s sheets: fill 251.5, so the level is 252, the letters' palette white
being fcfcfc on these sheets where the European ones have ffffff; rim 34.3, a black-grey near the
English sheets' 24; one antialiasing step where the European sheets have three, which the shared
`ICO_SHEET_LEVELS` covers; `{1, 34, 252, 1, 0}`; and `UI_SHEET_KO`, the Korean disc's,
`{1, 42, 253, 1, 0}`, measured by `menu_look_kor` on the disc's title, mc04 and option words: fill
252.8, rim 41.8 (the off-line estimate was 250.7 / 42.9); and `UI_SHEET_ZH`, the Asian disc's, the
Japanese numbers `{1, 34, 252, 1, 0}` until `menu_look_cn` has measured SCPS-55001), and a change restyles the
pages without rasterising again (`port/ui/menu_font.h` (`ui_menu_sheet_ink`, `ui_menu_item_ink`)).

The start-up screen's lettering (`UI_RIM_WHITE` with the light ink, `kWhiteInk`): white letters
with a white band on the black screen, the owner's choice for the first start's lines ("white
letters with a white menu text shader instead of the dark gray"). The band has the menus' geometry
and dither; its level and the letters' are `UI_MENU_WHITE_LEVEL` (255) and its strength is the faint
rim's (`UI_MENU_WHITE_WEIGHT` = `UI_MENU_FAINT_WEIGHT`, 16 of 64): at full strength a white band
fills the letters' counters and the gaps between them, and a line at the start-up screen's size
reads as a white bar (seen on the shader's CPU reference, `sheet_ref.c`). One style for every
language, its own page set (class 3, pages named `ui menu text white`; held in a file static of
its own at `menu_font.c`'s end, `s_mfWhite`, reached through `mfPage`, so `s_mf`, which Android
save states point into, keeps its size and layout), drawn only by the
start-up screen's line drawer (`port/ui/start_lettering.c`, [PLATFORM.md](PLATFORM.md)). Its
pages are freed by the first draw of another style once no frame can name them (`freeIdleWhite`,
logged once: `ui: menu text: the start-up screen's white lettering freed (1 page, 0 left)`), so they
are not kept for the game. It needs nothing the other styles do not: the sheet shaders are made
with the renderer's start, before any screen of the renderer's draws, and the pipeline on first
use. ctest `start_lettering` checks its texels (white wherever lit, the faint band's alpha
everywhere, wider and taller than the plain letters) and the first start's lines' fit; ctest
`menu_text` its page set beside the light one and the free.

### The Japanese, Korean and Chinese sheets' geometry

The European sheets' lettering is Arimo's as it is (em 1, width 1, `UI_MENU_BOLD_X`/`Y`); the
Japanese and Korean discs' is thinner than Noto Sans JP and KR at the menus' em and set
proportionally: each glyph advances by its outline's width plus a gap in texels
(`ui__sheet_set_kana_gap`). The gap of a geometry is the number of texels at the menus' size
(`UI_MENU_TEXT_SIZE`, the size the geometries are fitted at); a text of another size has it in
proportion (`menu_font.c` `geoGap`), so the letters stand as far apart for their size at every
size (ctest `menu_text`, `testGapFollowsSize`). As a fixed number of texels the Asian disc's 10
is a third of a letter at the notes' size, and the notes there run to a third line. The port's text over those sheets takes a per-sheet geometry, the em
over the one asked for, the width over `UI_SHEET_WIDTH`, the gap and the weight
(`port/ui/menu_font.c` (`sheetGeo`, `JA_GEO_*`, `JA_TITLE_GEO_*`, `KO_GEO_*`)). The Japanese
title sheet spaces its words apart more than the others, so the Japanese disc has two
(`UI_SHEET_JA` em 0.98, width 0.86, gap 1.5, weight 0.15; `UI_SHEET_JA_TITLE` em 1.06, width
0.70, gap 6, weight 0), fitted by `menu_look_jpn` (`testGeometry`): every word's ink height within
a texel of the disc's row, its width within 10 % on the title and 17 % elsewhere.

The Korean disc's title words are lettered as its other sheets' (syllables 12 to 14 texels high,
11 to 15 wide, 5 to 7 apart, a space 11 to 15), so it has one geometry, `UI_SHEET_KO`: em 1.12,
width 0.62, gap 7.5, no extra weight. It was measured off line, without a build: the sheets
decoded from SCPS-56001's archive, each word's fill box taken as `testGeometry` takes it (grey
>= 200, alpha >= 0.7), and the port's box from a Python emulation of `ui__sheet_raster_line`,
`embolden` and `sheet_ref.c`'s 1x texel over Noto Sans KR's outlines, checked first on the
Japanese geometry (オプション -11 %, もどる +14 %, ズーム +13 %, はじめから +3 %, つづきから -3 %, as
`menu_look_jpn` reports); then the same search as `ICO_MENU_LOOK_JPN_FIT` over both sheets'
words together. Disc and port (width x height): 옵션 32 x 14 and 32 x 13, 게임으로 71 x 14 and
72 x 13, 조작 설정 81 x 13 and 78 x 13, 줌 12 x 13 and 12 x 13, 게임을 종료함 106 x 12 and
116 x 13, 새로 시작하기 116 x 13 and 118 x 14, 불러오기 72 x 14 and 71 x 14: every height within
a texel and every width within 10 %. `menu_look_kor` holds the numbers on the
disc.

The Asian disc's sheets (`UI_SHEET_ZH`, Traditional Chinese: 選項, 返回, 按鈕設定, 重新開始, 途中開始,
回到遊戲, 遊戲終了) have one geometry for every screen like the Korean disc's; its first numbers are
the Japanese sheets' (`ZH_GEO_*` = `JA_GEO_*`: em 0.98, width 0.86, gap 1.5, weight 0.15), not yet
measured: the sheets are decoded and the words read, but `menu_look_cn` has not run on SCPS-55001
(it needs the disc image; `ICO_MENU_LOOK_JPN_FIT=1` searches the numbers, as for the others), so
its geometry gate and `kSheetInk[UI_SHEET_ZH]` hold the Japanese numbers until its output replaces
them (`kInkExpect`, `ZH_GEO_*`, `kSheetInk`).

### The game's own menu words

`menu_text.c` is the table of the game's menu words: for each sheet rectangle that holds text, the
string and where the lettering sits, per language, as the five PAL sheets letter it: the em, the
anchor, the first line's capital middle, the line pitch, the width against the menus'
(`wx`), the extra letter spacing (`track`) and the rim, fitted item by item to each sheet
(`port/ui/menu_text.h` (`UiMenuTextItem`); `port/ui/menu_text.c`, header comment). The rows list
every `texProperty` row that draws each rectangle. The table is the European disc's
(`ui_menu_text_applies`).

The other discs draw the same screens from sheets of their own: the USA disc, the August 2001
preview and the June 2001 demo English ones (other rows, other rectangles, another face, some
words different: Load for Continue, Key Config for Button Configuration, Exit for Back), the
Japanese, Korean and Asian discs Japanese, Korean and Chinese ones (the Asian disc has the Japanese
disc's rows and rectangles; the Korean one six rows fewer from the boot screen's Yes on). Each has a table of its own,
`port/ui/menu_text_discs.c` (`UiMenuTextDisc`, `UiMenuTextDiscRow`): for each of its rows the
European item it shows, the disc's texel rectangle, and `dx`, `dy`, how far the item's English
lettering moves so its ink sits where the disc's does (the left, centre or right edge by the
item's alignment, the ink's vertical middle). These tables apply only while a community translation
is in force (`ui_menu_words_in_force`, `port/ui/strings.h`): without one the discs' own
texels stay. `ui_menu_text_item_of` then gives a copy of the European item in the disc's rectangle,
the geometry of the table's `lettering` column (`UI_LANG_EN` on every table: the European English
sheet's, not the kana, hangul or Chinese `sheetGeo`) in all five languages' entries.
`ui_menu_word_draw` takes the running sheet language (`ui_sheet_language`) for the ink and the
light pages' style, the same as the port's own rows over that sheet get (`kSheetInk[UI_SHEET_JA]`
on the Japanese disc, the English one on the USA disc and the 2001 discs, whose own ink is not
measured, `port/core/region_ntsc.c`), and the English column for the geometry wherever the sheet
language is not one of the five (`port/ui/menu_font.c` (`ui_menu_word_draw`: `inkLang`)), so a
frame with game rows and port rows has one light style. A sentence a disc splits over several
sprites (the memory card prompts, the Brightness hint, the boot's prompts) is lettered once in a
strip the sprites share (`sx`, `sy`, `sw`, `sh`), each sprite showing its part. `k` sets the
lettering smaller (em, line pitch, letter spacing, its line positions) where the disc's strip holds
the European lines in less height: the Japanese and Asian boot prompts, two lines of 15 texels each
where the European words take three or five, at 0.667 and 0.8 (`tools/menu_text_rows.py`
`fit_scale`: the European height per line over the most lines English or a translation gives the
words), and in width where the English line fits the disc's rectangle only below two thirds of its
size (Deactivate in the Off rectangle, Button Configuration, the Asian discs' memory card slots:
`fit_width`); every other row has 1. `ui_menu_text_index` gives those items strip numbers of their own
for `menu_font.c`'s cache.

A row that is a sprite of its own (`sw` 0) gets the size the European disc gives the same words
(`port/ui/menu_text.c` (`buildDisc`)): its strip is the European rectangle, moved by `dx` as the
lettering is, joined with the sprite's, then cut to the row's room on this disc's screen (below),
and its words are lettered at the European em, line pitch and spacing (`k` keeps only its capital
middle where the disc's words sit); `ui_menu_text_spills` marks such an item and
`ui_menu_word_draw` moves the sides of the sprite's quad to the strip's at the sprite's scale. So
a translation's word longer than the disc's own (Активировать for On, 64 texels; Стандартные for
Default, 96 texels on the Japanese disc) is drawn whole beside the sprite, and a word that fits
the sprite is drawn as before. A strip several sprites share keeps its own size and `k`.

The room. The European rectangle is room the European screen has; the other discs lay the same
screens out closer: the card screens' panel is 256 pixels wide for the European 384, the saved
screen's two choices stand 152 pixels apart for 256, and the save preview's place name is set
from the left beside a "stg" label that is part of the panel's picture, where the European name
is centred with no label. Lettered in the European rectangle, a translation's place name covered
the label, "Продолжить игру" and "Закончить игру" ran into each other, the overwrite question
reached both edges of its panel and a word stood closer to its button picture than on the
European disc. So each such row has a room, `x0` to `x1` in screen pixels (a texel is a pixel of
the 640-pixel line; `px`, `py` and `lay` are the sprite's place and its layout), measured by
`tools/menu_text_rows.py` (`room`) from the disc's own layout and committed with the row:

- Beside the row: another row of its layout on the same lines, left or right of the disc's own
  ink. On the side the words are anchored (a left-aligned word and the button picture before it)
  the words keep the gap the European screen has between the same two, or the disc's own gap,
  whichever is larger, and `dx` is moved to keep it. On a side the words grow to, a button picture
  or an arrow keeps the gap the European rectangle leaves to the same picture, or the disc's own
  gap, whichever is smaller (4 pixels where the European screen has no such picture); another
  lettered row shares the smaller of the disc's gap and the European one (16 pixels where the
  European screen does not have the two side by side), half each about the middle of the disc's
  gap, so two choices keep the distance the disc's own words have.
- Around the row: a sprite of its layout that is not lettered and holds it (the card screens'
  panel around a prompt). The words keep the margin the European panel leaves around its widest
  lettered rectangle (22 pixels).
- The save preview is a layout of its own drawn over the card screens' panel: the panel is taken
  as the sprite around its rows, and the panel's light texels on the row's lines (the "stg"
  label) as a picture beside them.
- The picture's 640 pixels.

Rows whose words no translation changes (the digits, the colon) have no room (`x0`, `x1` 0) and
keep their strip, and count as pictures for the rows beside them. The rows that take turns at one
place and do not share the item's alignment edge but share another (the place names: ink from 2
to 4 texels at the left on every one) are set from that edge (`al`, with `dx` moving the item's
anchor there).

The readable floor. No translated word is set smaller than 60 % of the size the European disc
gives it (`UI_MENU_FIT_FLOOR`, the European fit's own floor), on any disc. The floor is a phone
reading: the smallest lettering of the tables is the card slot labels' (em 9.2 texels); on the
Japanese disc a check on a Pixel 4 XL read "MEMORY CARD slot 1" set near that floor
(capitals 29 pixels high on a 1440-line screen: small, readable) and did not read "Entrada do
Cartão de memória 1" set at 0.43 (20 pixels) beside it, in a panel otherwise empty. A room
narrower than the European rectangle cannot hold every word on one line at the floor, so the room
also has rows (`y0` to `y1`, field lines: a texel a field line): the sprite's own and the free
ones above and below it, at most the sprite's height each way, measured by the tool
(`rows_room`) to the ink of a picture of the layout above or below in the room's columns and the
host panel's light texels there (2 lines clear: the save preview's place name has the 21 lines
between the panel's slot tab and the rule over the play time), half of the way to a lettered row
above or below, and inside the panel that holds the row by the margin of its sides. The strip
covers the room's rows (`ui_menu_text_band` names the sprite's among them) and
`ui_menu_word_draw` moves the quad's top and bottom to it as it does the sides.
`rasterItem` then takes, for a translation's word in such a room, the first of these that sets it
whole at the floor or more: one line in the sprite's rows, as before (every word that fitted
keeps its place and size); the line broken in two at the space that leaves the shorter longest
line, the two lines about the sprite's line in the room's rows, at the largest size that fits
(the long place names, Восточные ступени идола and Escadaria do Ídolo Oeste among them, at 0.68
to 0.84 of the European size, the Brazilian slot labels at 0.74, "Nenhum Cartão de Memória (PS2) inserido" at
0.95 in its sprite's own two lines); the letters set narrower, down to 85 %
(`UI_MENU_FIT_NARROW`: one word between two arrows has no other room, Деактивировать on the
Options screen at 0.60 with its letters 0.94 as wide on the Japanese disc, 0.88 on the USA
disc); both. Only where none does is the word set whole below the floor
(`ui_menu_text_fit_floor`: 60 % times the room's width over the rectangle's), and the test fails
on any such word (none today: 51 of the 5595 words are in two lines, 6 have narrower letters).

A row whose
English words would fit its room only below 0.45 of their size is left out, as for a narrow
rectangle (none today). The boxes the rooms were measured against are committed for the test
(`port/ui/test/menu_text_marks.h`, the tool's `marks` command), and ctest `menu_text`
(`testRooms`) holds every row's strip and every translation's ink to them on the six discs: clear
of each picture beside the row by its clearance, inside the panel by its margin, and no two
lettered rows of one layout over each other. With the rows lettered in the European rectangle as
before it fails on each of the four defects (the place name's ink from 214 to 395 over the label
at 227 to 263 on the Japanese disc, the two choices' ink overlapping from 316 to 335) and on the
same faults elsewhere: Деактивировать over both Options arrows and the two card slot names over
each other on the Japanese, Korean and Asian discs.

A translation's line wider than its strip is fitted as on the European disc
(`port/ui/menu_font.c` (`rasterItem`)): it shrinks down to 60 % of its em (in another disc's room
then broken in two lines or set narrower, above), then its pen is held inside the strip (a measured word in
another disc's room without the side bearings' allowance: with it, a word whose anchor is near
the room's edge stayed past the edge at every smaller size). A community translation's word that is not the sheet's own (the digits and the
names a translation keeps are lettered exactly as the disc's language letters them) is lettered
into a strip padded on every side, the strip being the area the row draws (its height the row's
`h`, the words placed at the item's `y` plus the row's `dy`). Where a stroke (coverage
`UI_MENU_EDGE_INK` 128 or more, `port/ui/ui_internal.h`; a fainter texel is the smoothing's
fringe) lands above or below the strip (a descender under a row moved down, an accent over a
capital) the lines move up or down into the strip's free rows; where one is still past an edge
(the side bearings are a guess, the weight adds a little) the line is set 3 % smaller again, down
to the same 60 %, so the edge cuts no letter; the disc's own languages are lettered as before. The
Japanese and Asian discs' "Select a file to load" and "to save" rows sit 2.5 lower than the
European lettering (the disc's own words sit there), so their descenders were cut along the strip's
bottom; place names (Водопад, Гондола, Caixa D'Água) and Й and Á on the European disc's rows lost
their tails or accents the same way. No row fits the height except by `k`: a translation with more
lines than the European words would run out of the rectangle, as it would on the European disc
(none of the three has more today). ctest `menu_text` (`testTranslationsFit`) letters every
translation's words in every row of every disc's table (the European one in its five columns) and
fails on a stroke past any edge of the strip (`ui__menu_strip_cut`: the rows cut at the left or
right plus the columns cut at the top or bottom) or a size under the readable floor (60 % of the
item's em and of the European item's, on every disc), letters narrower than 85 % or a word in two
lines outside another disc's room; with the rows'
older rule (each sprite's own rectangle, `k` on the size) it fails on Активировать cut and
Деактивировать and Desativar too small, and lettered with no move or refit it fails on the
Japanese and Asian discs' load header cut at the bottom.

The rows come from the discs: `tools/menu_text_rows.py` (`python3 -I`, a disc folder such as
`baserom/`; "skipped: no disc" without one) lists a disc's rows and sheets (`rows`, `sheets`),
proposes pairs with the European rows through the layouts of the same procedure (`propose`),
writes a table with pictures of each pair to check by eye (`table`) and the boxes the rooms were
measured against (`marks`), and compares the committed tables and marks with the discs (`check`). Each pair was checked by eye; the Japanese, Korean and Asian
sheets were read for their meaning screen by screen, since the lettering's correlation says nothing
across scripts. Left out: the European items those discs have no screen for (the language and
50/60 Hz screens everywhere; on the English discs also Film effect and its values 0 to 4, Hold
type, A and B, Players, 1 and 2), the rows with no European words (Please wait, the publisher
plate and the copyright lines, "This file will be loaded. Is this okay?", on the Japanese and
Asian discs "end without saving the clear data", the save preview's place names the European
sheets leave blank), the boxed SLOT 1 and SLOT 2 of the file screens (the box is in the sprite),
on the English discs the slot screen's SLOT 1 and SLOT 2 (80 texels, where the European "MEMORY
CARD slot 1" fits only at 0.44 of its size, below the 0.45 the tool allows), on the June 2001 demo the free space prompts, whose sheets ask for 400KB where the European words
(and the translations) say 360KB, and on the Asian disc the Options' noise level row, which its
sheet calls "natural sound effects". Some pairs are by meaning rather than words: the boot
screen's Yes and No are "start as it is" and "check again" on the Asian discs, Back on the Korean
memory card screens says "to the game", Hold type is "hand-holding setting", Players 1 and 2 "one
player" and "two players"; as on the USA disc, the Asian discs' Trolley 1 is the European
Trolley 2's row. A row whose texel rectangle differs from the
measured one (tables that are not the PAL ones) keeps its texture; artwork, logos, the copyright,
button glyphs, arrows, the shoulder labels and the subtitles are not in the table and keep their
texels (`ui_menu_text_item_of`). `ui_menu_word_draw` draws a row's words where its sprite would be,
with the sprite's own box and texel rectangle, so insets and half-texel offsets land as the sheet's
texels would.

Fit per language: the table's per-language em, anchor and width carry the differences between the
five sheets; a port label wider than its box shrinks to fit down to 60 %
([How the game draws a port row](#how-the-game-draws-a-port-row)); a prompt line shrinks as a
whole ([Hints](#hints)); the photo panel shrinks its size until the widest line fits
(`port/ui/photo_ui.h` (`ui__photo_hud_fit`)).

## Button pictures

The menus draw the disc's own PlayStation button pictures. For other controllers the port carries
pictures of its own (issue 187): `port/assets/buttons/<set>/<button>.svg`, each named by the
PlayStation 2 button whose place it takes (`cross`, `circle`, `square`, `triangle`, `l1`, `r1`,
`l2`, `r2`, `l3`, `r3`, `select`), so the art follows the button's position: `nintendo/cross.svg` is the B
letter (the south button), `xbox/cross.svg` the A. Each set has the files its controller has a
picture for:

| Set (`IcoPadGlyphStyle`, config word) | Files |
|---|---|
| Xbox (`xbox`) | all eleven (L3 and R3 the LS and RS letters, Select the Xbox 360 Back) |
| Nintendo (`nintendo`) | all eleven (the same LS and RS files, Select the Minus) |
| Wii Classic Controller (`wii_classic`) | the eight and Select (the Minus), no stick buttons (L1 and R1 the pressed L and R, the same files as `stages/l_full.svg` and `r_full.svg`: that controller's L and R are analog triggers whose click at the end of the pull is the shoulder button, as the GameCube's; L2 and R2 the lower-case Zl and Zr) |
| GameCube (`gamecube`) | the faces (A south, X east, B west, Y north), R1 the Z, L2 and R2 the Nintendo L and R letters |
| Sideways Joy-Con (`joycon`) | the faces (four dots, the place's dot lit), L1 SL, R1 SR, L3 the stick button |
| Ouya (`ouya`) | the faces (O south, A east, U west, Y north); L1 .. R3 the Xbox set's LB, RB, LT, RT, LS and RS files (the same layout) |
| Dreamcast (`dreamcast`) | the faces (A south, B east, X west, Y north), L1 C, R1 Z, L2 and R2 the L and R letters (the Nintendo set's L1 and R1 files), Select D; no stick buttons |
| First Xbox (`first_xbox`) | all eleven: the Xbox faces, L1 White, R1 Black, the Xbox LT, RT, LS and RS, Select the first Xbox controller's Back |
| PSP/Vita (`psp_vita`) | L1 and R1 (the shoulder L and R) |
| Wii Remote + Nunchuk (`wii_remote`) | the faces (A south, B east, 1 west, 2 north), L1 the Nunchuk C, L2 the Nunchuk Z, Select the Minus |
| Wii Classic Controller Pro (`wii_classic_pro`) | the eight and Select (the Minus), no stick buttons: the Wii Classic Controller's files with the plain L and R on L1 and R1 (its shoulders are all digital); SDL reports both controllers alike, so this set is chosen by hand |
| Nintendo 64 (`n64`) | the eight and Select, no stick buttons: A south, C-Down east, B west, C-Left north, L1 Z, R1 R, L2 C-Up, R2 C-Right, Select L (R and L the Nintendo set's R1 and L1 files); chosen by hand (SDL has no Nintendo 64 gamepad type) |
| Xbox One / Series (`xbox_one`) | all eleven: the Xbox set's ten files, Select the View; chosen by hand (Auto shows the Xbox set for every Xbox pad) |
| Stadia (`stadia`) | the faces (A south, B east, X west, Y north: the Nintendo set's white A, B, X and Y files, `nintendo/circle.svg`, `cross.svg`, `triangle.svg` and `square.svg`), Select Options; Auto's for the Stadia controller by its ids (`18d1:9400`) |
| Amazon Luna (`luna`) | all eleven: the Xbox set's ten files, Select the action button; Auto's for the Luna controller by its ids (`1949:0419` over USB, `0171:0419` over Bluetooth, `1949:041a`) |
| Amazon Fire (`fire`) | the faces (A south: `nintendo/circle.svg`; B east blue, X west red, Y north green, the Dreamcast letters' outlines), Select Back; chosen by hand (no id of the Fire TV game controller is known to SDL) |
| PlayStation 4 / 5 (`ps4`) | Select the touchpad alone (the other ten are the disc's own); Auto's for SDL's PS4 and PS5 gamepad types while the touchpad is one of Select's controller sources in the bindings in force (`settings_pads.c` `touchpadIsSelect`; a kept `select = "back"` gets the PlayStation set, logged in the set's line); a PS3 pad keeps the PlayStation set |
| NVIDIA SHIELD (`shield`) | all eleven: the Xbox set's ten files, Select the SHIELD controller's Back (a return arrow and the word); Auto's for the SHIELD controller by its ids (`0955:7210`, `0955:7214`, `0955:b400`) |

The places follow SDL's gamepad positions for that controller, corrected by the contributor
on 12 December 2026 (issue 187: the Wii Classic Controller's pressed L and R and the Pro set, the
Dreamcast's C, Z, L, R and D, the Ouya's Xbox layout); the Select pictures (the Minus, the Xbox
Back and View) are the contributor's of 14 December 2026, the Nintendo 64 set and its layout of
17 December 2026, the Stadia, Amazon Luna, Amazon Fire and PlayStation 4 / 5 files of 18 and 19
December 2026 (the places the owner chose: the Stadia and Fire faces reuse the Nintendo white
letters, the Luna set the Xbox files), the NVIDIA SHIELD Back and the first Xbox Back of 20
December 2026 (the SHIELD set the Xbox files, as the contributor said). The sideways Joy-Con set has no Select file: it serves the right Joy-Con too,
which has no Minus. A button a set has no file for
shows what the PlayStation set shows there: the disc's picture for the eight (the PSP/Vita faces,
the GameCube's L1), the word for L3, R3 and Select; `tools/check_button_pictures_allow.txt` gives
each missing file's reason. The stick presses are
pieces 8 and 9 (`PAD_GLYPHS_L3`, `PAD_GLYPHS_R3`) and Select piece 10 (`PAD_GLYPHS_SELECT`,
`PAD_GLYPHS_PIECES` 11), after the eight
`PAD_GLYPHS_REQUIRED` ones that share `LtExtGlyph`'s numbers; the disc has no picture for them,
so the PlayStation set keeps the words, and `layout_ext.c` maps only the eight (its 8 and 9 are
the menu arrows). The three share the atlas's third row; the stick presses share one group fit
and Select has its own (`groupFit`: the Back and View are about four times as wide as tall, the
Stadia Options about six, and
in the stick presses' group they would draw the Xbox LS and RS at under half their size). `pad_glyphs_has(glyph)` says whether the set in force has a picture, and is 0
for a piece `pad_glyphs_set_absent` marks: `settings_pads.c` marks L1 and R1 while Auto shows the
Sideways Joy-Con set for a single Joy-Con whose SDL mapping has no left and right shoulder buttons
(`ICO_PAD_KIND_JOYCON_NO_SHOULDERS`, `pad_kind.c ico_pad_kind_of_sdl`: SDL 3.4.18's mapping for a
single Joy-Con without HIDAPI, which Android uses, puts SL and SR on paddles, which the game does
not read; with HIDAPI and Linux's `hid-nintendo` mapping they are the shoulders), so those places
show the disc's pictures; the change line then ends `without L1 and R1 (the Joy-Con's SL and SR
are not shoulder buttons in its mapping: the disc's pictures)`. The
prompts (`layout_ext.c`), photo mode (`photo_ui.c`) and the touch buttons (`touch_ui.c`
`drawGlyphs`: the set's art on the zones it has a piece for, the disc's picture on the others)
ask it per piece. The stick presses are
drawn on the touch screen's L3 and R3 buttons (`touch_ui.c` `artPieceOf`, the stick presses'
own group fit inside the button's circle) and in photo mode's panel, in the word's place (the
word's width, the L1 picture's height, so the panel lays out as with the word: `photo_ui.c`
`hudPiece`, `UiHudIcon.piece`); Select the same way, on the touch screen's Select key and on photo
mode's Reset line. Everywhere else L3, R3 and Select are words for every set, as the other
buttons are there: the Remap controls rows (every button's name a word) and the option notes'
sentences.
`port/assets/buttons/CREDIT.txt` credits the artist. `port/ui/pad_glyphs.c` reads, draws and caches
them; the Button pictures setting chooses the set in force (`pad_glyphs_set_style`, its Auto from
the controller pressed last, [INPUT.md](INPUT.md#devices) `ico_input_last_pad_kind`), and the glyph
rows ask for the picture they show (`pad_glyphs_texture`).

Two more pictures belong to a controller **source**, not to a set (issue 236):
`port/assets/buttons/stages/l_full.svg` and `r_full.svg`, a trigger pulled all the way (the
full-pull stage of [INPUT.md](INPUT.md) Trigger stages, the sources `lefttrigger_full` and
`righttrigger_full`), on any controller: an L or R letter with a burst over its foot. They are not
an `IcoPadGlyphStyle` and never a Button pictures choice; `PAD_GLYPHS_SRC_L_FULL` and
`PAD_GLYPHS_SRC_R_FULL` name them (`PAD_GLYPHS_SRC_NONE` none). **The override**
`pad_glyphs_set_source_override(glyph, src)` puts one in a piece's place, whatever the style in
force, PlayStation included: `pad_glyphs_texture`, `pad_glyphs_aspect`, `pad_glyphs_height`,
`pad_glyphs_fit_box` and `pad_glyphs_fit_circle` then answer for that glyph from the source
picture, with any style argument, and the fit is that picture's alone (the group's other pieces
keep the set's group fit). `pad_glyphs_draws(glyph)` is 1 when the override's picture is valid or
`pad_glyphs_has(glyph)`, so a caller that returned early on `pad_glyphs_active()` asks it instead;
`pad_glyphs_draw_key(glyph)` is `pad_glyphs_style() * 16 + glyph` without an override and
`(ICO_PAD_GLYPHS_COUNT + src) * 16 + glyph` with one, so a draw key never mixes the two;
`pad_glyphs_source_override(glyph)` reads it back. `pad_glyphs_has` is unchanged, and every caller
that draws through `pad_glyphs_texture` draws the override. `ui_settings_pads_frame` sets it once a
frame by its rule ([The setting](#the-setting)); the prompts (`layout_ext.c`) and photo mode
(`photo_ui.c`) draw it, and the touch buttons, the screen's own PS2 buttons, do not: `touch_ui.c`
clears the overrides around its art draw and puts them back after it (`artOverridesHold`,
`artOverridesBack`). The Remap page shows words and draws no picture. A source picture refused at
start is never drawn (the piece keeps its set's picture, one line the first time it is asked
for). Each source picture is measured by itself: its ink is one lettering height tall
(`pad_glyphs_height` 1).

**Embedding.** `port/ui/pad_glyphs.cmake` turns the files into C arrays at build time
(`embed_font.cmake`, `ui_pad_<set>_<button>_svg`; `_ui_pad_glyph_sets` lists the sets and each
set's `_ui_pad_glyph_set_<set>` the buttons it has a file for, the lists
`tools/check_button_pictures.py` reads; `pad_glyphs.c`'s `s_embedded` and `s_srcEmbedded` name
the same files, which the checker holds both ways: a listed file no table takes, or a table entry
no list embeds, fails;
`_ui_pad_glyph_source_pictures` lists the source pictures one entry a line as
`<dir>/<file>:<controller source>`, `stages/l_full:lefttrigger_full` and
`stages/r_full:righttrigger_full`, embedded as `ui_pad_stages_l_full_svg` and
`ui_pad_stages_r_full_svg`), part of every program that compiles `pad_glyphs.c` (`_ui_sources`,
`pad_glyphs_test`). Configure stops with a message naming the file when a listed one is
missing.

**The reader.** A file may hold exactly what the contributed files use, and anything else refuses
the piece: an `<?xml?>` line and comments; one root `<svg>` with a `viewBox` (required, each side
1 to 1000 and at most six times the other, `PG_MAX_ASPECT`: the Stadia Options is 142 x 24; `version`,
`xmlns`, `width`, `height`, `id`); `<g>` with an `id` only (no `transform`); one `<style>` with one
to six rules (`PG_MAX_RULES`) `.<class> { ... }` of `fill` (`#rgb`, `#rrggbb`, `none` or
`url(#<id>)`), `stroke` (`#rgb`, `#rrggbb` or `none`), `stroke-width`, `stroke-miterlimit`,
`paint-order`, `stroke-linecap` (`butt`, `round` or `square`) and `stroke-linejoin` (`miter`
alone); and one to eight `<path>`s
(`PG_MAX_LAYERS`: `id`, `class` naming a rule, a rule may be named by several paths and each rule
by at least one, `d`, `fill-rule` `nonzero` or `evenodd`) whose data uses `M L H V Q C Z` in their
absolute and relative forms with implicit repeats; a subpath may be left open (the Ouya's A, U and
Y are open strokes, the Amazon Fire Back's arrow open filled subpaths): its fill is closed back to
its start, as SVG fills it, and its stroke keeps its two ends with their caps. A `fill:
url(#<id>)` names the one gradient a file may have: `<defs>` (no attributes, a child of the root)
holding one `<radialGradient>` (`id`; `cx`, `cy` and `r` over 0, required) or one
`<linearGradient>` (`id`; `x2` required, its default being a percentage; `x1`, `y1`, `y2` 0 when
left out; a vector of some length: the PlayStation 4 / 5 touchpad), either with
`gradientUnits="userSpaceOnUse"`, required, and `gradientTransform` of exactly one
`matrix(a,b,c,d,e,f)` that can be inverted, optional, holding 2 to 4 `<stop>`s (`offset` a number
from 0 to 1, never below the one before; `stop-color` `#rgb` or `#rrggbb`); a linear gradient's
colour at a point is its projection on the vector, clamped to the two ends. Another element (a
`circle`), a percentage, a radial attribute on the linear gradient or the other way round, attribute,
property or path command (`opacity` among them), a `stroke-linejoin` other than `miter` (the
join the reader draws, SVG's default), `objectBoundingBox` units, a ninth path or seventh rule, a path
without a rule when there are several, a line cap other than the
three, a rule or gradient nothing uses, a `url` no gradient answers, descending or out-of-range offsets, a
transform that is not one invertible matrix, an attribute on `<defs>`, an entity, more than 8192
bytes, more than 512 path commands a path or nesting deeper than 8 refuses it, each with a named
reason; the reader's buffers are bounded by those limits and by 16384 flattened points a path.

**The ink, not the viewBox.** The contributed files do not place their letters alike: the
viewBoxes are 24 x 24 (the face letters, the Nintendo and Wii Classic L and R), 40 x 24 (LB, RB,
LT, RT, ZL, ZR) and 24 x 32 (the Wii Classic b, a, y, x), and inside them the letters have
different bearings and heights (the capitals' outlines are 19.10, 19.54 or 20.00 units tall; the
lower case sit at x height or hang a descender). Fitted by its viewBox, a Wii letter came out 3/4
the size and a two-letter piece in a square box 3/5. So each piece's **ink box** is measured once
when it is read (`pgInk`): the bounds of every polygon its raster draws (the fill, the stroke's
bands, caps and miter joins, flattened finely, of every path: the union of the layers), clipped to the
viewBox; the stroke's 4 units belong to the ink. Each piece then has a **lettering height** in its file's units (`pgRefs`, per set): a
capital or ascender letter (its outline's top within a quarter of its own height of the viewBox's
top) is its own ink height, so every capital of every set fills the same height whatever its
file's units; a short letter (the Wii Classic a, x and y: their outlines start 7.63 and 7.98 units
down) takes the lettering of the set's first capital on a viewBox of its size (the b), so it keeps
its size against it (the a and x about 0.78 and 0.76 of it, the y, ascender to descender, 1.0015).
`pad_glyphs_aspect` is the ink's width over its height, `pad_glyphs_height` its height in
lettering heights; a raster, a cell and its texel rectangle are the ink box at the lettering
height asked for.

**Drawing.** A piece is rasterised at the lettering height it is drawn at (its ink box at that
size, each side rounded up to whole texels, the box's corner at the first texel's), as a browser
draws the file: the curves flattened into segments of about
2 pixels; the fill by the file's rule; the stroke built as outlines, a band of the stroke width
along every segment and a join piece at every vertex on the outer side of the turn, a miter up to
`stroke-miterlimit` and a bevel past it (SVG's `stroke-linejoin` default; the files' limit of 100
gives miters at every corner they have); an open subpath's two ends get their cap (`butt` none,
`square` a half-width square, `round` a half disc flattened as the curves are);
`paint-order: stroke` puts the fill over the stroke;
everything clipped to the viewBox (the ink box, which is the same clip). An edge within
1/65536 pixel of vertical or horizontal is made exactly so first (`polysLevel`, `PG_FLAT_EPS`):
the rasteriser's branch for an edge crossing several pixels in one scanline fails its own check
on a slope blown up by float rounding (the RS at 36, 72 .. 192 rows), and over the other 24
pictures at every height from 1 to 400 rows it moved 10 texel bytes of 8 rasters by one step.
The tolerance is a fixed one, so a raster is asked for only at the heights checked: 1 to 256 rows,
the largest atlas (`PG_MAX_PX`; `pad_glyphs_test` rasterises the stick presses at every one of
them and the rest at the nine atlas heights). A larger height is refused (the Xbox RB's outline
tripped the rasteriser's check at 981 rows).
Both layers go through stb_truetype's own scanline rasteriser
(`font.c` `ui__raster_polys`, around `stbtt__rasterize`, the step of `stbtt_Rasterize` after its
curve flattening, so the points stay floats). That rasteriser sums each polygon's signed area over
a pixel and takes its magnitude, clamped (`k = scanline[i] + sum; fabs(k) * 255`): polygons of one
orientation unite and opposite ones cancel. So every stroke piece is given one orientation, and
an `evenodd` fill's contours are turned by how deeply each lies inside the others (even depths
one way, odd ones the other), which empties a hole inside an outline: the even-odd result for
outlines that do not cross, as the letters' holes (A, B, R, a, b) are. A `nonzero` fill keeps the
file's own orientations, which is the non-zero rule for windings of one sign.
A file of several paths is as many **layers** (`PgLayer`), each drawn as above with its rule's
paint, then composited bottom to top in straight colour (each path over the ones before, as a
browser paints them in document order). A gradient fill takes its colour at each texel's centre: the
point in user units taken back through the inverse of the gradient's matrix, `t` its distance from
(`cx`, `cy`) over `r`, clamped to 0 .. 1 (SVG's default `pad`), and the two stops around `t`
interpolated in bytes. A file of one path is layer 0 alone and is drawn with the arithmetic it
always had: `pad_glyphs_test` holds every Xbox, Nintendo and Wii Classic piece's raster at 24 and
96 rows to the hash it had before the reader took gradients and more paths (the Wii Classic L2 and
R2 to the hashes of their present files; the Wii Classic L1 and R1, the pressed L and R since
December 2026, to the full-pull pictures' texels; the Wii Classic Controller Pro's eight, the plain
L and R among them, to the hashes the Wii Classic pieces had before that).

**The texels.** RGBA8, straight colour (not premultiplied), the alpha at the GS's scale (0x80
opaque: coverage 255 is 0x80), uploaded with `rd_create_texture(..., RD_TEXA_80_80)` and drawn
through `ui__draw_tex_quads` (modulate, the texture's alpha, the blend `RD_BLEND_LERP_AS`), so a
vertex colour of 0x80 draws the art as it is. A transparent texel carries the stroke's colour (the
fill's without a stroke), so bilinear filtering at the outline brings in no other colour; in a
picture of several layers a transparent texel takes the colour of its most opaque neighbour of eight
(`bleedEdges`), so the burst's edge brings in the burst's own colour.

**The cache.** One atlas per set and lettering height holds the set's pictures, the four face
buttons on one row, the four shoulders on the next and the stick presses on a third where the set
has them (a row of buttons the set has no file for is left out, and a button it lacks has no
cell), each cell its ink rounded up to whole texels
with two transparent texels around it; a request of a `pixelH` lettering is drawn from the first of
16, 24, 32, 48, 64, 96, 128, 192 and 256 at or above it (`pad_glyphs_bucket`). Each row is as tall
as its tallest cell, and an atlas whose height would be a power of two gets one more row, so the
texture filter gives it no mip chain to average cells together (`rd_upload.c` `rd__tex_chain_levels`). The
texel rectangle a caller gets is the ink's own (its right and bottom edges are not whole texels).
A stick press (L3, R3) that does not rasterise at an atlas's height is left out of that atlas
alone: its cell is cleared, `pad_glyphs_texture` gives no texture for it there (the caller draws
its word), and the eight others stay; only one of the eight failing drops the atlas, so those
pictures fall back to the disc's.
It is made
inside `pad_glyphs_texture` the first time a set and height are asked for, on the thread that
draws the menus, as the menu font's pages are. Six atlases live at most: a full cache drops the
one drawn least recently once no frame of the last four can name it, else the nearest height of
the set stands in. An atlas of another set than the one in force goes once those four frames have
passed, at the next `pad_glyphs_texture` or `pad_glyphs_set_style`; `ui_font_forget_textures`
forgets them (rd started again) and `ui_font_shutdown` destroys them, through
`ui__set_pad_glyph_hooks`, the pair beside the menu font's. A failed upload is logged once and
not tried again for that set and height until the textures are forgotten.
The source pictures have their own atlas per height in the same cache (`PG_SRC_KEY`;
`pad_glyphs_source_atlas_cpu`): one row, the L picture's cell then the R's, two transparent texels
around each, not a power of two tall; a picture that does not rasterise is left out of it (the
override then shows the set's picture or the word). It goes once no piece is overridden and the
four frames have passed.

**The completeness gate.** A set is complete when every one of the eight required pieces it has a
file for was read, and it has at least one file (`pad_glyphs_set_complete`; PlayStation always
is: the disc's own); a button it has no file for is missing, not refused, and does not count
against it; the stick presses and Select are not needed for it (a refused one leaves the set
complete without that picture, its word shown). A set's group fit (`pad_glyphs_fit_box`,
`pad_glyphs_fit_circle`) takes only the pieces it has; a missing one has no fit (0). A set that is not complete can
never be in force: `pad_glyphs_set_style` sets PlayStation instead (one line per refused set), and
`pad_glyphs_active` checks completeness again at every call. The start-up line names each set:

```
ui: button pictures: Xbox complete, Nintendo complete, Wii Classic Controller complete without l3 r3, GameCube complete without l1 l3 r3 select, Sideways Joy-Con complete without l2 r2 r3 select, Ouya complete without select, Dreamcast complete without l3 r3, First Xbox complete, PSP/Vita complete without cross circle square triangle l2 r2 l3 r3 select, Wii Remote + Nunchuk complete without r1 r2 l3 r3, Wii Classic Controller Pro complete without l3 r3, Nintendo 64 complete without l3 r3, Xbox One / Series complete, Stadia complete without l1 r1 l2 r2 l3 r3, Amazon Luna complete, Amazon Fire complete without l1 r1 l2 r2 l3 r3, PlayStation 4 / 5 complete without cross circle square triangle l1 r1 l2 r2 l3 r3, NVIDIA SHIELD complete; PlayStation: the disc's own
```

(`without` lists the buttons the set has no file for; a refused stick press adds `(l3 refused)`),
and a refused piece has its own line before it, e.g. `ui: button pictures: xbox/cross.svg refused:
the element <circle>`, the set then `Xbox incomplete, cannot be chosen (7 of 8)` (of the eight it
has files for). A refused style:
`ui: button pictures: Xbox (1) asked for, not a complete set: PlayStation's drawn`.
The source pictures have a line of their own after it:

```
ui: button pictures: the full-pull pictures (any controller): stages/l_full read, stages/r_full read
```

a refused one its reason before it (`ui: button pictures: stages/l_full.svg refused: ...`, then
`stages/l_full refused`), and an override asking for it, once: `ui: button pictures:
stages/l_full.svg asked for but refused at start (...): the button's own picture stays`.

**The API** (`port/ui/pad_glyphs.h`): `pad_glyphs_init`, `pad_glyphs_set_complete`,
`pad_glyphs_set_style`, `pad_glyphs_style`, `pad_glyphs_active`, `pad_glyphs_has`, `pad_glyphs_style_name`,
`pad_glyphs_aspect` (the ink's width over its height), `pad_glyphs_height` (the ink's height in
lettering heights: 1 for a capital), `pad_glyphs_bucket`, `pad_glyphs_texture` (the atlas, the
ink's texel rectangle, the aspect, for a lettering height); for tests and tools, CPU only:
`pad_glyphs_raster_size`, `pad_glyphs_raster` (a piece into the caller's RGBA buffer, the atlas
cell's texels exactly), `pad_glyphs_ink_box` (the ink box in the file's units),
`pad_glyphs_piece_valid`, `pad_glyphs_piece_error`,
`pad_glyphs_test_source` (a piece read from given text instead of its file),
`pad_glyphs_atlas_cpu` (the atlas's texels, cells and ink exactly as the texture holds them; the
upload is the only part left to `ICO_RD`), `pad_glyphs__test_fail_raster` (a piece's raster taken
as failed) and `pad_glyphs_atlas_count`. Without `ICO_RD` no texture is made (`pad_glyphs_texture` returns 0).
The source pictures: `PAD_GLYPHS_SRC_*`, `pad_glyphs_set_source_override`,
`pad_glyphs_source_override`, `pad_glyphs_draws`, `pad_glyphs_draw_key`, `pad_glyphs_source_name`;
for tests and tools, CPU only, as the set pieces' entries: `pad_glyphs_source_valid`,
`pad_glyphs_source_error`, `pad_glyphs_source_ink_box`, `pad_glyphs_source_raster_size`,
`pad_glyphs_source_raster`, `pad_glyphs_source_atlas_cpu` and `pad_glyphs_test_source_picture`.

### The setting

Options > Controls > **Button pictures** (`UI_OPT_BUTTON_PICTURES`, after Vibration and Light bar and before
Hold type, on the title and the pause menu, every disc and platform; note
`UI_STR_BUTTON_PICTURES_NOTE`) holds `[input] button_pictures` (`port/game/options.h`
`ico_opt_button_pictures`: -1 Auto, else the style's number). Its logic is `port/ui/settings_pads.c`
(settings.c has its case lines only):

- `ui_settings_pads_frame` resolves the style in force and calls `pad_glyphs_set_style` with it on
  every call (cheap; it lets another set's atlases go): the chosen set, or under Auto the kind of
  the controller pressed last (Xbox, Nintendo, GameCube, Sideways Joy-Con for a single Joy-Con,
  else PlayStation; keyboard, mouse and touch give PlayStation; Wii Classic, Ouya, Dreamcast,
  First Xbox, PSP/Vita, Wii Remote + Nunchuk, Wii Classic Controller Pro, Nintendo 64 and Xbox One
  / Series only by hand). `port/ui/ui_host.c` calls it from `ui_host_vsync`, at the
  frame's quiescent point after the pump read the pads and before the next step draws the menus and
  prompts and the next present draws the photo and touch overlays, and once from `ui_host_init` for
  the first frame; so a style chosen by hand or by Auto is in force before the frame's first
  picture, in play as in Options. A change of the style or of where it came from logs `controls:
  button pictures: Xbox (Auto, the last pad used), change 2` (the first 8, then every 100th).
- Then the full-pull pictures, each of the eleven pieces (Cross, Circle, Square, Triangle, L1, R1,
  L2, R2, L3, R3, Select): the piece shows the full-pull L (R) picture (`pad_glyphs_set_source_override`) when
  all hold: Trigger stages is On (`[input] trigger_stages`), the last press came from a pad
  (`ico_input_last_press_from_pad`, [INPUT.md](INPUT.md#devices): a key, a mouse button or a touch
  ends it, a pad's press brings it back) and the first gamepad source of the piece's PS2 button
  (`ico_bindings_pad_first_source`) is `lefttrigger_full` (`righttrigger_full`); whatever the style
  in force, PlayStation included, and whatever the pad. Otherwise the override is cleared. A change
  logs `controls: button pictures: R1 shows the full-pull R picture (righttrigger_full is its first
  controller button, Trigger stages On), change 1`, and its end, with why, `controls: button
  pictures: R1 shows its own picture again, not the full-pull R picture (Trigger stages Off),
  change 2` (or `its first controller button is no full pull`, or `the keyboard, the mouse or the
  touch screen was used last`), the first `UI_PADS_FULL_LOG_FIRST` (16) changes, then every
  `UI_PADS_FULL_LOG_EVERY`-th (100). ctest `settings_stages` (over the `ICO_PAD_FAKE` fake), `ui`
  (a prompt row draws the source picture, its own draw key) and `settings_render` (the prompt line,
  photo mode's panel, the touch buttons unchanged; `settings_pad_glyphs_r_full.png`).
- A set `pad_glyphs_set_complete` refuses reads as Auto (`ui__pads_choice`; `controls: button
  pictures: Xbox is not a complete set: Auto`, once a set), and the row's stepping skips it
  (`ui__pads_step`: Auto, PlayStation, Xbox, Nintendo, Wii Classic Controller around).
- The value text is the set's name (names, not translated) or `Auto (Xbox)` with the set Auto
  picked (`ui__pads_text`); the key is written in memory at each step and saved with the page.

Not covered: button names in sentences and on the Remap page, and pictures for Start, Select, the
sticks and the d-pad.

### Where the pictures are drawn

While a set is in force (`pad_glyphs_active`), the art takes the place of the disc's picture of the
eight buttons wherever the port or the game draws one; the two menu arrows (the Options values')
stay the disc's, and with PlayStation in force nothing changes at all, except a button that shows a
full-pull picture ([The setting](#the-setting)): the callers ask `pad_glyphs_draws(glyph)`, so that
one button is drawn as the art is under any style, with its own draw key (`pad_glyphs_draw_key`).

**The menus' rows** (`port/ui/layout_ext.c`). A row shows a button when it is a port glyph row of
one (`lt_ext_add_glyph`: the prompt lines of `ui_hint.c`, the model viewer's among them, and the
Settings pages' prompts), or a game row whose texture file (`texFileNo`) and texel rectangle are
those of the running disc's source row for that button (`port/core/region_<slug>.c`, `.glyph`): so
the save prompts, Button Configuration's columns and every copy of their rectangles are found on
each disc from the disc's own tables, with no list of rows per disc. The tables are loaded from the
disc at run time, so the match is made from them at each call (`lt_ext_glyph_of_row`, eight
comparisons) and never goes stale. Such a row is a text row (`lt_ext_is_text_row`), and the
layout's text hook (`lt_ext_draw_text_row`, and `lt_ext_draw_row`'s glyph branch for a port row)
draws the art in the box `display_texture` gives the disc's sprite (`lt_ext_art_fit`;
`lt_ext_glyph_box` and every row's place stay the disc's). **The rule, everywhere a picture is
drawn:** the piece's ink box is fitted inside the button it stands on (as large as fits, its shape
kept) and centred on it, and nothing of it lies outside that button. The size follows the button,
never the text beside it. The four face pictures of a set are fitted by one scale, and the four
shoulder pictures by another (`pad_glyphs_fit_box` / `pad_glyphs_fit_circle`: the largest scale
at which every one of the four fits a button of this shape and size), so on same-sized buttons
the A is not bigger than the B. The files allow that for every set; the Wii Classic Controller's
face letters are lower case, so at one scale its a and x come out x height against its b and y.
Because the scale is set by the group's tightest piece, the others are a little under their own
largest fit: the two-letter shoulder pieces (RB is the widest, 1.7 times as wide as tall) set it
for the shoulders, so a Nintendo L or R is drawn at ZR's lettering.

| Where | The button |
|---|---|
| Menu rows: the prompts, Button Configuration's columns (game rows) | the disc picture's sprite box (`display_texture`'s; on the PAL disc 31 x 28 units for a face, 39 x 28 for a shoulder) |
| The prompt lines (port glyph rows, `ui_hint.c`: Settings, the gallery, the model viewer) | the glyph row's box (`lt_ext_glyph_box`) |
| Photo mode's panel (`photo_ui.c` `hudArt`) | the disc picture's box at the panel's size |
| The touch buttons (`touch_ui.c`) | a round button: a circle of `UI_TOUCH_ART_ROUND` (0.8) of its radius, the ink box's corners inside it; a key: a box of `UI_TOUCH_ART_KEY_W` x `UI_TOUCH_ART_KEY_H` (0.8 x 0.7) of its size; each also a pixel inside the ring or frame |

The touch margin: the ring is 0.4 of the layout unit thick; a face's radius is 5.5 units times the
editor's scale (0.7 to 3.0), so the ring is 10.4 % of the smallest face's radius and 2.4 % of the
largest's, and the 0.8 circle keeps the stroke 9.6 % to 17.6 % of the radius off the ring (keys:
7.9 % of the smallest key's height and 5.2 % of its width). As shares of the button, the
picture scales with the size setting, the editor's per-button scale and the output's resolution:
half the button, half the picture.

The colour is the sprite's as the game computed it (the fade, the half colour of a row another
item dims, the reduction), the game's blend for the label pass, and the glow passes additive in
the stretched box as the glow sprite. The 2001 builds' inset sprite box is fitted the same way. The
art is rasterised at the size it has in the row's own box at the picture's scale (the GS
frame's lines per y unit times the scene's scale, as the menu text's strips), for the label and
glow passes alike, so a glow is the same picture stretched. A game row's texture is
still transferred, as for the menu text table's rows. When no atlas can be made the row keeps the
disc's path (`lt_ext_is_text_row` asks for the texture first).

**Photo mode's panel** (`photo_ui.c`) and **the touch overlay** (`touch_ui.c`) draw on the output:
the art fitted and centred on its button there (the table above), rasterised at the size it is
shown at in output pixels.
`lt_ext_glyph_available` (a set in force or a full-pull picture, `pad_glyphs_draws`, or the disc's
texture there) decides whether the panel
shows a picture or the button's name; the touch overlay needs no sheet in its slot for the art.
Touch input itself counts as PlayStation under Auto, so the touch overlay shows another set only
when the player picked one.

## Popups

`ui_popup_push` queues a title and body (eight at most); one shows at a time, sliding in from the
right edge of the 4:3 picture for 0.3 s, held for 4 s, sliding out for 0.3 s, counted in
[vsyncs](ARCHITECTURE.md#terms) by `ui_popup_vsync` at the rate the window host passes before each
call, `ico_host_vsync_hz()` (15, 200 and 15 at 50 Hz; 18, 240 and 18 at 60 Hz, the Japanese disc's
and the European disc's 60 Hz mode; `port/ui/popup.h` (`UI_POPUP_QUEUE`, `ui_popup_set_vsync_hz`,
`ui_popup_slide_vsyncs`, `ui_popup_hold_vsyncs`), 50 Hz by default in the tests). Achievements, photo mode, the model viewer, the Graphics driver page and
Extras > Add to Steam, Add to the applications menu, Export textures and the backup rows push them (`port/ui/settings.c` (`steamAdd`, `texExportEnd`); `port/ui/settings_desktop.c` (`ui__desktop_press`); `port/ui/settings_backup.c` (`ui__backup_press`, `ui__backup_vsync`)); `ui_popup_title` and `ui_popup_body` give the one showing (tests). They are drawn on the
presentation overlay (`rd_set_present_overlay`) at every [present](ARCHITECTURE.md#terms), after the
box blit and at the output's resolution: outside the game's frame, so a frame the GS keeps never
shows one twice, and never mirrored (`port/ui/popup.h`, header comment; `port/ui/ui_host.c`
(`hostOverlay`)). The panel's text uses the menus' look with the full rim and room for it. The
sizes are `port/ui/popup.h`'s `UI_POPUP_*` in one place: the title at 22 and the body at 18 grid
units, 10 units of padding left and right, 13 above and below (the text's dark halo needs it:
11 let it spill), 2 between the title and the body, a panel at least 160 units wide and 18 in from
the picture's right edge; a body line holds `UI_POPUP_BODY_WIDTH` (584 units), and the Graphics
driver page wraps its long answers to it (`port/ui/settings.c` (`gpuFolderPopup`)).

The panel is as wide and as high as its text, from grid line 30 down; the grid is 452 y units
high (half field lines, `port/ui/font.h`) and the screen its lines 2 to 450, so the longest
popup, the Chromebook notice of a title and eight body lines, ends on line 243.5 (265.7 with the
Korean disc's lettering), a little under the middle of the screen. Across, the panel stops at 604
units, and no line may be wider than its inside: at the push a title or a body line wider than
`UI_POPUP_BODY_WIDTH` at its size is broken, Japanese and Korean text by `wrapWide` and any line
still too wide at its last space that fits (`wrapSpaces`: a sentence pushed as the title, such as
the renderer and graphics card answers with their names put in, or a body line written longer
than the panel in one language). A title of several lines moves the body down by them
(`panel`). A line that fits is left as written, so a popup that was inside its panel has the
lines and the box it had. `ui_popup_title` gives the title as pushed, `ui_popup_title_shown` and
`ui_popup_body` the lines as shown. A popup has no button prompt: it leaves by its time. Ctest
`settings_adapter` and its disc runs (`testPopupsFit`) hold every popup the port pushes, made as
its call site makes it, in every language with the disc's lettering: the box inside the screen,
every line inside the box across and down, the text whole.

`ui_popup_push_held` queues one held for a time of its own (`ui_popup_push` is it with 4 s). The
notice after F12 (above, 8 s), the start guard's, and the start's notice that the processor draws
every picture (issue 243), held 20 s
(`UI_SOFT_NOTICE_SECONDS`) of real time, since such a popup's age comes from the window's clock
(`ui_popup_set_clock`, set by `ui_host_init` to `SDL_GetTicksNS`; the device the notice is for
steps the game a few times a second, where 20 s of counted vsyncs would be minutes), from the
first `ui_popup_vsync` that shows it; without a clock (the tests, the headless build) and for
every `ui_popup_push` popup the vsyncs are counted. Pushed once a run by `port/platform/window_soft.c`, its words from
`port/ui/soft_notice.c` (`ui_soft_notice_title`, `ui_soft_notice_body`: the general text, or on a
Linux desktop the cause's: the ChromeOS flag in three numbered steps (the flag, the page's
Restart button not to be pressed since Linux apps may show no window after it, the Chromebook off
and on again), the graphics chip there and no way to it in use (send the log to the issues
address), a Graphics API chosen by hand (Automatic, the game started again), a next start that
may use the chip (PLATFORM.md has the cases), or the cause not known (send
the log); [BACKENDS.md](BACKENDS.md#the-window-and-the-order-the-backends-are-tried-in)).
It never waits for a button, so a start that nobody watches goes on. The same notice is shown
again from Options > Graphics > Why is the game slow? (`UI_OPT_GRAPHICS_SOFT_WHY`,
`UiGraphicsHost.softNotice`, `window_soft_again`: the body for the cause found on this system,
held 20 s again; not queued a second time while one with its title is showing or waiting,
`ui_popup_has_title`; a log line `window: the processor's notice asked for again ...`). The Latin bodies are broken
into lines by hand (`\n`) to fit `UI_POPUP_BODY_WIDTH`; Japanese, Korean and Chinese wrap.

A Japanese body wider than the panel takes line breaks
([Strings and languages](#strings-and-languages)); a title is one line. `[dev] popup_test` queues a test popup from Main tick 100 and every
150 ticks after (`ui_popup_dev_tick`).

## Hints and lists

### Hints

A `UiHint` is a line of button prompts: each item one or two of the game's glyphs followed by a
word, or a word alone, centred across the screen; the words are port rows, the glyphs glyph rows.
`ui_hint_layout` measures the words in the current language and places the items, setting a line
wider than 600 units smaller, glyphs and words alike, down to 60 % (`port/ui/ui_hint.h`
(`UI_HINT_WIDTH`, `ui_hint_layout`)). The music gallery's transport, the Characters viewer's prompts
and the model viewer's lines use it.

### Lists

`ui_list` is a window of eight slots over a list of N items, for the Achievements, Remap and Music
pages. A page describes its data with `UiListDef`: `count`, `fill` (a slot's label and up to two
columns, literal or string id), and optionally `heading` (shown, never selected), `input` (a press
on an item) and `decorate` (the page's own rows) (`port/ui/ui_list.h` (`UI_LIST_SLOTS`,
`UiListDef`)). The cursor moves on the slots through their item links; at the first or last slot
the list scrolls, wrapping at the ends as the Options screen's rows do, and a cursor landing on a
heading moves on in the direction it came from. The rows are port rows made with
`ui_settings_add_row` (`port/ui/ui_list.h`, header comment).

Every list has the window's two marks, as the Options pages have (issue 255: the lists had none,
so Remap controls gave no sign of the rows under its eighth): `ui_list_build` adds a ▲ and a ▼
(`UI_LIST_MARK_W` 20 wide, dim, not selectable, the pointer roles `LT_POINTER_UP` and
`LT_POINTER_DOWN`) `UI_LIST_MARK_GAP` 8 right of the columns' right edge, or left of the labels
where that would pass the menu's 640 (Achievements and Music at x 608, the model viewer's animation
list at 384). Beside a right column set to the left (Remap controls' gamepad names) they stand the
gap after its widest text instead: `markPlace` measures the heading (`UiListStyle.head`) and every
item, in view or not, at each refresh, so they stay put while the list scrolls or a capture shows
its dots (`UiListSlot.standIn`); text wider than the box sends them left of the labels.
`ui_list_refresh` shows the up mark beside the first
slot while items above are out of view and the down mark beside the last shown slot while items
below are. A list of eight items or fewer shows neither. `ui_list_marks` gives the two properties;
a Settings list page reports them through `ui_settings_page_marks` like any page, and
`ui_settings_page_list` gives a page's list to the tests.

### Remap controls

The Remap page (`UI_PAGE_REMAP`) lists Ico's 24 pad targets in `kRemapPadOrder`
(`port/ui/settings_remap.c`), then the heading "Shortcuts" (`UI_STR_REMAP_SHORTCUTS`, the list's
`heading` callback `remapHeading`: shown, never selected, the cursor passes it), the four shortcuts
(Save state, Load state, Save states page, Achievements page: [INPUT.md](INPUT.md#the-shortcuts)),
Ask Yorda for a hint last on the discs with hints, then Reset to defaults and Back, with the
keyboard and mouse in one column and the gamepad in the other. One mapping from an item to a target
or the heading, Reset or Back (`ui__remap_item`, `ui__remap_items`, `ui__remap_heading`: after the
Player row and Yorda's view, which the kb2 calls take first, and no heading in Yorda's view) serves
`remapFill`, `remapInput` and `remapHeading`. Cross starts a capture (`ui_remap_capture_start`:
the next key, mouse button or gamepad source is bound by `ico_bindings_assign`; a shortcut row that
loses its source is left empty, not swapped), Square clears a row (`port/ui/settings.c`
(`remapFill`, `remapInput`)). Reset to defaults puts F5, F9 and F6 back on the shortcuts.

With Controls > Keyboard for player 2 on (`[input] keyboard_p2`, [INPUT.md](INPUT.md#the-keyboard-for-player-2)),
the page gains a first row, Player, whose value is Ico or Yorda; Left, Right or Cross on it
changes the view (its status line says so; `settings: remap controls: Yorda's keys` is logged).
Each entry to the page opens on Ico's view (the `first` branch of the page step in `settings.c`
calls `ui__kb2_set_yorda(0)`), so a page left on Yorda's view does not reopen there. A key
captured for one of Ico's rows is taken off Yorda's rows (the switch on or off) (`ui__kb2_assign`,
[INPUT.md](INPUT.md#the-keyboard-for-player-2)).
Ico's view is the page as before, one item lower. Yorda's view lists her rows (`ico_kb2_rows`: Left
stick Up, Down, Left, Right, Walk, Cross, Circle, Triangle, Square, R1), her keys in the Keyboard
column ("-" for none; her table starts empty) and in the Gamepad column the gamepad's sources of
that target (her controller reads Ico's gamepad table; Walk has none), then Reset to defaults,
which clears her keys only, and Back. Her capture takes a key alone (a gamepad source or a mouse
button is skipped, the prompt says "Press a key for Yorda…"); the capture's target carries
`UI__KB2_TARGET` and `ui__kb2_assign` binds it with `ico_kb2_assign` (`port/ui/settings_kb2.c`).
With the switch off the page is Ico's alone, as before. A third column was not used: at 4:3 the
label and two columns already fill the 600 units, and the second keyboard has no mouse column.
`settings.c`'s remap page calls `ui__kb2_count`, `ui__kb2_fill`, `ui__kb2_input` and
`ui__kb2_status` first; they live in their own file for the 256 KiB cap.

A gamepad source's name on the page, in both players' views, is `ui__pad_source_name`
(`port/ui/settings_remap.c`): `UI_STR_PAD_*` by the source's position (`ICO_GP_*`; the extra
buttons `UI_STR_PAD_MISC1` .. `MISC6` after R2, the full pulls `UI_STR_PAD_L2_FULL` and
`R2_FULL` after the right stick, a `_Static_assert` keeping the two orders in step), and the plain
triggers as `UI_STR_PAD_L2_HALF` / `R2_HALF` ("L2 (half)", "R2 (half)") while `[input]
trigger_stages` is on. The extra buttons and the full pulls have no button picture.

### Trigger stages

Options > Controls > **Trigger stages** (`UI_OPT_TRIGGER_STAGES`, after Button pictures and before
Hold type, Off / On, note `UI_STR_TRIGGER_STAGES_NOTE`) holds `[input] trigger_stages`
([INPUT.md](INPUT.md#trigger-stages)). It is shown only while the query set by
`ui_settings_set_trigger_stages_query` answers 1 (`port/ui/settings_stages.c` (`ui__stages_shown`));
`port/platform/window_host.c` sets it to `ico_input_sdl_axis_trigger_present` (a connected pad
with a trigger on an axis, on Android and the desktop) and clears it at shutdown, and the tests
give it `ico_pad_caps_any_axis_trigger` over the `ICO_PAD_FAKE` fake. NULL hides the row. A hidden
row keeps its saved value, which still applies. The step (`ui__stages_step`) changes the live
table (`ico_input_live_bindings`), so it applies on the next vsync, and marks the bindings to be
written when the page is left (`ico_input_write_bindings`: the key only when it differs from the
default or is already in the file). With a touch screen and a pad with analog triggers and a light
(Light bar shown too) the pause menu's Controls page has twenty-two rows and scrolls ([The window](#the-window));
the test walks it in all eleven languages (`UI_LANG_TABLES`, the community translations too). ctest
`settings_stages`.

### RetroAchievements

RetroAchievements lives in Options > **Achievements** (every platform, title and pause; Main
has no row of its own), whose list is the one list of achievements: RetroAchievements' 32 for ICO
in the set's order ([GAME_FEATURES.md](GAME_FEATURES.md), `port/game/achievements.h`), each row
with the game's own mark and the account's. The list (`kAchDef` in `settings.c`, its own style in
`buildListPage`: the label 40..370, column A 380..480 and column B 490..600 centred, under the heads
`UI_STR_ACH_COL_GAME` and `UI_STR_ACH_COL_ACCOUNT` at y 32, the slots from y 50) is item 0 the
pop-ups switch, then the items `settings_ra.c` serves through `ui__ach_items`, `_fill`, `_decorate`
and `_open` (k counted from 0), then Back:

| item | label | column A | column B | status line |
| --- | --- | --- | --- | --- |
| k 0, the account row | `UI_STR_RA_NOT_AVAILABLE` (no host, or the host's UNAVAILABLE), `UI_STR_RA_ACCOUNT_SIGN_IN` (signed out, failed), `UI_STR_RA_SIGNING_IN` or `UI_STR_RA_ACCOUNT` with the name | | "N / M" with the set loaded | `UI_STR_RA_UNAVAILABLE`, `UI_STR_RA_SIGN_IN_NOTE`, the set's line (`UI_STR_RA_GAME_*`) or the failure |
| k 1 .. 32, the rows | the title (cut with "…" where even the label's 60 % shrink leaves it wider than the box) | `UI_STR_ACH_MARK_ON` (●) earned in the game, else `UI_STR_ACH_MARK_OFF` (○) | the account's: ● unlocked, ○ locked, `UI_STR_ACH_MARK_NONE` (–) not signed in or not checked (another disc, the set loading, or one rc_client does not check) | the notes first (never cut): `UI_STR_ACH_NOT_ON_DISC` (`ico_ach_on_disc` 0), `UI_STR_RA_ACH_NOT_CHECKED_NOTE` (not checked with the set `ICO_RA_GAME_READY`: switched off by RetroAchievements), `UI_STR_ACH_FROM_ACCOUNT` (`local_from_account`); then the description and `UI_STR_RA_ACH_POINTS` |

The rows are the host's merged ones (`UiRaHost.rowCount` and `row`: `ico_ra_host_row_count` /
`ico_ra_host_row`, [RA.md](RA.md)): the port's mark and RetroAchievements' mark of the same id, the
server's text with the set loaded (`text_from_server`), the port's English copy otherwise. Without
a host, or before it has rows, the page reads the port's list itself (`ico_ach_state`,
`ico_ach_title_str`, `ico_ach_desc_str`, `ico_ach_points`, `ico_ach_from_account`), the account's
mark not available. The header reads "Achievements   Game N / 32" and, signed in with the set
loaded, "   Account N / M" after it (the host's status counts). The status line keeps the notes'
two lines (a longer server text is cut with "…"). The server's text is drawn and measured with the
menus' font as the unlock notice's is (`popup.c`); a character no font of the port has draws as
'?', logged once (`font.c` `noteMissing`). Text only: badges would need each picture downloaded
from the server (one request each, on the network queue), decoded (PNG), kept in a texture cache
and drawn as a port row's picture.

Cross (or a click or tap) on the account row opens the sign-in page, **RetroAchievements**
(`UI_PAGE_RA`, `s_pages[UI_PAGE_RA].parent` is `UI_PAGE_ACHIEVEMENTS`), a page with its own proc
and rows (`port/ui/settings_ra.c`, built by `ui__ra_build` after the Save states page;
`s_pages[UI_PAGE_RA]` has no table rows, so the `MAX_ROWS` tables are untouched and `settings.c`
only builds it and hands its Back to `ui__settings_leave_page`). Its Back returns to the list as it
was (`ui__ra_ach_back`: the entry skips `ui_list_reset`), the cursor on the account row; the next
entry from Main starts on the first row again. Its host is ra_host.h's calls (`UiRaHost`: `status`,
`signIn`, `signOut`, `rowCount`, `row`; [RA.md](RA.md)), which `port/platform/window_host.c`
installs with `ui_settings_set_ra_host` and clears at shutdown; without one the page is the
unavailable one. The proc reads the status once a tick and shows, by state:

| state | rows |
| --- | --- |
| `ICO_RA_HOST_UNAVAILABLE` (or no host) | `UI_STR_RA_UNAVAILABLE`, Back |
| `ICO_RA_HOST_SIGNED_OUT` | `UI_STR_RA_ABOUT`, User name, Password, Sign in (greyed while a field is empty), Back |
| `ICO_RA_HOST_SIGNING_IN` | `UI_STR_RA_SIGNING_IN` with the name, Back (it cancels nothing) |
| `ICO_RA_HOST_SIGNED_IN` | `UI_STR_RA_SIGNED_IN` and the set's line (`UI_STR_RA_GAME_*`: none yet, loading, N of M, no set, not fetched), Sign out, Back |
| `ICO_RA_HOST_FAILED` | `UI_STR_RA_FAILED` with the host's message (`UI_STR_RA_FAILED_PLAIN` without one), User name, Password, Sign in, Back; the cursor on Password |

The state's text is one text row wrapped to the page's width at the note size (four lines at most
in every language). Sign out takes a second press (the label becomes `UI_STR_RA_SIGN_OUT_AGAIN`);
moving off the row forgets the first, as Extras > Restore from a backup's confirmation does. The
state's changes are logged (`settings: RetroAchievements: <state>`).

**Text entry.** Cross, a click or a tap on User name or Password starts typing into it: the fields
move to the page's first two slots (so a phone's keyboard below leaves them in sight), Sign in, Back
and the text hide, and Done (`UI_RA_ROW_DONE`, `UI_STR_RA_DONE`) takes Back's slot. How the
characters come is the window's answer to the page's text query
(`ui_settings_set_ra_text_query`, asked once a tick while typing, logged when it changes):

- `UI_RA_TEXT_SYSTEM`, the platform's keyboard: nothing more on the page; the cursor waits on Done
  with no links (the layout's current item, which keeps it an item for the pointer). Cross or a
  click on Done, Triangle, the back button, Start, Escape or Enter ends typing; Square deletes; the
  pad moves nothing. `ui_settings_ra_text_system` is 1.
- `UI_RA_TEXT_GRID` (or no query: the tests, the headless build): a character grid of 13 columns
  and 8 rows shows three rows at a time (`UI_RA_GRID_*`, 39 cell rows reused as the view scrolls; ▲
  and ▼ mark rows out of view) with a hint row (Cross Type, Square Delete, Triangle Done). The
  game's cursor code moves left and right through the cells' links (in a loop); the proc moves up
  and down (in a loop, the column clamped to the shorter last row) and types, deletes and ends
  typing (the back button or Start). Done's Up and Down link to the grid's cell (a row with no
  links that no row names is no item for the pointer: `ui_mouse_geom.c`); a click or Cross on it
  ends typing, Up or Down from it puts the cursor back on the cell. A fallback while typing moves
  the cursor from Done to the cell.

Enter on the user name goes on to the password; Enter on the password signs in when the name is
there and a password typed (with no name it goes on to the user name; with no password the cursor
waits on the greyed Sign in). Tab goes to the other field.

The characters: the grid is the 95 printable ASCII characters, the space a wide cell of its own. A
user name takes them without the space; a password takes them with it and, from a keyboard or a
paste, any other character but a control one (a password is never drawn: a dot a character,
U+2022); a control character (a pasted line's end) is skipped; anything else, or a full field
(`UI_RA_USER_MAX`, `UI_RA_PASSWORD_MAX` bytes), is refused with a line under the fields
(`UI_STR_RA_REFUSED`, `UI_STR_RA_FULL`). The user name is ASCII so the menu font always has it.

The window build's side is `port/platform/window_text.c`. Its `window_text_query` answers
`UI_RA_TEXT_SYSTEM` where SDL reports a keyboard (`SDL_HasKeyboard`) or on-screen keyboard support
(`SDL_HasScreenKeyboardSupport`: Android and iOS, Steam's keyboard), else the grid, and the grid
after a start that failed. Once a pump (`window_text_sync`) it turns SDL's text input on while
`ui_settings_ra_text_field` names a field, however typing began
(`SDL_StartTextInputWithProperties`: `SDL_TEXTINPUT_TYPE_TEXT_USERNAME` or
`SDL_TEXTINPUT_TYPE_TEXT_PASSWORD_HIDDEN`, `SDL_CAPITALIZE_NONE`, autocorrect off, one line), its
input area the field's box (`ui_settings_ra_text_area` through `ui_mouse_grid_box_unit` to window
coordinates). On Android and iOS `SDL_HINT_ENABLE_SCREEN_KEYBOARD` is set to "1" first, so the
system's keyboard opens every time (SDL's default "auto" keeps it closed while a keyboard is
attached); a computer keeps "auto" (and Steam sets `SDL_HINT_ENABLE_STEAM_SCREEN_KEYBOARD` itself in
Big Picture). While it is on, `window_text_event` takes `SDL_EVENT_TEXT_INPUT`
(`ui_settings_ra_text_input`: typed text and a phone keyboard's own paste) and every key press but
F1 to F12 and Alt+Enter, and the releases of the presses it took: Backspace (repeats too), Enter
(a phone keyboard's Done), Escape and Android's Back, Tab (`ui_settings_ra_text_key`), Ctrl+V,
Cmd+V and Shift+Insert (the clipboard's text, the copy wiped before `SDL_free`). The text input
ended by the system, or a phone's keyboard hidden (`SDL_EVENT_SCREEN_KEYBOARD_HIDDEN`) and not shown
again within four pumps, ends the typing as Escape does.

**The password** lives in `settings_ra.c`'s buffer only while the page is up. It is never drawn
and never logged. Every byte is wiped through a volatile pointer right after the host's sign-in call
and whenever the page closes: Back (`pageClose`), another layout taking the screen
(`ui__ra_vsync` from `ui_settings_vsync`) and a rebuild (`ui__ra_reset`). The user name is wiped
with it. Budget: about 58 rows and one layout of the layout extension (`settings_test` keeps its
margin). ctest `settings_ra` (and `_jpn`, `_kor`, `_cn`), over a fake host with 32 fake merged rows.

## The touch overlay

`touch_ui.c` draws the touch controls of `port/input/touch.h` on the output from the copy the
device layer takes once a vsync: each button a translucent disc or key, the D-pad one cross, the
game's own button pictures on them (sprites in output pixels, fitted to the shape; below), or
another controller's while a set is in force
([Where the pictures are drawn](#where-the-pictures-are-drawn)), words on Select, Start, L3 and
R3 (`UI_STR_PAD_L3` / `_R3`; with Xbox or Nintendo in force L3 and R3 carry the LS and RS
pictures instead, [Button pictures](#button-pictures)) and any zone whose picture was never seen
yet, the left stick's ring, run
ring and knob, the look pad's ring and dot, a held button brighter (`port/ui/touch_ui.h`, header
comment). L3 and R3 are drawn only while their settings put them on the layout (`IcoTouchLayout
.absent`, [INPUT.md](INPUT.md#touch)); left out, not even the editor draws their dashed outline,
so with both settings off the picture is the one before the two buttons. It draws only while the copy's opacity is above
0. It is on the presenter's top layer (`rd_set_present_overlay_top`), never through the CRT
filter (`port/ui/ui_host.c` (`hostOverlayTop`)). [INPUT.md](INPUT.md) has the touch input.

### The disc's pictures through loads

The game's pictures of the eight buttons (Cross, Circle, Square, Triangle, L1, R1, L2, R2) live
on its sheets (`lt_ext_glyph_texture`'s slot: `buttons` and the menu sheet on the European disc),
which are in their texture slots only between loads: during a room load or a switch between a
stage and the menus the slot is empty or holds another texture, and `sheetLoaded` (the slot's name
against the glyph row's `texFile`) keeps that texture from showing. So the overlay keeps a copy of
its own (`discCopyRefresh`, each draw before the buttons): when a picture's sheet is in its slot
and its rd texture is not the one last looked at (the first sight, a reload, a texture pack's
picture arriving), the picture's texel rectangle is read from the texture's CPU copy
(`rd_texture_texels`, `port/render/rd.h`: the texels a draw samples, and their alpha's
`RdTexSrc`) and, when it differs from the copy held (a reload of the same sheet copies nothing),
the copy is replaced and handed to `pad_glyphs_disc_store`. That packs the pictures into one
atlas of the button pictures' cache (`port/ui/pad_glyphs.c` key `PG_DISC_KEY`, a seventh slot:
the same eviction four frames after its last draw, the same failed-upload rule and the same
lifetime, `ui_font_forget_textures` when the device is made again and `ui_font_shutdown`; the CPU
copy stays, so the atlas is made again from it at the next draw), sampled as the sheet it came
from (`rd_create_texture_src` with the sheet's `RdTexSrc`). From then on the buttons draw from the
copy (`pad_glyphs_disc_texture`), loaded or not, with the same texel rectangles half a texel in,
so the pictures are the sheet's. A picture never yet seen loaded, and not in the file an earlier
start kept (below), shows the button's word. The copy is of one disc: it is dropped when the
running disc changes (`ico_region_cur`).
A sheet whose decode is still queued reads as zeros and is tried again at the next draw.

A texture pack's picture of the sheet keeps no CPU copy (`rd_texture_texels` returns -1): those
pictures are dropped from the copy, drawn from the slot while it is loaded (the pack's picture)
and the words stand in during loads; while the pack option is on such a sheet is not copied again
at its reloads (until the pack's picture arrives the slot holds the game's own), and with the
pack off the game's pictures are copied again at the next sight. The pictures of one atlas share
one alpha source format; a picture of another drops the ones kept apart from it.

Logged when a copy is made or changes, never per draw:
`ui: touch controls: 8 button pictures copied from the game's sheet (buttons, menu_PAL_02), 8
held: the buttons keep them through loads`, `ui: touch controls: N button pictures dropped from
the copy, M held` and `ui: touch controls: 4 button pictures are a texture pack's picture (sheet
"buttons"): drawn while it is loaded, the buttons' words during loads (no copy is kept of a pack's
picture)`.

### The disc's pictures from a start's first draw

The game loads its button sheet only at the title, so on every start the copy above was empty
through the opening logo screens and the buttons showed their words there. On the systems with
touch controls the copy is therefore kept in a file between starts (`port/ui/touch_disc_cache.h`,
the pattern of the start-up screen's title letters): `<user folder>/icon/touch-<disc id>.bin`,
one per disc, 25 to 29 KB for a disc's eight pictures (a 56-byte header, a 48-byte record per
picture with its rectangle and sheet name, then the texels).

- **Read:** at the overlay's first draw of a start (`discCacheLoad`, where the copy is given up
  for a new disc), inside the draw: one small local file, its time in the log line. What it
  gives is a copy like any other, drawn through `pad_glyphs_disc_texture`; the draw asks the copy
  before the sheet's slot, because the game's table names the slot only once the sheet has loaded.
- **Key:** the disc's id, the format's version (`UI_TOUCH_DISC_CACHE_VERSION`), whether the
  texture pack option was on when it was written, and each picture's rectangle on its sheet,
  which must be the running disc's own (`IcoGlyphRow`); the bytes after the header are under an
  XXH3-64. A file that is missing, damaged or of another key is not used: the words show until
  the sheet loads, as on the first start, and the file is written again then.
- **The sheet's content:** checked when the sheet loads, by the comparison above: texels that
  differ from the copy replace it and the file is written again; the same texels write nothing.
- **Written:** each time the copy held changes (`discCacheWrite`: the first start's copy, changed
  pictures, pictures dropped), to a `.tmp` beside it moved over the old file, with no sync of the
  file or its folder (a file cut short by a power loss fails its hash and is written again).
- **Texture packs:** as above, a pack's picture is never copied, so never kept: those buttons
  show their words through the opening and during loads, and the pictures the pack leaves alone
  are kept. A file written with the option in its other state is not used, so turning the option
  on never shows the game's pictures where the pack's will be.
- **Other systems:** no folder is named (`ui_touch_set_disc_cache_dir`, called by the window host
  on Android and iOS only), so no file is read or written.
- **The first start:** the disc is not there before the game's own mount on a first start
  (`port/data/early_disc.h`), and reading the sheet from the disc would need the game's file
  table, the pack's index and the renderer's own decode to give the same texels, so the sheet is
  not read at the start: the words show on the first start until the title, and on the first
  start after this file was introduced or refused.

Logged once a start, and at each write: `ui: touch controls: 8 button pictures from the file an
earlier start kept (<path>, 25400 bytes, 0.1 ms): the buttons show them from this first draw`,
`ui: touch controls: no button pictures kept from an earlier start (<path>): the buttons' words
until the game loads its sheet`, `ui: touch controls: the button pictures kept from an earlier
start were not used (<path>: <why>): the buttons' words until the game loads its sheet, the file
written again then` (why: `damaged (...)`, `another disc's (...)`, `another version's (...)`,
`written with the texture pack option on` or `off`, `another layout's (...)`), `ui: touch
controls: 8 button pictures kept for the next start (<path>, 25400 bytes, 0.2 ms)` and `ui: touch
controls: the button pictures could not be kept for the next start (<path>): ...`.

Another controller's pictures (a set in force, `drawArtGlyphs`) are the port's own textures and
never depended on a sheet: they show through loads as before. The other users of the disc's
pictures do not share this path: photo mode's panel (`photo_ui.c` `hudGlyph`) is shown in play
only, and the menus' rows draw from their own sheets with the menus.

### The Frame rate counter

`ui_fps.c` draws Options > Display > Frame rate counter (`[video] show_fps`, default off, an On/Off
row stepped like Vsync): one text draw per present on the same top layer, called from
`hostOverlayTop` after the touch controls when `ico_video_show_fps()` is set. The text is
"<n> <fps unit>" (`UI_STR_FPS_UNIT`, the Frame rate row's unit), no background, in one of two forms
(`ui_fps_text.c`): the menus' lettering, light letters in the menus' dark grey outline
(`ui_draw_menu_text` in the light ink at full strength, as the popups have it, so the number reads
over a picture of the same light colour), or the plain font's white letters (`ui_draw_text`, 255,
255, 255 at alpha 235) without an outline. The form is `UI_FPS_OUTLINE_DEFAULT` in `ui_fps.h`, the
one place it is set (the outlined form); a release candidate's build reads the test word
`ICO_UI_FPS_OUTLINE=0|1` in its place (no config key), for the phone's measurement of the two
(the bench's rows "the frame rate counter drawn ...",
[ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md)). The outlined form is one quad of the
menus' strip pages a present; a new number places a new strip, drawn on the CPU at the overlay's
scale and uploaded as a rectangle of its page, and at a scale above the baked ones (3x at 1440
lines, as on the Pixel 4 XL, and 2x on a device class that does not bake it) its pixels go through
`font_sheet_ps`, the menus' outline shader, which the start-up set already holds for the popups
on every backend (`rd__enumerate_reachable_overlay`, the overlay's keys at the start's output
height: a larger output reached later makes it in the display change's set, as for a popup). Its
cost on a phone is not measured here. The text is 3.5 % of the output's height (at least 18
pixels), measured in the form drawn (the menus' lettering is narrower), left and top aligned
a margin of 1.2 % of the output's height (at least 6) in from the corner of the output (the whole
screen, not the 4:3 picture: `pxToGrid` maps an output pixel to the font's grid, which reaches
outside 0..640 on a wide screen). The number is made by `port/platform/fps_counter.c` (free of SDL
and rd, `fps_counter_test`): the presents over the last second or more, the figure the 10 s line
gives as "presents/s", 0 until the first second (nothing is drawn while it is 0). `window_host.c`
only calls `ui_fps_tick(now)` at the top of `window_pace_log` and `ui_fps_present()` after a present
(`window_host.c` sits near the 256 KiB per-file gate: the rest lives here and in
`fps_counter.c`); `ui_fps_tick` passes the renderer's replay count (`rd_replay_time_max(0, ...)`,
which the 10 s line zeroes: a smaller count than the last is a zeroing) and `rd_interpolation_active()`.
With interpolation on the counter counts the window's presents, with it off the replays, as the 10 s
line does. The counting runs whether or not the option is on. While a touch layout exists
(`ui_touch_top_gap`, which asks `ico_touch_fps_place` in `port/input/touch_gap.c`) the place comes
from the player's actual layout, edits applied, the one the overlay snapshot carries. A control
counts when it is drawn (a button with `alpha` > 0, the left stick's resting ring with
`stickAlpha` > 0; Hidden and Off controls are not drawn, the look pad's area is drawn only under a
finger) and its box is padded by 2 q. When none meets the corner's band (the margin in, the text's
height, the text's width at full size) the counter stays in the corner. Otherwise it goes on the
keys' row (3 q below the region's top) at the first x from the corner, going right, where no counted
control meets the row over the text's full width: on the default layout the Left 2 and the D-pad's
Up key hold the row up to 35 q (the old fixed place), Start moved to the top-left pushes it to
Start's right edge plus 2 q. The text is shrunk by 8 % steps (to 12 pixels at least) until it fits
before the next counted control's padded left edge (Select's less 2 q by default). When no gap holds
the full width a gap that holds the shrunk floor is used, and with none the corner again, drawn
over. The corner is the margin inside the screen's safe area (the output's edge plus SDL's insets: a
rounded corner or a notch is outside it; `ico_touch_fps_corner`) in every touch mode: with the
overlay faded (`ico_input_sdl_touch_overlay` gives no snapshot: a gamepad's fade to nothing, the
Touch controls row Hidden or Off, opacity 0) `ui_fps.c` takes the corner from the layout alone
(`ui_touch_safe_corner` over `ico_input_sdl_touch_safe_layout`, the same snapshot's layout whatever
its opacity), and with no touch layout at all (a desktop without a touch screen) the margin from the
output's edge. `touch_gap_test` checks the default place, Start top-left drawn, Hidden and Off, every
control Off, no room, the stick's ring, the safe corner with the controls drawn and not, and the
default place again with L3 and R3 on the screen (both clear of the keys' row). The log
says "window: frame rate counter at the corner", "at the corner inside the screen's safe area" or "at
the touch controls' row, clear of the drawn controls" (x, y, the output's size) once per change of
place, besides "window: frame rate counter on (with the menu outline)" (or "on (plain)") or "off"
when the option changes (and "on" at the start when it is on). `ui_test` draws the text in both
forms over light grey on a 2560 x 1440 present: light letters in both, pixels darker than the grey
around them in the outlined form and none in the plain one.

Time the game was not presenting is not a frame rate (issue 123: the reporter's counter read
about 5 after 13 s in the background, the event pump's 12999.9 ms at the return, and after the 1.1 s a
bug-report capture held the window). The window notes such a gap with `ui_fps_gap()` (`fps_gap`), and
the next tick starts the counter's second again from there with the value kept, so no value is made
from a span that held one. The notes, four calls in `window_host.c`: `lc_pace_reset` (the app back in
the foreground, Android's lifecycle), `window_pace_paused` (every pause of the host the pacer moves its
deadline by: a swapchain made again for a rotation or size, a window mode, a present mode or a
renderer switch, the first present on a new swapchain), the end of `frame_dump` (F12, Settings' bug
report, an rc's capture) and `photo_pump` when a capture's PNG was written. A guard covers a pause no
note names: a gap between two ticks of `gapNs` or more counts the same; `gapNs` is the GPU hang limit
in force (`ico_diag_gpu_hang_limit`, half the watchdog's, 15 s by default) or, with it off,
`ICO_GPU_HANG_MIN_S` (2 s, its shortest): a single wait for the GPU that long ends the run, so no stall
the run lives through makes one. A stall shorter than that (the reporter's were 365-486 ms, often in
clusters) stays inside the second and lowers the number, which is what the counter is for:
`fps_counter_test` has a 450 ms stall reading 27 and three 440 ms stalls in 1.36 s reading 5, against
a 1.1 s capture noted (50 kept, then 40 for the next second) and a 2 s gap with no note (50 kept). The
log says "window: frame rate counter: its second started again after time the game was not presenting
(the app away, the screen made again, a capture; a gap of G s or more between paces); the number shown
stays N (K so far)", the first 8 times and then every 100th.

## The touch layout editor

Options > Controls > Touch screen is `UI_PAGE_TOUCH` (parent Controls), nine rows. Touch controls,
Touch size and Touch opacity keep the values and steps they had on the Controls page. Snap to
grid (On or Off) and Grid size (2, 4 or 8 mm, `UI_STR_VAL_MM`) step the live edits (`snap`,
`grid`, `gen`) and set the page's dirty flag; Reset layout (`UI_OPT_TOUCH_RESET`) clears the
posture the host reports (`ico_touch_edits_reset`), Reset all layouts the three; both play the
confirm sound and log `touch: reset layout (...)`. Edit layout (`UI_OPT_TOUCH_EDIT`) is locked
and dimmed with a note (`UI_STR_TOUCH_EDIT_LOCKED`) while Touch controls is Off or no editor host
is set (`port/ui/settings.c` (`touchEditLocked`, `refreshPage`)). The Controls page has 14 rows
with the link from the pause menu, more than the window's slots: it scrolls
([The window](#the-window)).

Edit layout opens `UI_PAGE_TOUCH_LAYOUT`, a page of one masked row with no cursor, built as photo
mode's is (`buildTouchEditorPage`). `settingsProc` hands it to `ui_touch_edit_proc` each tick
(`port/ui/touch_edit_ui.c`): on the first call the host's `begin`, then the editor's tick with the
host's preview layout and the menus' pad word mapped to `ICO_PAD_*` (the left stick arrives as
D-pad bits; a button held from the press that opened the page is ignored until let go). Done,
or a back button other than Cross (Cross is the editor's Opacity +), calls `end(1)`, marks the
page dirty and returns to Touch screen with the cursor on Edit layout. `ui_settings_save` then
writes the edits and reads them back (`ico_input_write_touch_edits`,
`ico_input_reload_touch_edits`); `ui_settings_save_on_quit` counts them. The page logs
`touch: edit layout: begin (<posture>, N controls edited)` and `... done (...)`.

The host (`UiTouchEditHost`: `editor`, `begin`, `end`, `rule`, `layout`; `port/ui/settings.h`) is
installed by the window host; without it the row is locked.

`touch_ui.c` draws every control at its layout alpha and skips a Hidden or Off one (alpha 0).
While the snapshot's `edit` view is active it draws at opacity 1, floors every control at 0.35,
draws Hidden ones dashed with the word Hidden and Off ones (`active` 0) dashed at half strength
(`OFF_DIM`) with the word Off (`UI_STR_TED_OFF`), the D-pad key by key with its word across its
middle row and the stick's ring with its word, outlines the look pad's area, hatches the hinge band, dots the grid
from the anchor edges when snap is on, carried out to the bounds' edges (the window's, so the
dots reach under a camera hole) and skipping the band carried to them (so the dots are where the
drops land), outlines the
selection with its name and the overlapping controls in amber (`kWarn`), and draws the toolbar
strip along the top: each cell one line of words shrunk to fit ("Snap: On", "Grid: 4 mm",
"Opacity -"), the keys framed, the two readouts on a fainter backing without a frame ("Size 120
%" and "75 %" for the selected control, Hidden or Off at 0, "All" with All lit, "-" with nothing
selected); the opacity keys and the readouts dim with no selection and not All, Undo with
nothing to undo. While Reset asks, its three choices lie over Done to All with the cursor key lit
and the rest of the strip dims. The hint line or the refused or overlap note is drawn in the
view's `hint` box at the bottom, shrunk to its width, and the selection's name goes under the
control when the strip leaves no room over it; all at the rectangles the view carries (`port/ui/touch_ui.c`; `port/input/touch.h` (`IcoTouchEditView`)).
The words are the port's own (`UI_STR_TED_*`), in the seven languages.

## The mouse in menus

`ui_mouse_tick` runs once a Main tick after the pad is read and before the layouts, from the
game's `Main` (`port/ui/ui_mouse.h`; `ico2/common/src/main.c` (`Main`)). Over any layout the game
runs with a cursor (the port's pages and lists, the title's and pause menu's rows, the memory card
and save screens): pointing at a row moves the cursor onto it as the pad does, with its sound; a
click is the disc's confirm on a row (Cross, Circle on the Japanese disc), Left or Right on a value's arrows, Right on a stepped value; the wheel is
Up or Down, up to three notches queued; a key or pad press hides the pointer until the mouse moves
again. Nothing happens while a layout fades, while the procs have the item select off (the title's
card check, a list's wrap) or while the remap screen waits for a press; Play (layout 54) and its
scenes (55) are not menus (`port/ui/ui_mouse.h`, header comment; `port/ui/ui_mouse.c`). The
pointer is the system's.

The arithmetic is apart, with no game or renderer header, so its test runs alone: the output point
into the grid over the 2D layer's 4:3 box (`ui_mouse_to_grid`, the inverse of the overlay's map),
a row's box as `display_texture` computes it, arrow boxes grown by `UI_MOUSE_ARROW_PAD`, and the
hit test, smallest box first (`port/ui/ui_mouse_geom.h`). The view comes from the presenter's top
layer each present (`port/ui/ui_host.c` (`hostOverlayTop`, `ui_mouse_set_view`)). The game's side
supplies what the tables do not say: whether a row is shown (`lt_host_property_visible`), whether
the last tick had the item select off (`lt_host_select_disabled`), a cursor move without a pad
frame (`lt_host_point_item`), and whether a card screen's empty slot is pickable
(`la_host_mc_slot_pickable`: on the Save screen, not on Load) (`ico2/common/src/layout_texture.c`;
`ico2/common/src/layout_action.c`).

### Gameplay > Chains and Cutscenes

`UI_PAGE_CHAINS` and `UI_PAGE_CUTSCENES`, two links on Gameplay right before its Back (`gameLinks` in
`build`, the Controls > Touch screen pattern), each page built like Controls from its tables
(`chainOpts`, `cutOpts` and their strings) with Gameplay as its parent, so Back and Triangle return
to Gameplay on the link's row (`leaveTo`). All of them show from the title and the pause menu on every
disc; the game's pause-only rows (Film effect, Players) stay on Gameplay. The game variants
(`port/game/variants.h`), sixteen stepped rows, one `UI_OPT_VAR_*` per `IcoVariantId` (a
`_Static_assert` keeps the order): Light sword colour and Stick on Gameplay, Chain swing speed and
Chain swing slowdown on Chains, No cutscene look-around and Ignore cutscene cameras on Cutscenes after
Skip the opening (with Keep zoom between shots, a `[gameplay]` row, between them); the other ten are rows of a journey's difficulty, on Customize's pages (below).
Debug menu (`UI_OPT_VAR_DEBUG_MENU`, a press row after `UI_OPT_DEVELOPER` in the enum, so not
stepped) is on Developer before Back. The config rows' helpers live in `port/ui/settings_variants.c`
(moved out of `settings.c`, which sits near the 256 KiB file cap of `tools/check_no_rom.sh`):
`ui__var_opt`, the value text `ui__variant_text`, the disc's note `ui__variant_note` and the per-disc
rule `ui__variant_shown`; a step is `ico_variant_step`, which writes `[variants] <key>` in memory and
logs `variants: <key> = <value>`; the page's leaving saves the file as every page does.

### Customize: the New Game draft's pages

`UI_PAGE_CUSTOMIZE` (Shadows, Combat, Rules, Mirror mode, New Game+, Back) and its three pages hold
every row of a journey's difficulty (`port/game/difficulty.h`): ordinary Settings pages (the window, scrolling, held Left and
Right, the mouse, the languages) whose rows read and step the New Game's draft
(`port/ui/settings_difficulty.c`), never the config nor the journey in force. `build` makes them from
`ui__diff_page`; Customize's parent is the New Game screen (`UI__PARENT_NEW_GAME`: `parentLayout`
asks `ui__newgame_customize_back`, which puts the screen's cursor on Customize), the three pages'
Customize, and no Settings page links to them. The rows keep the options they had as config rows
(`UI_OPT_SHADOW_SPEED`, `UI_OPT_YORDA`, `UI_OPT_PIT_TIME`, `UI_OPT_YORDA_TRIPS`,
`UI_OPT_SHADOWS_TOGETHER` and ten `UI_OPT_VAR_*`) and their strings; No Shadows, Knock-down limit,
Knock-downs count and Permadeath are `UI_OPT_DIFF_*`, after `UI_OPT_FREE_MOVEMENT`
(`steppable` takes them through `ui__diff_opt`). A step is `ico_difficulty_row_step` on the draft (the
values the disc offers: Shadow toughness through `ico_variant_offered`; the Queen barrier between the
disc's own number and the other, the disc's stored as the record's 0), the mode classified again
(`ico_difficulty_classify`) and the line `newgame: Customize: <key> <from> -> <to> (the draft is
<Mode>)` logged; a Custom draft is kept aside for the Difficulty row. Each row's note is
`ui__diff_note`, chosen at refresh: the June 2001 demo's toughness note, Third journey's while the row
is on it, the 2001 discs' No hints note; no note ends with an achievements rule (no difficulty row
switches them off). Knock-downs count is greyed while the limit is Off (`ui__diff_dimmed`); Permadeath
is never greyed. Every row shows on every disc.

Customize's Mirror mode and New Game+ (`UI_OPT_NEWGAME_MIRROR`, `UI_OPT_NEWGAME_PLUS`, after
`UI_OPT_DIFF_PERMADEATH`) are the New Game screen's two choices, for every difficulty, not rows of
the draft: `ui__diff_row` is -1 for them, so they never enter `kRowOpt`, `ico_difficulty_classify`,
difficulty.toml or a save state, while `ui__diff_opt` answers for them so `settings.c` routes their
value, step, note and greying with the draft's rows and has no case of its own. `ui__diff_text` gives
Off or On from `ui__newgame_value` (the screen's choice, or in the read-only view the game's own: the
run's mirror value and `gFlagGameClear != 0`); `ui__diff_step` hands a step to `ui__newgame_step`
(either direction toggles; no `classified`, so the draft and its mode stay as they are; the line
`newgame: Customize: Mirror mode on (Difficulty stays normal)`); their notes are
`UI_STR_MIRROR_SCREEN` and `UI_STR_NEWGAME_PLUS_SCREEN` (`UI_STR_DIFF_LOCKED_NOTE` read-only), greyed
and refused in the read-only view as the draft's rows (`mirror_mode not stepped` / `new_game_plus not
stepped: chosen when the journey began`).

- Places: Customize 6 rows, Shadows 8, Combat 7, Rules 7, inside the window with slots to spare.
- The pause menu's read-only view: Gameplay > Difficulty opens the same pages on the journey in force
  (`ico_difficulty_active`), not the draft. `settingsProc` sets `ui__diff_set_readonly(1)` each tick
  Gameplay is up in the pause menu and the New Game screen's Customize clears it, so the pages know
  which way they were entered whichever page is on screen. Read-only: every draft row reads the
  journey's value (`ui__diff_text`), is greyed (`ui__diff_dimmed`), has the note "Chosen when the
  journey began" (`UI_STR_DIFF_LOCKED_NOTE`, `ui__diff_note`) and ignores Left and Right (No Shadows, when on, keeps its own note, which says some story moments are lost or play differently without the Shadows; `ui__diff_step`
  logs `<key> not stepped: chosen when the journey began`, the first 8 then every 100th);
  `parentLayout` sends Customize's Back to Gameplay and `leaveTo` puts the cursor on the link.
- The pause menu's journey lines (`settings_journey.c` `ui__journey_show`, 7 lines at most: play time, deaths, captures, saves,
  enemies, difficulty, area): the line `STAT_DIFFICULTY` (label `UI_STR_DIFF_LINE`) shows the mode,
  " n / N" while a knock-down limit is on (the room's count, or the journey's with the Whole journey
  count; `ui__diff_line_text`) and ", Permadeath" (`UI_STR_DIFF_WORD_PERMADEATH`). New Game+, Mirror mode, the
  achievements count and the assists are not lines here (the Customize view and the Achievements page
  show them).
  Nothing is drawn behind the lines. Every label and value is the menus' own lettering with its
  outline (the port's full rim, `UI_RIM_FULL`), the labels in the menus' dim tone
  (`lt_ext_set_dim`: the colour at half, as a row the cursor is not on) and the values bright.
  The block ends at x 594, the menu's left margin mirrored (the pause rows' letters start at x 46),
  and is as wide as its widest line (label, 14 at least, value; the play time measured as
  `00:00:00` so the block does not move while the clock runs), never wider than x 300 to 594: the
  labels share one left edge and the values one right edge, and a label too long for what is
  left of the widest block is set smaller by the row's fit (down to 60 %), never the value. The
  first line is centred on Options' word (5 field lines under its row's top), then one line every
  12 field lines: the play time, the area and the difficulty, then 4 lines more and the counts
  (deaths, captures, saves, enemies). `s_statBack`, the panel the lines once had, stays as a
  variable without a row. `settings` (`testPauseStats`) checks every line's rim and tone, the
  shared edges, the order, the place under Options and that every label's box ends before its
  value in each language; `settings_render` (`statsReadCheck`) draws the pause menu at 1080p over
  black and over white in English and French and measures the block: over black seven bands of
  letters apart (their fill, not their outline), each with 300 or more light pixels; over white
  as many dark ones in each band (the outline round the white values, the dim labels); and 16 px
  or more without ink between a label and its value.
- The journey events (`ui__diff_listen`, called by `ui_settings_install`): the difficulty listener
  (`ico_difficulty_set_listener`) raises one pop-up, for `ICO_DIFF_EV_REFUSED` ("This journey has
  ended.", `UI_STR_DIFF_TOAST_ENDED`): difficulty_file.c raises it through `ico_difficulty_notify` at
  the Continue list's refusal (with the negative sound) and at the load's backstop, both answers to the
  player's own choice of a save. `ICO_DIFF_EV_ENDED` (the game over) and each counted
  `ICO_DIFF_EV_KNOCK` short of the limit only write the log: the only pop-up that appears by itself
  during play is an achievement. Log: `settings: journey event: <what> (<a> of <b>) (<n>)`, the first 8
  then every 100th. The pause menu's journey
  line carries the count. The refused-state text is main_host.c's (STATE; a save state action's answer).

ctests `settings` (each page's rows, the links, no page but Customize leading to its pages),
`settings_difficulty` and its disc runs (each preset's draft, Customize's walk and Back, an edit
turning the mode Custom and back, the greyed count, the confirm handing the draft over, a cleared
save's draft, the pause menu's read-only view and Back, the journey line text, the refusal's pop-up and none for a knock-down or the end, the screen's
notes in every table), `settings_discs*` (every draft row on every disc,
Hard's toughness, the toughness values offered, the disc's notes).

### Gameplay rows: values, notes, the Debug menu

- Values: Shadow toughness Original, American, Not tougher later (`no_plus`), Third journey
  (`third_journey`, not offered on `ntsc`, `aug6` and `jun26`: `ico_variant_offered`; its own note
  `UI_STR_OPT_VAR_TOUGHNESS_NOTE_THIRD` shows while the row is on it); Shadow aggression Their
  own, Bold patient, Bold quick, Wary patient, Wary quick; Queen barrier 5 hits, 7 hits (the disc's
  own number is the record's 0); Light sword colour Original, Red (the
  Characters page's colour word); Stick Original, Insect net (both written as words, `"original"`,
  `"red"`, `"net"`); the others Off, On.
- Each config variants row's note (`UI_STR_OPT_VAR_*_NOTE`, added in the page's case of
  `buildOptionPage`) is under the page while the cursor is on the row; the cutscene rows' and Debug
  menu's end with the rule: "Switches achievements off." for Ignore cutscene cameras and Debug menu
  (`ico_variants_suspend_achievements`, read by `gamestate.c` beside `ico_opt_developer_mode`),
  "Achievements stay on." for No cutscene look-around; Light sword colour's and Stick's say what
  changes and "From the next room" (neither suspends them). No cutscene look-around's note on the
  three 2001 discs is their own (`ui__variant_note`: it changes nothing there).
- Debug menu is shown only while Developer mode is on, on every disc (`optShown`; the rows each
  disc's menu lists: GAME_FEATURES.md "Developer mode"). Light sword colour is not shown on the North American disc and the two 2001
  previews (no light sword: `ui__variant_shown`, `settings: no Light sword colour row on <disc
  id> (the game has no light sword)` once per disc). Cross calls
  `ico_variants_debug_menu_pressed`, which logs `variants: the Debug menu is opened from Options`,
  marks the menu used (achievements off until `ico_variants_debug_menu_clear` or an options reload)
  and calls `ico_variants_open_debug_menu`, which opens the game's menu through the opener
  `debug_VariableInit` bound (`debug_MenuOpen`, [GAME_FEATURES.md](GAME_FEATURES.md#game-variants))
  and returns 1; Options then closes (`closeForDebugMenu`, what changed saved): from the title back
  to the title with the cursor on the Options row, from the pause menu into the game as the pause
  menu's Back does (`la_host_resume_play`, then the region's `layout_play`), logging `settings:
  Options closed for the Debug menu (to the title|back to the game)`. With nothing bound it logs
  `variants: the Debug menu cannot open: the game has not bound it` and Options stays.
- Keep stage settings between areas (`UI_OPT_STAGE_KEEP`), right after the Debug menu, is shown with
  Developer mode on, on every disc, and steps with Left or Right (`settings_dev_rows.c`: the option set,
  `developer.keep_stage_settings` set and saved); what it keeps is
  [GAME_FEATURES.md](GAME_FEATURES.md#keep-stage-settings)'s.
- Free movement (`UI_OPT_FREE_MOVEMENT`) is shown with Developer mode on, on every disc, and steps with
  Left or Right (`ico_free_movement_set`, then `developer.free_movement` set and saved); its note says
  "Switches achievements off." The movement itself needs Developer mode too (`ico_free_movement`).
- Places: the window's ([The window](#the-window)); Gameplay's ten rows scroll in its nine slots (nine shown on
  ntsc, aug6 and jun26 fill them); Yorda (4) and Cutscenes (4) fit with slots to spare; Developer has seven rows
  with Developer mode on, Back included.
- Log lines: the values once at the first read (`variants: shade_toughness=... ignore_cutscene_cameras=0`),
  each change, the achievements rule when it changes (`variants: achievements are off (one_hit ...)`,
  `... are back on`), a value that is none (`variants: [variants] <key> = "<word>" is not a value; using
  <default>`).

ctests `settings` (each page's rows, the two links before Gameplay's Back, the Developer rows
with Developer mode on), `settings_extra`, `settings_extra_jpn`, `settings_extra_kor`,
`settings_extra_ntsc`, `_aug6`, `_jun26` (`testVariantsPage`: no Game variants row on Extras,
Gameplay's labels and the two links, no journey row on Gameplay, the weapon rows' steps, keys and
notes, the cutscene rows' steps, keys, notes and achievements rule, `checkPageFits` on Gameplay,
Cutscenes and Developer, the Debug menu row on Developer and its press: unbound it stays on the page,
bound to a fake opener it opens once and Options closes into the title or the game), `variants`,
`config`.

### Extras > Unused content

`UI_PAGE_UNUSED`, Extras' fifth row (`extrasOpts[4] = UI_OPT_LINK`, `extrasLinks[4]`), built from
`unusedOpts` / `unusedStrs` with Extras as its parent: Test room: arena, Test room: climbing,
Attract movie (576 lines), Early show title art and Back. The four are press rows
(`UI_OPT_UNUSED_ARENA` .. `UI_OPT_UNUSED_ART`, after `UI_OPT_STATE_SLOT`, outside `steppable`), in
the order of `ico_unused.h`'s rows (`ui__unused_row` is the option less `UI_OPT_UNUSED_ARENA`). The
page has no lock; each row has its note (`UI_STR_UNUSED_*_NOTE`, `buildOptionPage`'s case).

- Host: `UiUnusedHost {available, open}` (`ui_settings_set_unused_host`, `settings_unused.c`). The
  program's is `port/game/unused_live.c`'s (`ico_unused_engine_install` from `host_loop.c`):
  `available` is `ico_unused_available`, the disc's answer kept per disc, `open` is
  `ico_unused_start` ([GAME_FEATURES.md](GAME_FEATURES.md#unused-content)). Without a host the link
  is hidden.
- Shown: the link from the title only (`onTitle()`) while `available` answers 1 for any row; the
  first time none does on a disc (the June 2001 demo) one line, `extras: no Unused content page on
  <disc id> (its disc has none of the rows)`. A row from the title only while `available(row)` is 1
  (the European disc has all four; the 104-row discs no movie). From the pause menu the link and
  the rows are masked.
- Cross: `extrasUnused`, as Credits (`extrasCredits`): from the title only, `ui_settings_save`, the
  host's `open(row)`; a layout back closes the menu on it (`extrasLeave`: `la_host_leave`, the
  title's cursor kept on Settings); -1 keeps the page (the host logged why).
- The art row: its `open` is the model viewer's list on the viewer's first art row on the disc
  (`port/game/unused_live.c` `beginArt`, `ico_mv_models_enter_at`), on which `extrasLeave` closes
  the menu as for any start; Back in that list comes to this page's art row
  (`ui_settings_page_layout(UI_PAGE_UNUSED)`, `ui_settings_row_of(UI_PAGE_UNUSED,
  UI_OPT_UNUSED_ART)`), where from Extras > Models it comes to Extras' Models row. The list offers
  the art rows the disc's logo pack holds (the European disc the copyright only)
  ([GAME_FEATURES.md](GAME_FEATURES.md#the-model-viewer-and-characters)).
- The way back: after a test room the engine arms `ui_settings_title_return(UI_PAGE_UNUSED)` as the
  title's stage is entered, and once the title's menu is up and faded in (`lt_fade_status() == 2`,
  `ui_settings_title_decided`, layout 13 or 12) switches to `ui_settings_reopen_page(UI_PAGE_UNUSED)`:
  Main on Extras, Extras on the link, the page on its first row; past 250 Main ticks it lets go
  (`ui_settings_title_return(-1)`, a log line), the model viewer's recipe.
- Places: five rows inside the window, Back in the slot after the last row shown.

ctests `settings` (the page's labels, Extras' eleven), `settings_extras` (`testUnused`: hidden
without a host, hidden with the line when no row, the link and rows per `available`, the arena's
note, `checkPageFits`, Cross with -1 stays, Cross calls `open` once and leaves on its layout with
the title's cursor on Settings, the reopen, nothing from the pause menu), `settings_discs` and its
six disc runs (each row per disc through the real CPU side), `strings_complete`.

## Galleries and photo mode

### Extras > Music

The music gallery's list and engine are
[GAME_FEATURES.md](GAME_FEATURES.md#the-music-gallery)'s; the page is a `ui_list` page with a
progress bar of rectangle rows, the times and the transport's prompt line (`port/ui/settings.c`
(`buildGalleryBar`)).

### Photo mode

The pause menu's "Photo mode" row opens a port layout with one masked row, so the game draws
nothing of it; its proc hands the pad to `port/game/photo_mode.h` each Main tick, and Triangle,
Circle or Start go back to the pause menu (Cross for Circle on the Japanese disc, where Circle
saves a picture: `ico_photo_save_button`, `ico_photo_back_button`) (`port/ui/photo_ui.h`, header comment). The help panel
is drawn on the presentation overlay, never in the game's frame, so a capture never shows it.
Beside each action it shows the game's button picture (the glyphs' textures) or, for a button with
no picture, its name; once a key or the mouse was the last input, the bound keys' names in
brackets. `ui__photo_hud_build`, `ui__photo_hud_layout` and `ui__photo_hud_fit` make and place the
panel's items so a test can read them (`port/ui/photo_ui.h`). When Right cycles the Film effect
the proc queues a popup titled with the Options row's word whose body is
`ui__photo_film_word`'s: Off, the mode's number 1 to 4, or `UI_STR_PHOTO_FILM_DEJA` ("Deja vu",
the loanword as each language spells it) for mode 5 (`port/ui/photo_ui.c` (`photoProc`,
`ui__photo_film_word`)). [GAME_FEATURES.md](GAME_FEATURES.md) has the camera and the filters.

## The title

While a page opened from the title is up the title's logo is hidden
([GAME_FEATURES.md](GAME_FEATURES.md#the-title-logo)); Settings reports it with
`ui_settings_covers_title` (`port/ui/settings.h`).

Leaving Extras > Characters in the model viewer returns to the title, which runs unseen until its
card check has decided, then opens Settings on Extras: `ui_settings_title_return` arms it, masking
the title's rows and hiding the logo meanwhile (`port/ui/settings.h` (`ui_settings_title_return`,
`ui_settings_reopen_page`)).

## The Japanese and Korean discs

The port's UI names the game's menus by number, and each number is the running disc's, read from
the region table at run time (`port/core/region.h` (`IcoRegionInfo`, `ico_region_cur`);
[GAME_CODE.md](GAME_CODE.md#regions)): the layouts the Settings menu enters from and returns to,
the pause, title and memory card rows, the button glyphs, the stages, story flags and table sizes
of the gallery, the achievements, the credits, photo mode and the model viewer, the chain groups
the renderer lets down. The Japanese values, and what each was resolved against, are
`port/core/region_jpn.c`'s; the Korean disc's are `port/core/region_kor.c`'s. The Korean disc is
the Japanese program with Korean text, and every bullet below holds on it as well, with its own
row numbers (the title's copyright line is rows 12 and 13 there), its own sheets (`UI_SHEET_KO`)
and Korean in place of Japanese where a bullet names the language; the Korean disc has not been
run in the port yet, so those numbers are checked by the tests (`ui_kor`, `settings_kor` and the
other `_kor` rows of [TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)) and by reading its tables, not
by play. The Asian
disc (`region_cn.c`) is the Korean program on the Japanese disc's records: Circle confirms as there,
and its menu sheets are Traditional Chinese, so its Menu language starts on Chinese
(`ui_lang_default` `UI_LANG_ZH`) over its own sheets' look (`menu_sheet` `UI_SHEET_ZH`, the Japanese
numbers until measured); `ui_cn`, `settings_cn` and the other `_cn` rows run its numbers. The
North American disc, the August 2001 preview and the June 2001 demo (`region_ntsc.c`, `region_aug6.c`,
`region_jun26.c`) are PAL's text with their own lines: Cross confirms and Triangle goes back as on
the European disc, 60 Hz only and no game language (so the Video mode row is not shown, the Language row lists
English and the community translations, and the Menu language starts on English), with the English sheets' look the European one. Their layout, row
and stage numbers are their own, read from their rows, and none of the three has been run in the
port yet. The Model viewer's model ids (`mv_id_column`) are PAL's on these three until their
modelData columns are derived (`tools/gen_mv_region.py` aligns whole rows, and these discs' rows carry
two path strings PAL's do not). On the Japanese disc:

- **Buttons.** Circle confirms and Cross goes back in the game's menus (`pad_confirm` 0x20,
  `pad_back` 0x40). The port follows: `lt_ext_back_buttons` is Cross alone and `[game]
  circle_back` does not apply; the port's pages confirm with Circle and go back with Cross or
  Triangle (Triangle goes back on the port's pages on every disc); a mouse click on an item is
  Circle; photo mode saves with Circle and leaves with Cross, Triangle or Start; Escape (and
  Android's Back) presses Cross where it pressed Triangle (`port/ui/layout_ext.h`;
  `port/game/photo_mode.h` (`ico_photo_save_button`); `port/input/mouse_look.h`
  (`ico_escape_target`)). The prompt lines show Circle where they show Cross (`ui_hint_build`),
  and the remap page's hint is `UI_STR_REMAP_HINT_CIRCLE`. In the menus and photo mode the
  mouse's Cross and Circle buttons trade places, so the right button still goes back and photo
  mode's left button still saves (`port/input/pointer.h` (`ico_pointer_set_swap_face`), set by
  `port/ui/ui_mouse.c`; `port/input/input_sdl.c` (`swap_mouse_face`)). The keyboard and the
  gamepad keep their bindings: they press the same PlayStation buttons on every disc, so the
  gamepad's right face button (Circle) confirms and the bottom one (Cross) goes back, as on a
  Japanese PS2. The recorded pad scripts hold buttons, not meanings (`port/input/pad_script.h`).
  [DIVERGENCES.md](DIVERGENCES.md) GL-11 records the convention.
- **Rows.** The Circle goes back row and the 50 Hz Video mode row are not shown
  (`lt_ext_has_circle_back`, `has_50hz_row`); the Language row lists the disc's own language and
  the community translations instead of the game's five (`has_game_language`,
  `port/ui/settings_language.c`); the Menu language row is shown on every disc (`port/ui/settings.c`
  (`optShown`, `ui_settings_opt_shown`)). On the 2001
  discs Film effect is not shown either (`has_film_effect`; Players and Hold type are, Hold type
  starting on the disc's own B), and on
  the June 2001 demo Extras > Credits (`credits_staff_packs`) and Extras > Unused content (no row:
  the host's answer); every disc's rows are
  [GAME_FEATURES.md](GAME_FEATURES.md#options-on-each-disc)'s matrix.
- **Disc.** Main's Disc row, after Menu language, shows on every disc when more than one disc's game data
  is there: the window host passes `ico_host_disc_archive_present` (`port/platform/host_config.h`:
  each region's `archive_name` in the per-user folder or beside the program, the same test
  `main_host.c`'s `mount_game_data` makes for `ico_host_choose_disc`) to
  `ui_settings_set_disc_handler`, asked once after each call. Its values, `UI_STR_DISC_PAL`,
  `UI_STR_DISC_JPN`, `UI_STR_DISC_KOR`, `UI_STR_DISC_NTSC`, `UI_STR_DISC_AUG6`, `UI_STR_DISC_JUN26`
  and `UI_STR_DISC_CN` ("Europe (SCES-50760)", "Japan (SCPS-11003)", "Korea (SCPS-56001)", "USA
  (SCUS-97113)", "Preview 2001-08", "Demo 2001-06", "Asia (SCPS-55001)" in English; the
  four newest are the same Latin text in every language, "Asia" translated where it differs), step through
  `config/regions.txt`'s rows and write `[game] disc` (`ico_config_disc_pin`), read at the next
  start; with no pin the row shows the disc playing, which with several discs' data and no pin is the
  one the next start picks (the disc played last). Its note is `UI_STR_DISC_NOTE` ("Takes effect at
  the next start"). With every Main row shown (the Graphics and Graphics driver links, Language, Disc and the
  Developer link) the page has sixteen rows, the report picture row included
  (`MAX_ROWS` is 22, 23 in an rc build); the window scrolls them ([The window](#the-window)).
  ctest `settings_extra` (`testDiscRow`,
  `testReportPicture`).
- **Glyphs.** The button pictures are the Japanese sheet's (`Tex_menu01/option.tm2`): rows 155,
  321, 320 and 319 (Cross, Circle, Square, Triangle, 32 x 15 texels shown 30 high), 326, 323, 325
  and 324 (L1, R1, L2, R2, 64 x 20 shown 40 high) and the arrows 278 and 279 (20 x 20, 40 high),
  each at its row's own `dispH` (`IcoGlyphRow.disp_h`; `port/ui/layout_ext.c` reads
  `IcoRegionInfo.glyph`, whose order `_Static_assert` ties to `LtExtGlyph`). The touch overlay's
  buttons keep their physical labels and draw these pictures through the same calls.
- **Text.** The game's menu words keep their texels; the port's pages, notes, prompts and popups
  are in the menu language (Japanese, or Korean on the Korean disc, unless another is chosen) in the sheets' look with the
  Japanese sheets' ink, `kSheetInk[UI_SHEET_JA]` ([The menus' look](#the-menus-look)). The title's
  copyright line is two rows on this disc (18 and 19), placed together (`ROW_TITLE_COPYRIGHT2`).

## The game's layout hooks

The game code calls the menus at named places, each marked "PC port" in a comment
([CONVENTIONS.md](CONVENTIONS.md)):

- `ico2/common/src/layout_texture.c`: `LT_LAYOUT`, `LT_PROP` and `LT_BACK_BUTTONS` over the
  extension; `ui_settings_install` in `init_layout_texture`; the text hook in `display_texture`
  and `lt_glow_sprite`; the chained-row cursor (`curNo`); the full-frame items; the draw keys
  (`LT_HOST_KEY`); `lt_host_property_visible`, `lt_host_select_disabled` and
  `lt_host_point_item` for the mouse.
- `ico2/common/src/layout_action.c`: the title procs leave Cross and Start on the Settings entry
  rows to `default_item_select` and mask them with their own rows during the card check
  (`ui_settings_entry_item`, `ui_settings_title_mask`, `LA_HOST_NOT_SETTINGS_ROW`); `LA_BACK`;
  `la_host_new_game_screen` and `la_host_new_game_go` for the New Game screen; the slot hooks for
  mirror mode and the achievements (`ico_mirror_slot_saved`, `ico_ach_slot_saved` and their
  `_loaded` pair), and on the North American disc and the 2001 discs for Players and New Game+
  (`ico_players_slot_saved`, `ico_new_game_plus_slot_saved` and their `_loaded` pair) and the Stereo/Mono row (`ico_opt_output_toggled`); `ui_settings_key_config_back`,
  which returns the game's button configuration screen to Settings > Controls; `la_host_leave`,
  what every proc does before switching layout; `la_host_film_effect`, the Film effect row's stage
  animations; `la_host_title_music_fade` and `la_host_end_game` for the model viewer;
  `la_host_mc_slot_pickable` for the mouse.
- `ico2/common/src/kanban.c`: the text hook for the boot screens' prompts.
- `ico2/common/src/main.c`: `ui_mouse_tick` and `ico_title_logo_update` in `Main`.

## The window build's wiring

`ui_host.c` is linked into `ico_pc` only, since it reads the game's globals. `ui_host_init`, after
rd starts, loads the font, installs the sync hook (the game's GS frame, the language, the UI scale
of the [preset](ARCHITECTURE.md#terms)) and the record hook (`gif_HostFlush`, so the GS register
decoder flushes before port text is recorded into the list), the two presentation overlays, the
popup test switch, the first frame's button pictures and the quit handler; `ui_host_vsync` runs
the popup clock once a vsync and resolves the next frame's button pictures
(`ui_settings_pads_frame`, [The setting](#the-setting))
(`port/ui/ui_host.h`; `port/ui/ui_host.c`; `port/ui/ui_internal.h` (`ui__set_record_hook`,
`ui__set_sync_hook`)).

### Save states

`UiStatesHost` (`port/ui/settings.h`; the contract is `list`, `request` and `can_save`) is set by
`port/platform/main_host.c` (`setup_states`, window build only) before the menus are built; it is
copied by `ui_settings_set_states_host`. Two things depend on it **when `build()` runs**
(`s_statesAtBuild`): the pause menu's row and the Continue screen's prompt exist only if the host
was set by then, so a build without one (the headless build, the other Settings tests) has the same
rows and layouts as before. Extras has no Save states row: the title's way in is the Continue
screen.
The page itself (`UI_PAGE_STATES`, `buildStatesPage`) is always built, with no way in; its layout
costs one layout and 30 rows of the extension's budget (`testBudget`); with the host, the pause row
and the prompt add three rows and one layout. `port/ui/settings.c` builds the page's rows, the ways
in and out (`statesOpen`, `statesLeave`, `statesLeaveQuiet`, `statesKeyClose`, `contProc`) and the
tick's shell (`statesProc`); `port/ui/settings_states.c` holds the host, the cards' texts
(`ui__states_refresh`), the pictures, the actions (`statesPerform`) and the page shortcut's latch, through the
`ui__states_*` calls of `settings_states.h`.

- **Entry from the pause menu**: under Photo mode a pause menu row `UI_STR_STATES`, in the port
  layout chained after the pause menu (`s_statesRow`, built in `buildEntries` before the journey's
  lines), whose `right` is the page's layout, and the Save states page shortcut. The pause menu has no Square prompt and
  `entryProc` reads no Square there: Square on the pause menu does nothing and logs nothing.
- **Entry from the title** (the Continue screen's prompt, `contProc`): the Continue screen's file
  select is `la_mc_load_file_select` (region `layout_load_files`: 19 on the European disc, 16 on the
  six others), a layout with no cursor whose `link` is the files' layout (`layout_mc_files`, 14 or
  11, `la_mc_file_select`, shared with the Save screen; `menu_region_test` checks both on the
  Japanese, Korean and Asian ELFs). `buildEntries` builds a one-item `UiHint` (the Square glyph
  and `UI_STR_STATES`, `NOTE_SIZE`) in a port layout of its own with no cursor (`s_contLayout`),
  and `repoint` chains it between the two: `19 -> prompt -> 14` (logged once, and left out, when
  19 does not link 14). `exec_layout_texture` runs the chain's procs from the far end, each
  handing its return to the next as `item`, and the file select's own proc last: the prompt's proc
  returns the `item` it is given unchanged (the file `la_mc_file_select` picked on a confirm, which
  `la_mc_load_file_select` indexes as `file[item]`). The line is shown while
  `la_host_mc_files_shown()` (`layout_action.c`: `fileMask` and `actionStarted` set, the card check
  done and the tiles up) and the journey in force does not lock states (`ico_difficulty_states_locked`:
  Permadeath, the condition the load checks first; then Square there opens nothing either, logged
  `settings: the Save states prompt not shown on the card's files: the journey has Permadeath on (N)`
  each time the files show, the first 8 then every 100th; the title's Normal shows it) and sits at field line 183 (`CONT_HINT_Y`), under the frame of the file
  picture (lines 60 to 180 on the European disc, to 169 on the others), clear of the memory card
  slot words (112 / 110), the area name (135 / 124) and the play time (160 / 150), above the OK and
  Back bar (200), centred. Square (0x80: no proc of the screen reads it on any disc; not taken with
  the confirm or Back in the same press) after the fade opens the page: `la_host_leave()` (as the
  game's own exits: the item filter off, `actionStarted` 0), `s_origin` the title (the title's hint
  line; the host allows no Save there), `lt_switch_layout` to the page, and the log line
  `settings: Save states opened from the Continue screen`. The file select's proc runs after the
  prompt in the same tick and installs its item filter again; the page's first tick (`statesOpen`
  from 19) calls `la_host_leave()` once more before any cursor move. The two-card slot screen (17)
  and the Save screen have no prompt. Its rows' pointer role is `LT_POINTER_SQUARE`: a click (a
  tap) is Square and moves no cursor, and `ui_mouse.c` takes these rows in a layout with no cursor
  whatever the current layout has (the file select has none).
- **Pause rows** (`placePause`, the places in `settings_pause_rows.c`): the port rows, Photo mode
  (while a stage runs), Save states (with the host) and Achievements (always; `buildEntries` adds it
  after the journey's lines, so it is the entry layout's last row; it opens the Achievements page,
  `UI_STR_SECTION_ACHIEVEMENTS`), are chained in that order under Options. A row not shown is
  masked and skipped by the item links. The places are offsets from the data's own (only Back =
  Options + 20 is known on every disc, `menu_region_test`), from `ui__pause_geom`. The rows are
  lettered as Options (`lt_ext_set_rim_of`): the European disc's English sheet gives Options, Back
  and End Game a faint halo (`menu_text.c`, their `rim`), the other languages the full one, and the
  port rows take the same, so all six rows match in each state (their colour, the half colour off
  the cursor and the fade are the game's sprite colour for every row, `layout_texture.c`). On the
  other discs the game's rows draw their own texture and the port rows keep the full halo.

  | rows shown | pitch | the rows | Back | End Game |
  | --- | --- | --- | --- | --- |
  | none | - | - | + 20 (the data's) | its data place |
  | 1 | 20 (`UI_PAUSE_PITCH`) | + 20 | + 40 | its data place, at least Back + 22 |
  | 2 | 16 (`UI_PAUSE_PITCH_CLOSE`) | + 16, + 32 | + 48 | its data place, at least Back + 22 |
  | 3 | 16 | + 16, + 32, + 48 | + 64 | its data place + 16 (`UI_PAUSE_END_DROP`), at least Back + 22 |

  Back + 22 (`UI_PAUSE_END_GAP`, `ui__pause_end_at`) is the European disc's room with all three
  rows, so it changes nothing there. The North American disc and the 2001 discs have End Game 60
  lines under Options in the data, not 70: with the drop alone it sat 12 lines under Back with
  three rows, the two boxes nearly touching.

  On the European disc with all three: Options 50, Photo mode 66, Save states 82, Achievements 98,
  Back 114, End Game 136 (120 in the data); its box ends on line 156, above the lower bar (200),
  and the rows' boxes end at x 296, left of the journey's lines (x 300). End Game's data place
  is taken in `repoint` on tables the check accepts (`ui__pause_end_capture`: its place under
  Options, less the 16 when Back is at + 64, and the place found before kept when moved tables
  show End Game where that place puts it, so a second install over moved rows finds the same
  place), logged when it is found or changes (each build of the menus finds it again) as
  `settings: the pause menu's End Game is N lines under Options in the data`; before that it is
  not moved. On a Permadeath journey (`ico_difficulty_states_locked`)
  the Save states row is greyed (`lt_ext_set_dim`) and still opens the page (Delete), whose
  status line then reads `UI_STR_DIFF_STATES_SAVE_LOCKED` in place of the note. `pauseRowsOk`
  accepts Back at 1 or 2 pitches of 20 or 1 to 4 of 16 (`ui__pause_back_ok`), Options and Back
  linked to Back, Options or any port row, and still wants End Game three pitches of 20 below
  Options. The boxes keep Options' height, so the letters stay where they are in them and
  overlap 4 lines at the narrower pitch.
- **The Achievements row's Back**: the page's first tick (`settingsProc`'s `first` block) sets
  `ui__ach_set_from_pause` when the layout before it was the pause menu (`s_procLayout`: the row
  or the shortcut opened it), keeps it when the page comes back from the sign-in page
  (`ui__ra_ach_back`) and clears it otherwise. `achInput`'s Back (or its Back row) then returns
  to the pause menu with the cursor on the row (`gameCursorOn`, `statesLeave`'s way), or to Main
  as before.
- **The Achievements shortcut** (`ui_settings_achievements_key`, `settings_pause_rows.c`, called
  by the window's `shortcut_dispatch`): the Save states page shortcut's flow below with a latch of
  its own (`s_achKeyAt`, `UI_ACH_KEY_TICKS` 60). In play it returns 1 (the caller taps Start)
  and logs `shortcut: Achievements page in play: Start pressed, the pause menu first`;
  `entryProc` takes the latch once the pause menu's fade-in is done (`ui__ach_key_pause`: the
  confirm sound, `lt_switch_layout`, `shortcut: Achievements page opened`); on the pause menu it
  opens at the next tick. On the page `settingsProc` takes it before the list's input and closes
  the page into the game (`ui__ach_key_close`: what changed saved, the cancel sound,
  `la_host_resume_play`, the region's play layout, `shortcut: Achievements page closed (back to
  the game)`). Ignored, each with `shortcut: Achievements page ignored: <why>` (the first 8,
  then every 100th): the menus are not built, photo mode is open, on the title, the game cannot
  be paused here, only in play, on the pause menu or on the Achievements page (another Options
  page included), and a latch older than 60 frames (`the pause menu did not come up within 60
  frames`). `ui_settings_shortcut_blocked` is the delivery's test before any shortcut: a reason
  while Remap controls waits for a press or is in the ticks after one
  (`ui__settings_capture_phase`), while the touch layout editor's page is current, and on the
  game's Button configuration screen (`layout_key_config`); NULL otherwise.
- **Entry by the shortcut** (`ui_settings_states_key`, the Save states page row of Remap
  controls, F6 by default: [INPUT.md](INPUT.md#the-shortcuts), [PLATFORM.md](PLATFORM.md#hotkeys-and-dump-zips)):
  the press is latched (`settings_states.c` `s_stKeyAt`, the flip it came at); in play the window taps Start first. The
  pause menu's `entryProc` takes the latch once the menu's fade-in is done (`lt_fade_status()`
  2, after its own default restore so nothing it sets is undone) and opens the page as the row does:
  the confirm sound, `lt_switch_layout`, the page's first tick then `statesOpen` from the pause menu
  (`s_procLayout`), so Back returns to the row. On the page `statesProc` takes it before Back and
  closes the page into the game (`statesKeyClose`: the pictures released, what changed saved, the
  cancel sound, `la_host_resume_play` and the region's play layout, `closeForDebugMenu`'s way). The
  cursor of the pause menu is not moved to the row when the shortcut opens the page (`gameCursorOn`
  would leave the next pause on the row after a shortcut close); Back puts it there as for the row. A latch
  older than 60 frames (`ST_KEY_TICKS`) is dropped with a line. Ignored on the title (stage up to
  the region's `stage_title`), without the host, in photo mode, where Start cannot pause
  (`enable_game_pause`) and on any other screen. Android is not excluded: when the key was F6
  alone, a keyboard key on a phone, the page was refused there; as a row it can be a controller's
  button, which a phone has.
- **Cards** (`buildStatesPage`): the header, then four cards `ST_PITCH` (41) field lines apart from
  line `ST_Y0` (36): an image row 72 x 54 at x 40 (`lt_ext_add_image`; the picture drawn at its own
  shape inside it, centred: `lt_ext_image_fit`, a 16:9 picture as wide as the tile with bands above
  and below, nothing stretched), the label "Slot N" at
  x 124 (24 em, the only stop: the page's `rows[]` are these four, `UI_OPT_STATE_SLOT`, the action
  row their value row), the action word centred between the Options pages' arrows (`STEP_X`,
  `ARROW_*`: the pointer's roles are the value rows'), the area and play time 13 lines under the
  label (`ui__settings_area_name`, `ui__settings_play_time`: the save screen's own, in the note size) and the date 22
  lines under it (`%Y-%m-%d %H:%M`, local time). The last card's date ends on line 190; the status
  line under it is the other pages' note row (`NOTE_Y` 196, 30 high), where a text of two lines
  ends above the screen's last line (225): its capitals start on line 200 and its second line's
  descenders end on 219 in the European lettering and 221 in the Korean, the tallest. Every text
  the line shows (the page's note, the title's hint, the second press, a slot's own line, a
  Permadeath journey's) is wrapped at 580 and takes at most two lines in every language (ctest
  `settings_states` and its disc runs, `testStatusFits`, measured with `lt_ext_row_text_lines`,
  which gives the lines a text row's lettering stands on; the Asian disc's lettering is the widest,
  and the Japanese note is worded to take two lines there); a text that would not fit is logged,
  `settings: Save states status line is N lines and ends on line L of 225 (room for 2 lines): "text" (n)`.
  A status line lower than the note row has no room for a second line: from line 205 the second
  line's baseline is on line 226, under the screen's edge (issue 257). A slot not in use reads `UI_STR_STATES_EMPTY`; one that is in use
  but cannot load is greyed (`lt_ext_set_dim`) and, with the cursor on it, the status line gives the
  host's `refusal_str` (a `%s` and the colon before it cut off, `statesPlain`).
- **Actions**: Save (only where `can_save()`), Load and Delete (only on a slot in use), stepped
  by Left and Right in that order (`statesStepAct`; the arrows show while two or more apply); the
  choice is kept per slot while it is still possible. Cross (`statesPerform`) asks the host
  (`request`): 0 is accepted (the result is the host's popup, and the cards are listed again at
  the next tick), -1 shows `refusal_str` (`UI_STR_STATES_OFF` if none) as a popup. Save over a
  slot in use and Delete first show `UI_STR_STATES_CONFIRM` (the action word lowercased on its first
  letter, English only matters) in the status line and need a second Cross within two seconds
  (`ST_CONFIRM_SECONDS` times `ui_popup_vsync_hz()` page ticks); moving the cursor, stepping the
  action or waiting cancels. On the title the status line is `UI_STR_STATES_TITLE_HINT`, elsewhere
  `UI_STR_STATES_NOTE` ("A state belongs to this disc. Later versions may load it too. ...").
- **A state of another version** (`main_host.c` `states_done` and `states_other_version`, the
  host's popup after a refused load): a slot another build made is listed loadable when this build
  can translate it ([PLATFORM.md](PLATFORM.md#across-versions)); when it cannot, the card is greyed
  with `UI_STR_STATES_REFUSED_BUILD` in the status line, and Load's popup says why in the player's
  words, from `ico_state_last_refusal` (`state.h` `IcoStateBlocker`, the two versions from the
  commit texts without `-dirty`): `UI_STR_STATES_XB_OLD` for a format 1 state ("Made by version X, too old to
  load. Your memory-card saves still work."), `UI_STR_STATES_XB_CODE` for a changed function a
  thread sits in ("Made by version X; version Y changed that part of the game, so it cannot
  load. Your memory-card saves still work."), `UI_STR_STATES_XB_DATA` for the game data layout, a
  variable, a start-up value, a block or a section size ("Made by version X; version Y changed how
  progress is kept, so it cannot load. ..."), and `UI_STR_STATES_XB_PINNED` for a state nothing translates ("Only
  version X can load it. ..."). The Latin languages' texts carry their own line breaks (the popup keeps Latin lines as
  written); the log line names the function, the variable or the block.
- **Listing and pictures**: `statesOpen` lists when the page opens, then every `ST_RELIST_TICKS`
  (30) ticks and at the tick after an accepted request (`list` is cheap and cached by the host; the
  picture appears a few frames after a save). The host's picture is the game before the pause
  menu, at most 960 x 960 (a stored PNG under 2.8 MB, inside `statesDefaultLoad`'s 8 MB read), or
  the frame after the save when there is none ([PLATFORM.md](PLATFORM.md#saving-and-loading)). A slot's picture is made from its `png_path` when the
  path or `saved_at` changes (`statesPictureSync`: `texpack_load_png` and `rd_create_texture`,
  `ico_fopen` for the file) and released with `rd_destroy_texture` after its row is set to 0 when
  it changes, the slot empties, the page closes (Back, or any other layout's proc: `ui__states_release`)
  or `ui_settings_reset` runs. `ui_settings_set_states_tex_funcs` swaps the two calls for fakes (the
  tests; without `ICO_RD` the default makes none and the pictures stay empty). A picture that cannot
  be read logs `state: the picture of slot N could not be loaded (path)` once per change.
- **Back** goes to the layout it was opened from (the layout the last settings proc ran in,
  `s_procLayout`): the pause menu with the cursor on the row, or the Continue screen's file select
  (`s_stFromContinue`, logged `settings: Save states closed, back to the Continue screen`), whose
  first tick reads the card again as on any entry (`fileMask` 0, the files' cursor on its
  default). The title's logo stays down while the page covers the title and shows again on the
  Continue screen (`port/game/title_logo.c`).
- **After a load** (`ui_settings_sync_after_state_load`, called by the host after the restore):
  the pictures are released, the entry becomes the pause menu, the default cursor of the pause
  layout is the Save states row (and the current one if the pause menu is up), and a page still
  showing closes at its next tick without a sound or a save (`statesLeaveQuiet`).

ctest `settings_states` (and `_jpn`, `_kor`, `_cn`, `_ntsc`, `_aug6`, `_jun26`, which run the pause
rows, Extras and the Continue prompt on those discs' numbers): the pause rows' places and links with
and without the host or a stage, Extras' nine rows from both entries with and without the host, the
Continue prompt (no layout and the item handed on without the host; with it the chain, the glyph
and words, hidden until the files show, its lines, a confirm on a file reaching the file select
unchanged, Square and a click opening the page with Load and Delete only, Back to the file select
from its first tick, a load closing to the pause menu), the four cards' texts, geometry and
pictures, the actions, the confirm rule, the title, Back, the page after a load, the pictures' box at
their own shape (16:9, 4:3 and a tall one in the tile), and F6 on every disc (in play: Start asked
for and the page once the pause menu is up, Back to the row; on the pause menu the page; on the
page back to the game; a late press dropped; each ignore with its line).

## Tests

Each is a ctest of `port/ui/CMakeLists.txt`; the Settings tests share a fixture:

- `ui` (`test/ui_test.c`): the embedded fonts, UTF-8 decoding, measuring, the string tables, the
  layout extension through the real `layout_texture.c`, a Japanese popup body's line break.
  `ui_jpn` (`ui_test jpn`): the glyph rows and rectangles, the table sizes and the pad convention
  on the Japanese disc; `ui_kor`, `ui_cn` the same on theirs. `testGlyphArt` (in `ui` and each of
  them, on that disc's glyph table, recording only): `lt_ext_glyph_of_row` finds every button's
  source row and Button Configuration's second block (the L1 and Square rows + 8) and no word,
  arrow or rectangle of another file; with PlayStation the glyph rows are the texture path and the
  frame is the same after the sets as before; with Xbox, Nintendo and Wii Classic each glyph row is
  one sprite from an atlas, centred in its disc box within a tenth of a unit (under half an output
  pixel) and wholly inside it, at the art's aspect, the size its group's fit for that box gives
  it (`pad_glyphs_fit_box`), the cell inside the atlas holding the
  art, the sprite's colour and the packet's blend; with R1 on a full-pull picture
  (`pad_glyphs_set_source_override`) under PlayStation, R1's row alone a text row and one sprite
  from the source pictures' atlas inside its box and centred at that picture's own fit, the other
  nine rows the texture path; under Xbox the same sprite, its draw key differing from the Xbox
  picture's once the override is cleared.
- `pad_glyphs` (`test/pad_glyphs_test.c`): the button pictures' core, CPU only
  ([Button pictures](#button-pictures)): every set's shipped pieces read and the rest missing
  (Xbox, Nintendo, Xbox One / Series, First Xbox and NVIDIA SHIELD eleven, the Wii Classic Controller's stick
  presses missing and falling back, the added sets by their tables), the contributor's corrections
  of 12 December 2026
  (`testCorrections`: the Wii Classic L1 and R1 the full-pull pictures' texels, the Pro's the plain
  L and R and its other six the Wii Classic files, the Dreamcast's L2 and R2 the Nintendo L1 and
  R1 texels, its C and Z on L1 and R1 and its D on Select, the Ouya's L1 .. R3 the Xbox texels),
  the contributor's pictures of 14 and 17 December 2026 (`testSelects`: Select in exactly the
  sets that ship it, the Minus one file in the Nintendo and Wii sets, the Xbox One / Series set
  the Xbox texels with its own View, the Nintendo 64's R and L the Nintendo R1 and L1 texels, its
  four C buttons told apart by their triangles' tips, the Xbox LS and RS fit as without the Back),
  the contributor's pictures of 18 and 19 December 2026 (`testDecember18`: the Stadia faces the
  Nintendo white letters at the Xbox places, the Luna set the Xbox texels with its own action
  button, the Fire A the Nintendo A and its B, X and Y the Dreamcast outlines in their colours,
  each file's colours, the touchpad's linear gradient half way, the 142-unit Options drawn at 256
  rows, the PlayStation 4 / 5 set the touchpad alone), the contributor's pictures of 20 December
  2026 (`testDecember20`: the NVIDIA SHIELD set the Xbox texels with its own Back, the first
  Xbox's Back a third one, the two files' ink boxes and colours),
  Select a group of its own in the group fits, the added sets' atlases with a cell for each shipped piece
  and none for the rest and each piece's colour (the file in that place), the reader's paths,
  shared rules and line caps on synthetic files and their refusals, every piece at
  the atlases' heights and the stick presses at every height to 256 rows, `pad_glyphs_has` per
  set in force, each ink box inside its
  viewBox, their aspects (the ink's), the capitals one lettering height and the Wii Classic a, x, y
  against its b, fill and stroke present and the alpha within 0x80; every piece at 24, 48 and 96
  rows reaching all four sides of its raster within a pixel, every capital of a set the same height
  within a pixel, the Wii Classic b as tall as the Nintendo B; the group fits (every face, or
  shoulder, piece inside a box or circle at one scale, one touching, twice the button twice the
  scale); the Xbox B and A at 24 and 96 rows
  (the B's ink box, the fill in a stem, the stroke beside it, the stem's stroke corners and the
  bowls' clear ones, the holes without fill); a ring of two same-way squares, empty with `evenodd`
  and filled without; the 40 x 24 LB's and 24 x 32 b's ink boxes and sizes; the absolute path forms
  drawing as the relative ones; broken files refused, their set incomplete and refused as the style
  in force; every set piece's raster at 24 and 96 rows equal to its hash from before the reader
  took gradients and two paths; the full-pull pictures at 24 and 96 rows (their ink boxes, the
  letter's grey and black stroke, the burst's gradient worked out at a texel near its centre and at
  its tip, the burst over the letter's foot); two paths, two rules and a gradient read, with and
  without its matrix alike, a linear gradient with and without its matrix alike and its colour
  along the vector, an open subpath on a filled path filled as if closed with its stroke left
  open, and each new refusal with its named reason; the source override with
  PlayStation and with Xbox in force (drawn, its aspect, height, own fit and draw key, the group
  untouched, cleared, out of range, a refused picture never drawn) and the source atlas. Every
  sample point comes from the file's path data.
- `strings_complete` (`test/strings_complete_test.c`): every table defines every id with the
  English entry's conversions, the serial notes on every disc, the sheet language, the menu
  language's rule, the Japanese line-break rules.
- `settings` (`test/settings_test.c`): the menu over fake PAL-shaped tables: pages and labels, the
  entry repoint, the title and pause rows' places, navigation through the real `layout_texture.c`,
  the game's settings on the pages, what is written.
- `settings_pads` (`test/settings_pads_test.c`, the European disc only, moved out of
  `settings_test.c` to keep that file under the 256 KiB cap): `testButtonPictures`: Auto's set
  from a faked last pad kind (`ico_input_note_pad_kind`, GameCube, Joy-Con, PlayStation 4 / 5,
  Stadia, Luna and NVIDIA SHIELD among them) with one change counted a change, Wii Classic, Wii Classic
  Controller Pro, Nintendo 64, Xbox One / Series and Amazon Fire only by hand (the Pro without
  stick pictures and with its Minus on Select; the Nintendo 64 with its L on Select and no stick
  pictures; the Xbox One / Series with its View and LS and RS; the Dreamcast with its D on Select;
  Stadia, Luna, Fire, PlayStation 4 / 5, NVIDIA SHIELD and First Xbox with their Select
  pictures), the row's twenty values
  around from the title and the
  pause menu with the key written and saved on leaving, an incomplete set
  (`pad_glyphs_test_source`) skipped and the file's word for it read as Auto, an unknown word read
  as Auto.
- `settings_states` (`test/settings_states_test.c`): the Save states page, the pause menu's row
  and the Continue screen's prompt over a fake host ([Save states](#save-states)).
- `settings_extras` (`test/settings_extras_test.c`): the Extras page from the title and the pause
  menu, Credits, Models, Unused content over a fake host, Characters with a faked viewer, the pages
  that hide the logo.
- `settings_extra` (`test/settings_extra_test.c`): further Settings tests, one function per
  feature, kept in their own file under the source size cap of `tools/check_no_rom.sh`; new
  Settings tests go here (`port/ui/CMakeLists.txt`), or into a program of their own once it is
  near the cap.
- `settings_step` (`test/settings_step_test.c`, and `_jpn`, `_kor`, `_cn`): holding Left or Right
  on Gamma (the press alone at 15 ticks, the first repeat at 16, every 3rd tick after, release and
  hold again, the other direction, the stick's emulation, held at 1 and 100, 1..100 in 98 repeats,
  presses with gaps), a wrapping row (Filter) held for 75 ticks stepping once, L1/R1 by 10 on the
  four colour rows (held at 1 and 100, nothing on Filter, written on leaving the page), Square's 50,
  the repeating rows list, and Mirror mode's stick on the menus (the frame's negated x taken back
  by `lt_analog2Pad` through `ico_pad_menu_stick_x`, `docs/port/INPUT.md`).
- `settings_adapter` (`test/settings_adapter_test.c`): the Graphics card row and Apply on another
  card over a fake host ([Graphics > Apply](#graphics--apply)); `testSoftware` (issue 243): the
  Graphics API row's words and note when the processor draws, the Why is the game slow? row
  (hidden with a graphics chip and with a host that has no `softNotice`, its words and note,
  Cross asking the host for the notice each time with nothing switched or written, shown with one
  renderer name), each cause's body, and in every language the flag notice's three numbered steps
  (the flag in the first, the page's Restart in the second, the Chromebook in the third), the
  words the Chromebook notices never use and every body's length; and by the pointer: pointing
  at that row moves the cursor there, a click asks for the notice, and the touch layer's row
  question finds the row. `ui`'s popups block: `ui_popup_has_title`.
- `settings_desktop` (`test/settings_desktop_test.c`): Extras' Add to the applications menu row over a fake
  handler (hidden without one and on the pause menu, after Add to Steam, Cross, the popups, the
  strings; `_jpn`, `_kor`, `_cn`: the disc's confirm button).
- `settings_kb2` (`test/settings_kb2_test.c`): Controls > Keyboard for player 2 and the Remap
  page's Player row and Yorda's keys ([Remap controls](#remap-controls)): the row from the title
  and the pause menu, the page off and on, her capture (keys only), one key one row, Square, Reset,
  what Back writes and reads back, the page left on her view opening again on Ico's, a key of hers
  captured for Ico leaving her rows with the switch on or off; `_jpn`, `_kor`, `_cn`: the same on those discs' numbers.
- `settings_marks` (`test/settings_marks_test.c`; `_jpn`, `_kor`, `_cn`, `_ntsc`, `_aug6`,
  `_jun26`: the same on those discs): the window marks on every page (issue 255). The list
  component alone at 0 to 20 items in the three column styles (no mark to eight items, the marks'
  places, the down mark alone at the top, both in the middle, the up mark alone at the end, the
  wrap at both ends, a list that shrinks); then every Settings page that has a layout, from the
  title, from the pause menu and with Keyboard for player 2 on, walked down past its last row and
  back up: at every step a row or item above the window means the up mark is shown and one below
  the down mark, and neither is shown otherwise; a page with more rows than slots and no marks
  fails, so does a page that is not walked unless it is in the table of pages without a window
  (`kFixed`: States, the RetroAchievements sign-in, the touch layout editor, with the reason).
- `settings_invert` (`test/settings_invert_test.c`): Controls > Invert camera left/right and
  up/down: the rows from the title and the pause menu, on a computer and a phone, after Stick fix,
  Off, a note under each, no Invert mouse up/down row (Mouse camera, Mouse sensitivity, Mouse
  camera speed), their value boxes and Keyboard for player 2's (Right and Left flip it), Right
  writing `camera_invert_x` alone and the config read back, an old `mouse_invert_y = true` shown as
  up/down On and not written over; with both On and the right stick held through `scePadRead` the
  menu's cursor moving only by the presses; photo mode's free camera turning right and up as with
  them Off, and down with its own `[photo] invert_y` (the two never stack); `_jpn`, `_kor`, `_cn`:
  the rows and the menus on those discs' numbers.
- `settings_backup` (`test/settings_backup_test.c`): Extras' backup rows over a fake host
  ([Extras > Back up your data and Restore from a backup](#extras--back-up-your-data-and-restore-from-a-backup)).
- `settings_render` (`test/settings_photo_test.c` with `SETTINGS_RENDER`): every screen through rd
  on a Vulkan device, written as PNGs, the words as sheet strips in the scene list, photo mode's
  panel in every language. The button pictures: the model viewer's prompt lines at 1x with each
  set (`settings_pad_glyphs_<set>.png`: every glyph row one sprite from an atlas in its box and
  centred on it, the pixels there not the stand-in sheet's, flat opaque art the texel times the
  sprite's colour); photo mode's panel with Xbox (ten pictures from the atlas, none from the
  sheets, seven centred on a disc picture's box within half a pixel and inside it, the faces one
  height and the shoulders one height, one of each filling its box, the LS and RS in L3's and
  R3's word places and the Back in Select's; per set the L3, R3 and Select (Reset) items' pieces,
  the words kept: Xbox, Xbox One / Series, Amazon Luna, NVIDIA SHIELD, the first Xbox and Nintendo
  the stick pictures and Select, the Ouya the stick pictures alone, the Wii Classic Controller, the Dreamcast, the Nintendo
  64, Stadia, Amazon Fire and PlayStation 4 / 5 Select alone, PlayStation the words); the touch overlay at 1080p
  (`settings_touch_<set>_1080.png`: with Xbox every zone with a picture takes the art, the Select
  key's Back inside the key and centred on it within half a pixel,
  `ui__touch_art_zones`; for each set each picture centred on its button within half a pixel and
  inside its circle or key box, the faces at one scale and the shoulder keys at one, the tightest
  at its limit, and every button at 0.5 and 2 times its size giving pictures 0.5 and 2 times as
  large within a pixel, `ui__touch_art_quad`; PSP/Vita taking the art on L1 and R1 alone; the
  Dreamcast on the eight and its D on the Select key, inside the key and centred within half a
  pixel; the NVIDIA SHIELD and first Xbox sets each with its Back on the Select key the same way
  (`settings_touch_shield_1080.png`, `settings_touch_first_xbox_1080.png`); then L3 and R3 on the screen, `ico_touch_gate_set`:
  their LS and RS art with Xbox and Nintendo, centred on the button and inside its circle, none
  with PlayStation or the Wii Classic Controller). The full-pull pictures (set directly with
  `pad_glyphs_set_source_override`) under PlayStation: the prompt line with R1's
  (`settings_pad_glyphs_r_full.png`: one sprite from the source pictures' atlas in R1's box and
  centred, most of its pixels not the stand-in sheet's, every pixel outside that box the
  PlayStation frame's); photo mode's panel with R1's and L3's (six sheet pictures, two from the
  source pictures, R1's on its disc box); the touch buttons with Xbox and R1's set: the same art
  zones, R1's quad and pixels unchanged, the override still set after the draw.
- `settings_jpn`, `settings_extras_jpn`, `settings_extra_jpn`, `settings_render_jpn` (each program
  with `jpn`): the Japanese disc over the fixture's tables at its numbers (`fxLayout`, `fxRow`):
  the rows it has not and the Menu language row, Circle confirming and Cross or Triangle going
  back, the title's rows and the copyright's halves placed, the notes naming SCPS-11003, Extras,
  the mouse (a click is Circle; the buttons traded in menus only), the prompts' Circle, the menu
  language Japanese by default (`settings_title_jpn.png`, `settings_main_jpn.png`), and the
  boot's hand-over to the title with Skip the opening (`testSkipOpeningTitle`, which the European
  run makes too: the boot's layout to the scene layout, the title's switch only once that layout
  has faded in, `lt_host_boot_settled`).
- `menu_text` (`test/menu_text_test.c`): the menu text table against the boot ELF's rows, every
  string drawable, the hook through the real `layout_texture.c`; the six other discs' tables
  (the USA disc, the 2001 discs, the Japanese, Korean and Asian discs) without a disc
  (`testDiscTables`: rows inside the disc's count, once, sorted,
  rectangles and strips sane, every European item reached or on the disc's absent list; with each
  disc selected no row drawn without a translation, with one each row its item moved by `dx`,
  `dy`, a strip number of its own).
- `menu_text_ntsc`, `menu_text_aug6`, `menu_text_jun26` (`test/menu_region_test.c rows <slug>`):
  over the disc's boot ELF's tables (`ICO_BASE_ELF_NTSC`, `ICO_BASE_ELF_AUG6`,
  `ICO_BASE_ELF_JUN26`), each table row's rectangle the disc's; no row drawn from the table
  without a translation, with one exactly the table's rows. 77 without the ELF.
- `menu_look` (`test/menu_look_test.c`, `test/menu_sheets.c`): the menus' strips against the
  player's sheets through the sheet shader's CPU reference; the sheets' survey is its record, and
  it pins the port's look (the outline's grey 100, the falloff tables, the eight levels, the solid
  threshold) and the picture limits that look measures, not a match to the sheets. Its
  development modes, from the environment: `ICO_MENU_LOOK_FIT=1` (the levels and greys),
  `ICO_MENU_LOOK_GEOFIT=1` (the table's geometry), `ICO_MENU_LOOK_REF46=1` (the title's publisher
  plate measured: its outline's falloff, steps and dither), `ICO_MENU_LOOK_OUTLINE=1` (the
  menus' words in candidate outline looks beside the plate, through `sheet_ref.h`'s `SheetLook`;
  contact sheets to choose the menu look from) and `ICO_MENU_LOOK_COVERAGE=1` (those words'
  strip coverage and the plate's rows as PGM files, the outline design page's material)
  ([TESTING_PROGRAMS.md](TESTING_PROGRAMS.md)).
- `menu_text_jpn`, `menu_look_jpn`, `menu_text_kor`, `menu_look_kor`, `menu_text_cn`,
  `menu_look_cn` (`test/menu_region_test.c` with a slug, and `test/menu_sheets.c`): over the disc's
  boot ELF's tables (`ICO_BASE_ELF_JPN`, `ICO_BASE_ELF_KOR`, `ICO_BASE_ELF_CN`), the region's layouts by their procedures, the title, pause and memory card
  rows, the glyph rows' rectangles and heights, then the disc's own menu text table as
  `menu_text_ntsc` checks it (no row drawn from it without a translation, with one exactly the
  table's rows); with the
  disc's image (`ICO_DISC_IMAGE_JPN`, `ICO_DISC_IMAGE_KOR`, `ICO_DISC_IMAGE_CN`) each glyph
  rectangle's ink, the pause and title words' fill and rim, `kSheetInk[UI_SHEET_JA]`,
  `kSheetInk[UI_SHEET_KO]` or `kSheetInk[UI_SHEET_ZH]` held to
  them, and the port's words' box against the disc's rows. 77 without them.
- `font_coverage` (`test/font_coverage_test.c`, `test/font_corpus/`): every character the port
  draws, in the eight languages, has a glyph in one of the four fonts; a Japanese character is
  Noto Sans JP's own glyph, a Hangul one Noto Sans KR's, a Chinese-only ideograph Noto Sans TC's,
  and the face order follows the language (`ui__font_prefer_chinese`). `font_audit`,
  `font_subset_ja`, `font_subset_ko` and `font_subset_zh` (`port/test/CMakeLists.txt`) check the subsets' recorded code points without
  a build.
- `font_edge` (`test/font_edge_test.c`): plain text on the output at Enhanced 1080p and 4K, and
  the overlay unmirrored.
- `gallery` (`test/gallery_test.c`): the music gallery's list from the base ELF's tables.
  `gallery_jpn` (`gallery_test --jpn`): every disc's 105 `adpcmFile` paths equal row for row (the
  names are keyed by the row), then the list from the Japanese tables and image.
- `gallery_sweep` (`test/gallery_sweep.py`), `credits_headless` (`test/credits_headless.py`, with
  `test/headless_common.py`): the headless game through Extras > Music and Extras > Credits.
- `ui_mouse` (`test/ui_mouse_test.c`): the pointer's arithmetic and hit test.

`test/settings_fixture.h` and `settings_fixture.c` are the shared fixture: stubs for the game's
imports, fake tables (`fakeTables`, `setRow`, `setLayout`), the tick drivers (`frame`, `settle`,
`press`), the config helpers (`useConfig`, `writeFile`), the navigation (`enterMain`, `openPage`,
`pauseToMain`), the row lookups (`labelsAre`, `rowWithText`, `noteStarting`, `checkPageFits`,
`mainLink`: the Main row that opens a page, so a walk does not count Main's rows)
and the fake hosts; it is compiled once per test executable, with `SETTINGS_RENDER` for
`settings_render` (`port/ui/test/settings_fixture.h`, header comment). [TESTING.md](TESTING.md)
has how to run them.
