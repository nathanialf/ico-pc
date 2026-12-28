/*
 * port/game/options.h
 *
 * The port's gameplay options: one place that holds
 * them, so that the game hooks, the input layer, the audio layer and the
 * Settings menu all read and write the same values.
 *
 * Each option is read once from config.toml ([gameplay], via
 * ico_config_get_bool) the first time it is asked for, and can be set at run
 * time. Every default is the original game's behaviour, except
 * circle_back (default-on port behaviour).
 *
 * Five options are rows of the journey's difficulty record (difficulty.h),
 * chosen per save on the New Game screen, not config keys: Shadows never
 * take Yorda (yorda_safe), Time to rescue Yorda (pit_time), Shadow speed
 * (shadow_speed), Yorda trips (yorda_trips) and Shadows attack together
 * (shadows_together).  Their accessors below read the active record and
 * their setters edit it; their old [gameplay] keys are retired (read once
 * more only by a save's carry-over, ico_difficulty_from_config).
 *
 *   [gameplay] stick_fix   false  the stick fix (off on every platform)
 *   (row)      yorda_safe  off    the shadows never take Yorda
 *   (row)      pit_time    original  the time a shadow takes to pull Yorda
 *                                 into a pit (4..30 seconds)
 *   (row)      shadow_speed original  how fast shadows walk, run and fly
 *                                 (slower..fastest)
 *   (row)      shadows_together
 *                          off    no turns: a shadow attacks while another
 *                                 does (enemy_act.c EnemyUtil_isOtherStatus)
 *   [gameplay] door_fix    false  holding hands, an arrival does not send
 *                                 Ico and Yorda straight back through the
 *                                 door they came in by (door_grace.h)
 *   (row)      yorda_trips off    after 3 s of Ico running pulling her by
 *                                 the hand Yorda trips and falls, the main
 *                                 gate's second stage's fall and rule
 *                                 (yorda_trip.h)
 *   [gameplay] mirror      false  mirrored play (negated stick X, swapped pan)
 *   [gameplay] natural_chains
 *                          false  a chain let down for the player keeps its
 *                                 links' size and shows more of itself as it
 *                                 comes down (port/render/rd_chain.h); draw
 *                                 only, so no pad-recording key
 *   [gameplay] skip_opening
 *                          false  the boot starts at the title screen: no
 *                                 Sony presents sign and no opening scene
 *                                 (common/src/kanbanBoot.c, script/src/op.c);
 *                                 a pad-recording key (boot timing)
 *   [gameplay] second_memory_card
 *                          false  a second memory card in port 1, the
 *                                 folder memcard2 beside memcard
 *                                 (host_config.h ico_host_saves2_dir); the
 *                                 game's own save and load screens offer
 *                                 both cards. The card is the host's, not
 *                                 the simulation's: no pad-recording key
 *   [gameplay] hold_type   "disc" Yorda's hand: "disc" plays the disc's own
 *                                 way (A on the European, Japanese, Korean and
 *                                 Asian discs, B on the three 2001 discs);
 *                                 "hold" keeps R1 held (the game's Hold type
 *                                 A); "toggle" takes it with one press and
 *                                 lets go with another (B)
 *   [gameplay] zoom_type   "hold" the zoom button (R2): "hold" zooms in while
 *                                 it is held (the game's own, every disc);
 *                                 "toggle" zooms in with one press and out
 *                                 with the next (zoom_toggle.h); a
 *                                 pad-recording key
 *   [gameplay] zoom_keep_on_cut
 *                          false  true: a cutscene's held zoom stays at a
 *                                 shot change (the European body's
 *                                 look-around; zoom_toggle.h ico_zoom_cut);
 *                                 a pad-recording key
 *   [gameplay] game_speed, fast_forward_speed
 *                          1, 2  the game's speed, 1 to 4 times, and what the
 *                                 Fast forward shortcut turns on
 *                                 (game_speed.h, which has their accessors)
 *   [gameplay] camera_reset
 *                          "off"  "on": a press of R3 puts the player's
 *                                 look-around back on the boy at once
 *                                 (camera_reset.h); a pad-recording key
 *   [gameplay] yorda_look  "off"  "hold" or "toggle": L3 turns the boy's head and
 *                                 the camera to Yorda without calling her
 *                                 (yorda_look.h); a pad-recording key
 *   [gameplay] developer_mode
 *                          false  the development build's debug menu and
 *                                 debug options
 *   [game] circle_back     true   Circle backs out of the game's menus as
 *                                 Triangle does;
 *                                 false is the PS2's behaviour (the
 *                                 European disc's; the Japanese disc's
 *                                 menus confirm with Circle)
 *   [ui] language          auto   the language of the port's own text:
 *                                 auto (the community translation in
 *                                 force, else Japanese on the Japanese
 *                                 disc, the game's language on the
 *                                 European one) or en, fr, de, it, es,
 *                                 ja, ko, zh, ru-bobttz, ru-cobra838, pt-br
 *   [game] text_language   ""     a community translation of the game's
 *                                 menu words and subtitles, drawn as text
 *                                 over the disc data (the European disc's
 *                                 English, every other disc's own): ""
 *                                 none or ru-bobttz, ru-cobra838 or pt-br
 *   [input] button_pictures
 *                          "auto" the button pictures drawn: "auto" (the
 *                                 controller pressed last), "playstation"
 *                                 or a set's word ("xbox" .. "xbox_one",
 *                                 ICO_BUTTON_PICTURES_* below)
 *   [developer] keep_stage_settings
 *                          false  true, with developer mode: the values
 *                                 changed in the Stage Setting tools stay
 *                                 when the next area loads
 *                                 (stage_tool_keep.h); a pad-recording key
 *   [dev] debug_option     0      with developer mode: non-zero loads the
 *                                 debug option table the Debug Mode page saves
 *
 * Game code (ico2/) reads ico_opt_yorda_safe() and ico_opt_developer_mode()
 * under #ifdef ICO_HOST only; door_fix is read by door_grace.c, which the
 * game's exit check calls; natural_chains by seki/src/BgAnimation.c under
 * #ifdef ICO_RD (the window build); skip_opening by common/src/kanbanBoot.c
 * and script/src/op.c; shadows_together by fumi/src/enemy_act.c
 * (ico_opt_shadow_waits).
 */
#ifndef ICO_PORT_GAME_OPTIONS_H
#define ICO_PORT_GAME_OPTIONS_H

/* The model viewer is up (port/game/model_viewer.h), from the
   model's choice until the title is back.  While it is set, a loading
   stage other than the title starts no script (common/src/sceneManager.c),
   a motion enters no effect (sugipon/src/frameDependSequence.c playEff)
   and the achievements are suspended (gamestate.c); nothing else reads it. */
extern int ico_mv_active;

int ico_opt_stick_fix(void);
void ico_opt_set_stick_fix(int on);
/* stick_fix's default when config.toml has none: off on every platform
   (ico_opt_stick_fix_default_for ignores its argument); a file that names
   the key keeps its value.  The one default every reader of
   gameplay.stick_fix uses. */
int ico_opt_stick_fix_default_for(int android);
int ico_opt_stick_fix_default(void);
int ico_opt_yorda_safe(void);
void ico_opt_set_yorda_safe(int on);
/* Time to rescue Yorda (the record's pit_time row, default Original): how long a shadow takes to pull
   Yorda into a pit, in whole seconds ICO_PIT_MIN_SECONDS..ICO_PIT_MAX_SECONDS
   (an integer in the file), or "original" (the disc's own time).  The pull-in
   is the five SINK motions A to E the shadow plays one after the other
   (ico2/fumi/src/enemy_act.c actEnemyKidnapEnd); the disc's own length is
   ico_opt_pit_chain_ticks() game ticks at 30 a second (25 at 50 Hz, each
   moving the motions on 1.2 frames: the same seconds), 15.4 s on the
   released discs.  The time factor is the seconds over that length (1 for
   Original); the five motions' play speed is 1/factor.  A value equal to the
   whole-second base (ico_opt_pit_base_seconds, 15) reads as Original.  The
   words of the earlier versions still read: half, longer, double, triple are
   1/2, 1.5, 2 and 3 times the disc's own time in whole seconds, held to the
   range.  Logs "gameplay: pit time <value> (...)" with the disc's length and
   the factor at the first read and on change. */
#define ICO_PIT_ORIGINAL 0
#define ICO_PIT_MIN_SECONDS 4
#define ICO_PIT_MAX_SECONDS 30
/* 0 (ICO_PIT_ORIGINAL) or the seconds set */
int ico_opt_pit_time(void);
/* 0, or the base: Original; else the seconds, held to the range */
void ico_opt_set_pit_time(int seconds);
/* the seconds the row shows: the value, or the base for Original */
int ico_opt_pit_seconds(void);
/* the disc's own pull-in in game ticks (SINK_A..D played to their last frame,
   SINK_E to frame 51, where the game takes Yorda): 462 on the released discs,
   463 on the June 2001 demo (port/game/test/pit_dive_base_test.c reads both
   from each disc); for a region slug, and for the disc in use */
int ico_opt_pit_chain_ticks_for(const char *slug);
int ico_opt_pit_chain_ticks(void);
/* that time in whole seconds, rounded (15 on every disc) */
int ico_opt_pit_base_seconds(void);
/* the value text reads in the file ("original", "8", or an earlier version's
   word) as ico_opt_pit_time keeps it, for a pull-in of ticks; *note 1 when
   the text was not one (reads Original) or a number held to the range, 2
   when an earlier version's word was held to it ("double", "triple": 30) */
int ico_opt_pit_parse(const char *text, int ticks, int *note);
float ico_opt_pit_time_factor(void);
/* the dive's play-speed ratio actEnemyKidnapEnd reserves: 1/factor, or 2/factor
   under a stage camera effect (the game's own 2x; the game's 5 s timeout there
   is scaled by the factor too) */
float ico_opt_pit_dive_ratio(int camera);
/* Shadow speed (the record's shadow_speed row, default Original): how fast shadows walk, run and fly.
   The names are slower, original, faster, fastest (ICO_SPEED_*); the factors 0.75, 1,
   1.25, 1.5.  Walking and running scale by the play speed of the shadow's motion
   (ico2/fumi/src/act-game.c ACTGame_SetMotionPlaySpeedRatio_Exec), flying by the forward
   push of flyCoreLoop (ico2/fumi/src/commonact.c); the turn per tick of those motions scales too (ico_opt_shadow_turn_limit).  Only the locomotion motions take the
   factor (ico_opt_shadow_speed_motion): attacks, grabs, hits, the dissolve, the pit dive
   (pit_time owns it) keep the game's play speed, so the AI's tick-counted
   waits stay in step with them (review finding 15); not a frozen shadow, not how often
   they attack.  Logs "gameplay: shadow speed <name> (x<factor>)" at the first read and on
   change. */
#define ICO_SPEED_SLOWER 0
#define ICO_SPEED_ORIGINAL 1
#define ICO_SPEED_FASTER 2
#define ICO_SPEED_FASTEST 3
#define ICO_SPEED_COUNT 4
int ico_opt_shadow_speed(void);
void ico_opt_set_shadow_speed(int v);
float ico_opt_shadow_speed_factor(void);
/* SetMotionDirectionSmooze's turn limit s (degrees a tick) for an actor of GObj kind and
   ctrl.motion: a shadow (kind 4) on a locomotion motion turns by s times the speed factor,
   so its path is the original's path played faster (the same circle); anything else, and
   the factor 1, return s unchanged.  Logs the first 8 and every 100th scaled turn. */
float ico_opt_shadow_turn_limit(int kind, int motion, float s);
/* 1 when motion (a motionKind index, a shadow's ctrl.motion) is one of this disc's
   shadow locomotion motions, by their names in the disc's motion table (the decomp's
   generated motion-def.c): "EN1 FLY", "EN1 CARRY_FLY", "EN1 WALKLOOP1/2",
   "EN1 RUNLOOP1-4", "EN1 CARRY_RUN", and "EN1 CARRY_RUN_13C" (the later discs) or
   "EN1 CARRY_WALK" (the 2001 discs and the North American one); the June 2001 demo's
   second "EN1 FLY" and its big shadow's "EN3 WALKLOOP1", "EN3 LIFT_WALK" and
   "EN3 CARRY_WALK".  European, Japanese, Korean and Chinese: 836, 838, 841-846, 941, 942;
   North American: 790, 792, 795-800, 888, 889; August 2001: 792, 794, 797-802, 890, 891;
   June 2001: 823, 825, 828-833, 923, 924, 942, 944, 955. */
int ico_opt_shadow_speed_motion(int motion);
/* Shadows attack together (the record's shadows_together row, default Off).  The game
   holds a Shadow back from its attack while another Shadow is in its attack (act mode
   15) or has its attack mail out (ico2/fumi/src/enemy_act.c EnemyUtil_isOtherStatus:
   the change to the ATTACK brain, the ATTACK brain's mails, the swipe on the way to
   Yorda), so they take turns; with the option on none is held back.  Their approach,
   waits, attack chances, dodges and the kidnap are the game's either way, and one
   Shadow carries Yorda at a time (she has one carrier).  Logs "gameplay: shadows attack
   together: 1 at once (the game's turns)" or "...: all at once (no turns)" at the first
   read and on a change. */
int ico_opt_shadows_together(void);
void ico_opt_set_shadows_together(int on);
/* The hook's answer: 1 when a Shadow waits (other_attacking and the option off), else
   0.  Each 0 given for other_attacking (a turn the option skipped) is counted, and
   logged the first 8 times, then every 100th:
   "gameplay: shadows attack together: a shadow did not wait for another's attack (N
   this run)". */
int ico_opt_shadow_waits(int other_attacking);
/* the turns skipped this run (the count of that log line) */
unsigned long ico_opt_shadows_together_went(void);
/* [gameplay] door_fix (default false): the doorway fix of door_grace.h */
int ico_opt_door_fix(void);
void ico_opt_set_door_fix(int on);
/* Yorda trips (the record's yorda_trips row, default Off; yorda_trip.h).  Logs
   "gameplay: yorda trips on|off" at its first read and on a change; the stage
   load adds her motions from the next stage on. */
int ico_opt_yorda_trips(void);
void ico_opt_set_yorda_trips(int on);
/* [gameplay] natural_chains (default false): Natural chains (rd_chain.h) */
int ico_opt_natural_chains(void);
void ico_opt_set_natural_chains(int on);
/* [gameplay] skip_opening (default false): Skip the opening, read by the
   boot (kanbanBoot.c at its start, op.c at the title script's first entry),
   so a change takes effect at the next start */
int ico_opt_skip_opening(void);
void ico_opt_set_skip_opening(int on);
/* [gameplay] second_memory_card (default false): Second memory card.  Logs
   "gameplay: second memory card on|off" at its first read and on a change.
   The listener (main_host.c: host_config.h ico_host_set_second_card and
   port/save/mc_host.h ico_mc_host_second_card_changed) puts the card in or
   takes it out at once. */
int ico_opt_second_memory_card(void);
void ico_opt_set_second_memory_card(int on);
/* Called with the new value on every ico_opt_set_second_memory_card, and once
   at registration with the current one.  NULL unregisters.  One listener. */
void ico_opt_set_second_memory_card_listener(void (*fn)(int on));
/* Mirror mode: ico_input negates the stick X (ico_input_mirror), the audio
   host swaps the pan (ico_audio_pan_mirror), the renderer flips the picture
   (rd.h rd_set_mirror, through the listener below).
   The value is the run's: [gameplay] mirror (default false) until the
   player picks at New Game (port/ui/settings.h ui_new_game_screen_*) or loads a
   save, whose slot's flag the port config keeps (below). */
int ico_opt_mirror(void);
void ico_opt_set_mirror(int on);
/* Called with the new value on every ico_opt_set_mirror, and once at
   registration with the current one (the Settings module registers the
   renderer's rd_set_mirror).  NULL unregisters.  One listener. */
void ico_opt_set_mirror_listener(void (*fn)(int on));
/* The title (layout_action.c, ICO_HOST): no run is in progress, so the
   value goes back to [gameplay] mirror (default false), and the journey's
   difficulty to Normal (ico_difficulty_reset). */
void ico_opt_mirror_reset(void);

/* The mirror flag of each save slot, kept in config.toml, never in the card
   files:
     [mirror] slot_N = true/false     the run's flag when slot N was saved
              slot_N_sum = <uint32>   that save's game-block checksum
   N is the save file's number (game.00N, 0..9).  Each disc has its own
   keys, its saves being another card directory: slot_N and slot_N_sum
   for the European disc, jpn_slot_N and jpn_slot_N_sum for the Japanese
   one, kor_slot_N and kor_slot_N_sum for the Korean one (port/core/region.h
   key_prefix, by the selected region).  The checksum ties the
   entry to the save it was written for: a slot overwritten elsewhere (a
   PS2 save copied in, another folder card) has another sum and reads Off.
   ico_mirror_slot_saved writes both keys from the run's value and saves
   the file (0, or -1 when it cannot be written); ico_mirror_slot_loaded
   reads them back, sets the run's value (Off without a matching entry) and
   returns it. */
int ico_mirror_slot_saved(int slot, unsigned int sum);
int ico_mirror_slot_loaded(int slot, unsigned int sum);
/* The stored entry: 1 or 0, -1 when there is none or its sum differs. */
int ico_mirror_slot_get(int slot, unsigned int sum);
/* Players (the game's girlControlMode: 0 one player, 1 two, Yorda on the
   second controller) of each save slot on the discs whose game block has no
   word for it (the North American disc, the August 2001 preview and the
   June 2001 demo: mcard.c gameblock_write writes it after the game block on
   the others), kept in config.toml as the mirror flag is:
     [players] slot_N = 1 or 2          the count when slot N was saved
               slot_N_sum = <uint32>    that save's game-block checksum
   with the region's key_prefix (ntsc_, aug6_, jun26_).  _saved writes both
   keys and saves the file (0, or -1 when it cannot be written; logged both
   ways); _loaded returns the value to set girlControlMode to (0 without a
   matching entry: one player), logged; _get the stored value, 1 or 0, -1
   for none or another sum.  The game calls them from layout_action.c's
   load and save steps on those discs only. */
int ico_players_slot_saved(int slot, unsigned int sum, int mode);
int ico_players_slot_loaded(int slot, unsigned int sum);
int ico_players_slot_get(int slot, unsigned int sum);
/* New Game+ (the game's gFlagGameClear) of each save slot on the same three
   discs, whose game block has no word for it either (gflag.c gflagSave
   writes it before the story flags on the others) and whose game never sets
   it (no ending save): the port's New Game screen is their only way into a
   second playthrough.  Kept in config.toml as Players is:
     [new_game_plus] slot_N = true/false   the flag when slot N was saved
                     slot_N_sum = <uint32> that save's game-block checksum
   with the region's key_prefix (ntsc_, aug6_, jun26_).  _saved writes both
   keys and saves the file (0, or -1 when it cannot be written; logged both
   ways); _loaded returns the value to set gFlagGameClear to (0 without a
   matching entry: a first journey), logged; _get the stored value, 1 or 0,
   -1 for none or another sum.  The game calls them from layout_action.c's
   load and save steps on those discs only. */
int ico_new_game_plus_slot_saved(int slot, unsigned int sum, int on);
int ico_new_game_plus_slot_loaded(int slot, unsigned int sum);
int ico_new_game_plus_slot_get(int slot, unsigned int sum);
/* The girl's control thread on the 2001 discs (girl_act.c
   subGirlControl_<disc>) reports girlControlMode each frame; a change is
   logged once: "options: Players <1|2> on <disc id> (Yorda on the second
   controller, port 1 | Yorda led by the game)". */
void ico_players_note(int mode);
/* Developer mode: Main calls debug_Menu each tick
   (SELECT opens it), the retail build's dummy debug prints draw through the
   debug font, and debug_VariableInit may load a saved option table.
   Achievements are suspended while it is on; the trace
   records it in its header. */
int ico_opt_developer_mode(void);
void ico_opt_set_developer_mode(int on);
/* [dev] debug_option (an int, 0 when absent): read by debug_GetDebugOption
   in developer mode in place of the development build's disc-side option
   file check (common/src/debug.c).  0: the retail defaults; any other value:
   load <pref>/dev/thisIsYourDebugOption, the file the Debug Mode page's
   TRIANGLE writes. */
int ico_opt_debug_option(void);
/* [game] circle_back: 1 (the default) makes Circle an alias of
   the game menus' Triangle back action (common/src/layout_action.c,
   layout_texture.c default_item_select, through port/ui/layout_ext.h
   lt_ext_back_buttons); 0 is the PS2's behaviour.  The Settings module hands
   the value to port/ui (lt_ext_set_circle_back) at install and on a change. */
int ico_opt_circle_back(void);
void ico_opt_set_circle_back(int on);
/* [ui] language: the language of the port's own text (the menus it adds,
   photo mode's help, the messages): "auto" (-1, the default: the community
   translation in force, else the disc's, port/ui/ui_lang.h
   ui_settings_resolve_language) or "en", "fr", "de", "it", "es", "ja",
   "ko", "zh" (0..7, port/ui/strings.h UiLang order), "ru-bobttz",
   "ru-cobra838", "pt-br" (8..10); another value is "auto", logged once.
   The game's own text is the disc's, or a community translation's
   ([game] text_language).
   ico_opt_ui_language_name gives the config value of one ("auto" for -1;
   the Settings menu writes it). */
int ico_opt_ui_language(void);
void ico_opt_set_ui_language(int lang);
const char *ico_opt_ui_language_name(int lang);
/* The names [ui] language and [game] text_language take, UiLang order
   (port/ui/strings.h: the eight tables, then the community translations
   from ICO_OPT_TEXT_LANGUAGE_FIRST, port/ui/ui_lang.c asserts both). */
#define ICO_OPT_UI_LANGUAGE_COUNT 11
#define ICO_OPT_TEXT_LANGUAGE_FIRST 8
/* [game] text_language: a community translation of the game's text
   (docs/TRANSLATING.md), the Language row's entries after the game's five
   (the European disc) or the disc's own language (every other disc):
   "" (-1, the default: none, the game's own language and pictures) or
   "ru-bobttz" (UI_LANG_RU_BOBTTZ, 8), "ru-cobra838" (UI_LANG_RU_COBRA838,
   9) or "pt-br" (UI_LANG_PT_BR, 10); any other word is "", logged once.
   One key for every disc.  It applies on a disc whose game has no language
   of its own (every disc but the European one) whenever set, and on the
   European disc while the game's language is English (port/ui/ui_lang.h
   ui_settings_text_language): the menu words and the subtitles in the
   translation, the disc's own data (the European disc's English) under
   them.  Not a pad-recording
   key: it changes what is drawn only.  ico_opt_text_language_name gives the
   config value ("" for -1). */
int ico_opt_text_language(void);
void ico_opt_set_text_language(int lang);
const char *ico_opt_text_language_name(int lang);
/* [audio] output: the
   PS2's stereo or mono choice, the game's soundOutputModeGet value (0
   stereo, 1 mono), which the memory card's system file keeps and the
   Options screen's Stereo/Mono row toggles.  "auto" (ICO_OUTPUT_AUTO, the
   default) leaves it to the game as on the PS2; "stereo" or "mono" wins
   over the card's value.  Unknown text reads as auto. */
#define ICO_OUTPUT_AUTO (-1)
#define ICO_OUTPUT_STEREO 0
#define ICO_OUTPUT_MONO 1
int ico_opt_output_mode(void);
void ico_opt_set_output_mode(int mode);
/* "auto", "stereo", "mono": the key's text */
const char *ico_opt_output_name(int mode);
/* The game's mode to set, given the game's `current` one: the explicit
   key, else the game's own value (the card's or the Options row's, or
   `current` the first time, which is then recorded as the game's).
   ui_settings_install and the Settings row apply it with soundOutputModeSet
   when it differs from current. */
int ico_opt_output_resolve(int current);
/* The memory card hook (fumi/ios/mcard.c, after the system file's mode is
   set): records the card's mode as the game's own and returns the mode in
   force (the key's when explicit). */
int ico_opt_output_card(int card_mode);
/* The Options screen hook (common/src/layout_action.c, the Sound row 308;
   the pause menu opens Settings, so the game's Options screen is not
   reached in play, and Settings > Audio > Output records through
   ico_opt_output_record): records the new mode as the game's own; with an explicit key the
   key follows it and config.toml is saved at once, so the file and the
   card (which the game writes from soundOutputModeGet) never disagree. */
void ico_opt_output_toggled(int mode);
/* What ico_opt_output_toggled does to the game's state, without the key
   or the save: Settings > Audio > Output's Stereo and Mono, which set the
   key themselves and save it on leaving the page with the rest. */
void ico_opt_output_record(int mode);
/* The mode the memory card saves: the game's own (the card's or the
   Options screen's), not an explicit key's override in force; `live` (the
   game's mode now) when the game's own is not known yet. */
int ico_opt_output_game(int live);
/* [gameplay] hold_type: the game's Hold type (optionControlType), kept in
   config.toml instead of the memory card.  The key holds a choice:
   ICO_HOLD_DISC ("disc", the default: the disc's own, port/core/region.h
   hold_type_own), ICO_HOLD_HOLD ("hold", A: keep R1 held to hold Yorda's
   hand) or ICO_HOLD_TOGGLE ("toggle", B: press R1 once to take her hand,
   again to let go).  Another word reads as "disc", logged once.  Every
   version before 0.9.1 wrote "hold" into a new config.toml, and the 2001
   discs' game never read it, so a "hold" is the player's choice only with
   [gameplay] hold_type_chosen = true beside it (written with every choice
   from Options); without it "hold" reads as "disc" (the same A on the
   European, Japanese, Korean and Asian discs; the toggle the 2001 discs
   always played).  config.toml is never rewritten for this.
   ico_opt_hold_type() is the type in force, ICO_HOLD_HOLD or
   ICO_HOLD_TOGGLE, the choice resolved for the selected disc (a log line
   once for each choice and disc: "options: hold type <disc's own|hold|
   toggle> (A|B) on <disc id>").  The memory card hook (fumi/ios/mcard.c
   gameblock_read and its 2001 arms) and Settings (ui_settings_install,
   the Hold type row) copy it into optionControlType; options.c itself
   touches no game variable. */
#define ICO_HOLD_HOLD 0
#define ICO_HOLD_TOGGLE 1
#define ICO_HOLD_DISC 2
int ico_opt_hold_type(void);
/* the choice, ICO_HOLD_DISC, ICO_HOLD_HOLD or ICO_HOLD_TOGGLE */
int ico_opt_hold_choice(void);
/* sets the choice (another value reads as ICO_HOLD_DISC) for this run */
void ico_opt_set_hold_choice(int choice);
/* the explicit type: 0 sets ICO_HOLD_HOLD, anything else ICO_HOLD_TOGGLE */
void ico_opt_set_hold_type(int type);
/* the key's word of a choice: "hold", "toggle" or "disc" */
const char *ico_opt_hold_type_name(int choice);
/* Writes the run's choice into [gameplay] hold_type and hold_type_chosen
   (true) without saving the file: 0, or -1 when it cannot be set. */
int ico_opt_hold_choice_store(void);
/* The Options screen hook (common/src/layout_action.c, the Hold type row
   318, reached only on a disc whose layout tables are not recognised): sets
   the type, writes the key and saves config.toml at once. */
void ico_opt_hold_type_toggled(int type);
/* [gameplay] zoom_type: how the zoom button (R2) zooms the camera
   (port/game/zoom_toggle.h): ICO_ZOOM_HOLD ("hold", the default on every
   disc: the game's own, zoomed in while R2 is held) or ICO_ZOOM_TOGGLE
   ("toggle": one press zooms in, the next zooms out).  Another word reads
   as hold, logged once.  A log line each time the type in force changes:
   "options: zoom type <hold|toggle>".  Not on the memory card. */
#define ICO_ZOOM_HOLD 0
#define ICO_ZOOM_TOGGLE 1
int ico_opt_zoom_type(void);
/* sets the type for this run (another value reads as ICO_ZOOM_HOLD) */
void ico_opt_set_zoom_type(int type);
/* the key's word of a type: "hold" or "toggle" */
const char *ico_opt_zoom_type_name(int type);
/* [gameplay] zoom_keep_on_cut: false (the default: the game's own, a
   cutscene's zoom snaps back to none at each shot change) or true (the zoom
   held with R2, or toggled on, stays: zoom_toggle.h ico_zoom_cut).  Changes
   only the discs with the cutscene look-around (European, Japanese, Korean,
   Asian).  The value in force is logged when it changes ("options: zoom
   kept between shots <off|on>").  1 when on. */
int ico_opt_zoom_keep_on_cut(void);
/* sets it for this run (non-zero: on) */
void ico_opt_set_zoom_keep_on_cut(int on);
/* [developer] keep_stage_settings: false (the default: every area starts with
   its own light, shadows, fog and picture settings) or true (with developer
   mode, the values changed in the Debug menu's Stage Setting tools go on in
   the next areas: port/game/stage_tool_keep.h).  The value in force is logged
   when it changes ("options: stage settings kept between areas <off|on>").
   1 when on, developer mode or not. */
int ico_opt_stage_tool_keep(void);
/* sets it for this run (non-zero: on) */
void ico_opt_set_stage_tool_keep(int on);
/* [gameplay] camera_reset: "off" (the default on every disc: the game as
   shipped) or "on" (camera_reset.h: R3 puts the look-around back on the
   boy at once).  Another word reads as off, logged once; the value in force
   is logged when it changes ("options: camera reset <off|on>").  1 when
   on. */
int ico_opt_camera_reset(void);
/* sets it for this run (non-zero: on) */
void ico_opt_set_camera_reset(int on);
/* the key's word: "on" or "off" */
const char *ico_opt_camera_reset_name(int on);
/* [gameplay] yorda_look: Look at Yorda (port/game/yorda_look.h):
   ICO_YORDA_LOOK_OFF ("off", the default on every disc: the game as
   shipped), ICO_YORDA_LOOK_HOLD ("hold": the look while L3 is held) or
   ICO_YORDA_LOOK_TOGGLE ("toggle": one press starts it, the next ends it).
   Another word reads as off, logged once; the value in force is logged
   when it changes ("options: look at yorda <off|hold|toggle>"). */
#define ICO_YORDA_LOOK_OFF 0
#define ICO_YORDA_LOOK_HOLD 1
#define ICO_YORDA_LOOK_TOGGLE 2
int ico_opt_yorda_look(void);
/* sets it for this run (another value reads as ICO_YORDA_LOOK_OFF) */
void ico_opt_set_yorda_look(int type);
/* the key's word: "off", "hold" or "toggle" */
const char *ico_opt_yorda_look_name(int type);
/* [input] button_pictures: whose button pictures the menus, the prompts,
   photo mode and the touch screen draw (Options > Controls > Button
   pictures; port/ui/settings_pads.c resolves it once a frame).  "auto"
   (ICO_BUTTON_PICTURES_AUTO, the default: the controller pressed last,
   port/input/input.h ico_input_last_pad_kind; Auto chooses PlayStation,
   Xbox, Nintendo, GameCube, Sideways Joy-Con, Stadia, Amazon Luna,
   PlayStation 4 / 5 or NVIDIA SHIELD only), "playstation" (the
   disc's own pictures), "xbox", "nintendo" (Switch, Wii U),
   "wii_classic", "gamecube", "joycon" (one Joy-Con held sideways),
   "ouya", "dreamcast", "first_xbox" (the first Xbox's controller),
   "psp_vita", "wii_remote" (a Wii Remote with a Nunchuk),
   "wii_classic_pro" (the Wii Classic Controller Pro), "n64" (the Nintendo
   64 controller), "xbox_one" (the Xbox One and Series controllers),
   "stadia" (the Stadia controller), "luna" (the Amazon Luna controller),
   "fire" (the Amazon Fire game controller), "ps4" (PlayStation 4 and 5
   pads: the touchpad on Select) or "shield" (the NVIDIA SHIELD
   controller).  The
   numbers 0..18 are port/ui/pad_glyphs.h's IcoPadGlyphStyle.  Another word reads as auto,
   logged once.  Not a pad-recording key: it changes what is drawn only.
   A set the build cannot draw whole reads as auto too (settings_pads.c,
   which can ask the pictures; this file cannot). */
#define ICO_BUTTON_PICTURES_AUTO (-1)
#define ICO_BUTTON_PICTURES_PLAYSTATION 0
#define ICO_BUTTON_PICTURES_XBOX 1
#define ICO_BUTTON_PICTURES_NINTENDO 2
#define ICO_BUTTON_PICTURES_WII_CLASSIC 3
#define ICO_BUTTON_PICTURES_GAMECUBE 4
#define ICO_BUTTON_PICTURES_JOYCON 5
#define ICO_BUTTON_PICTURES_OUYA 6
#define ICO_BUTTON_PICTURES_DREAMCAST 7
#define ICO_BUTTON_PICTURES_FIRST_XBOX 8
#define ICO_BUTTON_PICTURES_PSP_VITA 9
#define ICO_BUTTON_PICTURES_WII_REMOTE 10
#define ICO_BUTTON_PICTURES_WII_CLASSIC_PRO 11
#define ICO_BUTTON_PICTURES_N64 12
#define ICO_BUTTON_PICTURES_XBOX_ONE 13
#define ICO_BUTTON_PICTURES_STADIA 14
#define ICO_BUTTON_PICTURES_LUNA 15
#define ICO_BUTTON_PICTURES_FIRE 16
#define ICO_BUTTON_PICTURES_PS4 17
#define ICO_BUTTON_PICTURES_SHIELD 18
#define ICO_BUTTON_PICTURES_COUNT 19
int ico_opt_button_pictures(void);
/* out of -1..18 sets auto */
void ico_opt_set_button_pictures(int choice);
/* the key's word: "auto", "playstation", "xbox", "nintendo", "wii_classic",
   "gamecube", "joycon", "ouya", "dreamcast", "first_xbox", "psp_vita",
   "wii_remote", "wii_classic_pro", "n64", "xbox_one", "stadia", "luna",
   "fire", "ps4", "shield" ("auto" for anything else) */
const char *ico_opt_button_pictures_name(int choice);
/* Writes the run's choice into [input] button_pictures without saving the
   file: 0, or -1 when it cannot be set. */
int ico_opt_button_pictures_store(void);
/* Forget the run-time values: each option is read from the config again on
   its next use (and the characters' colours, appearance.h).  The difficulty
   rows are the journey's and are kept. */
void ico_opt_reload(void);

#endif /* ICO_PORT_GAME_OPTIONS_H */
