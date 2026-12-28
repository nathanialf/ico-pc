/*
 * port/ui/settings.h
 *
 * The port's Settings menu.
 *
 * Every screen is a port layout in the layout extension (layout_ext.h),
 * drawn, navigated and faded by the game's own layout code
 * (common/src/layout_texture.c): the cursor moves on the rows' item links,
 * the selected row glows, Cross on a row with a right link opens that
 * layout, and the backdrop, fades and sounds are the game's.  The values are
 * port rows whose text is set with lt_ext_set_text from the screens' procs.
 *
 * Entry: the pause menu's Options row (294, layout 57) opens the main page
 * (its right link repointed; the game's Options screen, layout 58, is not
 * reached, its settings are on the pages), and an "Options" row (the
 * Settings menu's entry) is chained after both title menus (12 "Continue / New
 * Game", 13 "New Game"), each in a one-row port layout on the game layout's
 * link chain; the game rows around it are repointed onto it
 * (ui_settings_install):
 *   Pause 57:    294.right -> the main page; "Photo mode" under Options
 *                (a port row in a port layout chained after 57, Back 295
 *                one pitch lower while it shows)
 *   Title 12:    50.downItem -> the row; its up 50
 *   Title 13:    51.downItem -> the row; its up 51
 *   link:        57 -> photo layout; 12 and 13 -> row layout -> 11 (was 11)
 *
 * Changes apply at once through the existing setters (ico_video_set,
 * ico_opt_set_*, the live binding table, NonLinearCameraMove (the
 * European disc's language),
 * systemStatus[0] with gsResetFunc) and are written with ico_video_save /
 * ico_config_save when a screen is left.  The game's own settings
 * (Brightness, Vibration, Hold type, Film effect, Players) are its
 * variables, written by the game's saves as the Options screen left them
 * (fumi/ios/mcard.c), never into the port config; they show only from the
 * pause menu, as the Options screen did (a load sets them from the save).
 * Hold type is the exception: [gameplay] hold_type keeps it, it shows on
 * the title too, and a load does not change it.
 */
#ifndef PORT_UI_SETTINGS_H
#define PORT_UI_SETTINGS_H

/* ICO_RC_TOOLS: the release candidates' own tooling (CMake -DICO_RC_TOOLS=ON,
   which tools/package_*.sh pass for a label ending in -rc<N> alone; Gradle
   -PicoRcTools=true; docs/BUILDING.md "Release candidate tools").  0 in
   every other build, which then has none of it: today the Main row "Share
   a bug report" (settings.h ui_settings_set_share_report_handler). */
#ifndef ICO_RC_TOOLS
#define ICO_RC_TOOLS 0
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* init_layout_texture (ICO_HOST): builds the port layouts the first time
   and (re)points the game's rows at the entry rows.  Idempotent. */
void ui_settings_install(void);
/* Whether item is one of the entry rows, the title's "Quit to desktop" rows
   included (the title procs leave Cross and START on them to
   default_item_select). */
int ui_settings_entry_item(int item);
/* The title procs: masked while their own rows are (the card check). */
void ui_settings_title_mask(int masked);
/* Leaving Character Customization, the title runs unseen
   until its card check has decided, then Options opens on page
   (ui_settings_reopen_page).  TitleReturn(page) arms it, TitleReturn(-1)
   cancels; while armed every row of the title's layouts is masked and
   confirms are blocked (TitleMask, EntryItem), the logo is hidden
   (CoversTitle).  Decided: the procs' last TitleMask said the check is
   done.  ReopenPage ends the pending state. */
void ui_settings_title_return(int page /* UiSettingsPage or -1 */);
/* whether a TitleReturn is armed (tests) */
int ui_settings_title_return_pending(void);
int ui_settings_title_decided(void);
/* A Settings page opened from the title is the current layout (Extras and
   its Music page, Achievements and the remap list among them); not from
   the pause menu (port/game/title_logo.c hides the title's logo under it).
   Not the New Game screen (below): it is not a page, and the game's own
   title animation has taken the lettering away by then. */
int ui_settings_covers_title(void);

/* The New Game screen: la_vibe_select (common/src/layout_action.c)
   switches to it after the vibration choice (settings_newgame.c).  Its rows,
   one under the other: Difficulty (a stepped value: Easy, Normal, Hard, and
   Custom while a customized draft exists), Customize (opens the Customize
   pages, UI_PAGE_CUSTOMIZE, on the draft; their Back returns here with the
   cursor on Customize), a Start row, and a note for the cursor's row; up
   and down loop the three.  Mirror mode and New Game+ are Customize's rows
   (UI_OPT_NEWGAME_MIRROR, UI_OPT_NEWGAME_PLUS), for every difficulty.  Left
   and Right on Difficulty step the mode: a preset replaces the draft's rows,
   the customized draft is kept aside and comes back with Custom.  Cross on
   Difficulty moves the cursor down; Cross on Start, or START anywhere,
   confirms: the draft becomes the journey's difficulty
   (port/game/difficulty.h ico_difficulty_begin), then the run's mirror mode
   (ico_opt_set_mirror) and New Game+ (gFlagGameClear) are set from
   Customize's two choices and la_host_new_game_go called (gflagOn(382),
   what the vibration screen did).  Triangle goes back to the vibration
   screen (layout 9).  Enter returns the screen's layout with the cursor on
   Difficulty, the draft at Normal (a cleared save's own rows when
   gFlagGameClear is set and that save's record is in force), Mirror mode
   Off, New Game+ On from a finished save and Off otherwise, and the run's
   mirror value reset (ico_opt_mirror_reset), -1 when the menu is not built
   (the caller then starts the game as the original did). */
int ui_new_game_screen_enter(void);
int ui_new_game_screen_layout(void);
/* the Start row's item (tests) */
int ui_new_game_screen_start(void);
/* the Difficulty row's item (its value row and two arrows follow it) and
   the Customize row's (tests) */
int ui_new_game_screen_difficulty(void);
int ui_new_game_screen_customize(void);
/* the draft the screen and the Customize pages show and edit (tests) */
struct IcoDifficulty;
const struct IcoDifficulty *ui_new_game_screen_draft(void);

/* "Quit to desktop": a port row under the title's Options row (layouts 12 and 13, in the same
   chained entry layout) whose Cross opens a confirmation screen, "Quit to
   desktop?" with Yes and No (the cursor on No).  Cross on Yes writes what
   the Settings menu has not saved yet (ui_settings_save) and calls the quit
   handler once; Cross on No, Triangle or Circle return to the title with
   the cursor on the row.  The window build's handler (ui_host.c) posts
   SDL_EVENT_QUIT, so the program ends through the path closing the window
   takes (ico_window_pump returns 0, main returns, the atexit handlers flush
   the achievements, stop the audio and close the window).  Without a
   handler (the headless build) the request calls exit(0), which runs the
   same atexit handlers.  NULL restores that. */
void ui_settings_set_quit_handler(void (*fn)(void));
/* the handler set (NULL none): the window wraps it to note the title's
   Quit to desktop for the exit's log line (port/platform/exit_bus.h) */
void (*ui_settings_quit_handler(void))(void);
/* The Window mode row shows, and steps from, fn's answer (an ICO_WINDOW_*
   value: windowed, borderless or fullscreen) instead of the option when one
   is installed; the window host installs it so the row follows Alt+Enter and
   the window manager.  NULL removes it (headless, tests). */
void ui_settings_set_window_mode_query(int (*fn)(void));
/* on 1: the Window mode row cannot be stepped (it still shows the query's
   answer): the window host sets it where the video driver has no window
   manager and the game's window is the display (issue 253).  0, the
   default, steps as ever. */
void ui_settings_set_window_mode_fixed(int on);
/* The Anti-aliasing row's list: the RdAntiAlias values (a bit each, as
   rd_aa_supported_mask) the row steps through.  Without a query the
   renderer's own answer (a build without it: Off and the supersampling
   values). */
void ui_settings_set_aa_mask_query(unsigned (*fn)(void));
/* Whether the renderer has switched MSAA off (rd_aa_msaa_blocked: no way of
   reading the multisampled depth works on this device); the row then shows
   the stored value with " (off: not available)".  Without a query the
   renderer's own answer (no renderer: never). */
void ui_settings_set_aa_blocked_query(int (*fn)(void));
/* Whether FSR 3.1 can run (rd_upscale_temporal_supported): the Upscaling row
   steps to FSR 3.1 only when fn says so (nonzero), and a saved FSR 3.1 the
   device cannot run reads "FSR 3.1 (off: not available)" and is drawn as Off.
   Without a query the renderer's own answer (no renderer: never). */
void ui_settings_set_temporal_query(int (*fn)(void));
/* Display > Texture pack reads fn (texpack_count, the replacements
   found at start) to tell an installed pack from none ("None installed",
   the row then does not step); NULL, or none installed, is none. */
void ui_settings_set_texture_pack_count(int (*fn)(void));
/* Likewise the number of replacement models found (modelpack_count): the
   Model pack row reads "None installed" and does not step while it is 0 or
   no hook is set. */
void ui_settings_set_model_pack_count(int (*fn)(void));
/* The package label (v0.7.1, v0.7.1-rc1), shown small in the top-right
   corner of the Options menu's main page; NULL or "" (a development build)
   shows nothing.  Copied (31 bytes at most); read when the pages are built
   (ui_settings_install), so it is set before. */
void ui_settings_set_version(const char *label);
/* the Main page's version row, -1 when none (tests) */
int ui_settings_version_row(void);

/* Settings > Controls shows its Touch screen row (the link to the
   UI_PAGE_TOUCH page: Touch controls, Touch size, Touch opacity, Edit
   layout, Snap to grid, Grid size, Reset layout, Reset all layouts) only
   while fn reports a touch screen (input_sdl.h ico_input_sdl_touch_present);
   NULL, or 0, hides it. */
void ui_settings_set_touch_query(int (*fn)(void));
/* Settings > Controls shows its Light bar row only while fn reports a pad
   with an RGB light (input_sdl.h ico_input_sdl_light_present); NULL, or 0,
   hides it (settings_light.c) */
void ui_settings_set_light_query(int (*fn)(void));

/* Settings > Controls shows its Trigger stages row ([input]
   trigger_stages) only while fn reports a pad with a trigger on an axis
   (input_sdl.h ico_input_sdl_axis_trigger_present, served by pad_caps.h);
   NULL, or 0, hides it.  A hidden row keeps its saved value
   (settings_stages.c). */
void ui_settings_set_trigger_stages_query(int (*fn)(void));

/* Settings > Controls > Touch screen > Edit layout (the touch layout
   editor, port/input/touch_edit.h): the device layer's editor and its
   hooks. editor() the one IcoTouchEditor (NULL before init); begin()
   cancels the mapper's fingers and starts editing the posture the phone is
   in; end(keep) stops, keep copying the work into the live edits; rule()
   the live layout's ICO_TOUCH_RULE_*; layout() the layout the overlay is
   drawn from now (the preview while editing). NULL, or no host, locks the
   Edit layout row. */
struct IcoTouchEditor;
struct IcoTouchLayout;

typedef struct UiTouchEditHost {
    struct IcoTouchEditor *(*editor)(void);
    void (*begin)(void);
    void (*end)(int keep);
    int (*rule)(void);
    const struct IcoTouchLayout *(*layout)(void);
} UiTouchEditHost;

void ui_settings_set_touch_edit_host(const UiTouchEditHost *h);
/* The host installed, every hook set and editor() not NULL: 1 and *out
   filled, else 0 (touch_edit_ui.c, tests). */
int ui_settings_touch_edit_host(UiTouchEditHost *out);
/* The live edits changed outside the pages' steps (the Edit layout page's
   Done): ui_settings_save writes them (ico_input_write_touch_edits) with
   the rest. */
void ui_settings_touch_dirty(void);

/* The Android build's title Quit row and its confirmation
   read "Quit game" / "Quit the game?" while fn returns 1 (the phone's app is
   not a desktop program); no hook, or 0, keeps "Quit to desktop".  Asked
   when the menu is built, and again when fn is installed afterwards. */
void ui_settings_set_quit_is_game(int (*fn)(void));

/* Settings > Graphics driver (Android).  The page and its
   link on the main page (after Effects) exist only while a host is installed
   (ui_settings_set_gpu_driver_host); port/ui knows nothing of the platform, the
   host (window_host.c) answers for it.  Indices run 0..count()-1 over the
   installed drivers, sorted as the host likes; -1 means the phone's own
   (built-in) driver.  Every pointer must be set.  The strings returned stay
   valid until the next call into the host. */
#define UI_GPU_INSTALL_PENDING 0       /* the file picker or the copy is still running */
#define UI_GPU_INSTALL_ADDED 1         /* a driver was installed (count() grew) */
#define UI_GPU_INSTALL_BAD 2           /* the file was read and is not a usable driver package */
#define UI_GPU_INSTALL_CANCELLED 3     /* the picker was dismissed; the page says nothing */
#define UI_GPU_INSTALL_NOSPACE 4       /* the device ran out of space */
#define UI_GPU_INSTALL_NO_PICKER 5     /* the file picker could not be opened */
#define UI_GPU_INSTALL_NO_PICKER_APP 6 /* no app on the device can choose a file */
#define UI_GPU_INSTALL_UNREADABLE 7    /* the chosen file could not be opened or copied */
#define UI_GPU_INSTALL_PAGES                                                                       \
    8 /* the package is not built for this phone's memory pages
                                          (installWhy has the sentence) */

typedef struct UiGpuDriverHost {
    int (*count)(void);         /* drivers installed */
    const char *(*name)(int i); /* display name of driver i */
    int (*selected)(void);      /* index chosen for the next start, -1 built-in */
    void (*select)(int i);      /* choose i (-1 built-in) for the next start; the host
                                        stores it (config key), the page marks the config
                                        dirty so it is written on leaving */
    int (*lastFailed)(int i);   /* nonzero: driver i did not start at the last start */
    int (*adreno)(void);        /* nonzero: the GPU is an Adreno (Add a driver shows) */
    int (*installBegin)(void);  /* open the picker; 0 started, -1 could not start */
    int (*installPoll)(void);   /* UI_GPU_INSTALL_*; called every frame while pending */
    void (*remove)(int i);      /* delete driver i (the page then selects built-in) */
    /* the driver zips waiting in the game's drivers folder (the way in when
       the picker does not open): how many, the name of file i, and start
       adding file i (0 started, -1 could not start); the same installPoll
       answers */
    int (*fileCount)(void);
    const char *(*fileName)(int i);
    int (*installFileBegin)(int i);
    /* the drivers folder's path as the player finds it in a file manager
       ("Android/data/com.defnf.icopc/files/drivers"); named by the popups
       and notes that send the player to it. May be NULL (a plain "drivers"
       then). */
    const char *(*folderPath)(void);
    /* nonzero: the previous start lost the graphics device on the phone's
       own Qualcomm driver (the Graphics driver row's note then names the
       driver package route). May be NULL (0). */
    int (*lostOnStock)(void);
    /* the words for driver i (-1 the phone's own) as its last start saw it:
       "Qualcomm's driver 512.676.1, Vulkan 1.3", "Turnip, Mesa 25.3.0,
       Vulkan 1.4", or that it has not been started yet.  The page puts the
       chosen driver's line at the head of its note.  May be NULL, and may
       return NULL or "" (nothing to say). English: the driver's names are. */
    const char *(*info)(int i);
    /* the sentence for the last UI_GPU_INSTALL_PAGES, shown in the popup.
       May be NULL. */
    const char *(*installWhy)(void);
} UiGpuDriverHost;

/* NULL (or never called) hides the link and the page. The struct is copied. */
void ui_settings_set_gpu_driver_host(const UiGpuDriverHost *host);
/* Settings > Graphics (the page after Effects on the main page): the
   renderers this build links, as the names the config key [video] backend
   takes ("vulkan", "opengl", "d3d12", "d3d11", "opengles"), in the order the Graphics
   API row steps them after Automatic.  At most 8 are kept; the strings must
   outlive the menu (the renderer's own names do).  The page and its link
   show only with two or more names; NULL or a count under two hides them.
   The row stores the choice in the config (written on leaving the page) and
   the window reads it at the next start. */
void ui_settings_set_backend_names(const char *const *names, int count);
/* Settings > Graphics > Graphics card: the suitable graphics cards of the
   renderer running (port/rhi/rhi.h rhi_adapter_list), by the names the
   config key [video] adapter takes, in the order the row steps them after
   Automatic; current is the card running, automatic the card Automatic
   picks (NULL when not known: Apply then shows only for a listed name
   other than current).  At most 8 are kept, copied; the window installs
   them after the renderer starts and after every switch
   (window_switch.c).  The row shows only with two or more; the Graphics
   link shows with two or more renderers or two or more cards. */
void ui_settings_set_adapter_names(const char *const *names, int count, const char *current,
                                   const char *automatic);
/* Settings > Graphics > Apply: the renderer switched now, in the game, by
   the window (port/platform/window_switch.c), which installs this host.
   running() names the renderer running, as the backend names above, and
   runningAdapter() (may be NULL) the card it runs on, as the card names;
   switchBegin(name, adapter, why) asks for a switch to name on the card
   adapter ("" Automatic; why: UI_GFX_WHY_*) and
   answers with a UI_GFX_SWITCH_*: PENDING when it runs later (switchPoll
   then answers, every frame, until it is no longer PENDING), else what
   came of it at once; kept() is the player's Keep (the window logs it);
   switchSeconds() (may be NULL: 0) how long the last switch Apply asked
   for took, in seconds (the device's start and its shaders);
   automatic() (may be NULL) names the renderer Automatic started this run
   (its fallback after a renderer that did not start, or the restart's),
   NULL when that is Vulkan or the player chose the renderer at the start.
   FAILED means name did not start and the renderer that ran before is
   back; REFUSED that nothing was tried.  The Apply row shows while the
   Graphics API row's value is not the renderer running (Automatic counts
   as automatic()'s, else "vulkan") or the Graphics card row's value is a
   listed card other than the one running (Automatic counts as the card
   Automatic picks); Apply then turns the page into a 10 s
   countdown with Keep and Revert: Keep writes the choice, Revert, Circle
   or the end of the countdown switch back.  After a switch that took
   longer than UI_GFX_KEEP_LONG_SWITCH_SECONDS the countdown waits for the
   player's first button on the page (a player who waited minutes for the
   shaders may not be watching; a picture that never came still goes back
   once any button is pressed), and its note says so.  From Apply until Keep the
   config holds the value the page found (every save writes that one, the
   row shows the choice), and so does it after a FAILED Apply.  NULL (or
   never called) hides Apply; the struct is copied. */
#define UI_GFX_SWITCH_DONE 0
#define UI_GFX_SWITCH_PENDING 1
#define UI_GFX_SWITCH_FAILED (-1)
#define UI_GFX_SWITCH_REFUSED (-2)
#define UI_GFX_WHY_APPLY 0   /* the Apply row */
#define UI_GFX_WHY_REVERT 1  /* Revert or Circle in the countdown */
#define UI_GFX_WHY_TIMEOUT 2 /* the countdown ran out */
/* the countdown, in seconds of ui_settings_vsync's calls */
#define UI_GFX_KEEP_SECONDS 10
/* a switch longer than this (UiGraphicsHost.switchSeconds) starts the
   countdown at the player's first button, not at once */
#define UI_GFX_KEEP_LONG_SWITCH_SECONDS 10

typedef struct UiGraphicsHost {
    const char *(*running)(void);
    int (*switchBegin)(const char *name, const char *adapter, int why);
    int (*switchPoll)(void);
    void (*kept)(void);
    const char *(*automatic)(void);
    const char *(*runningAdapter)(void);
    double (*switchSeconds)(void);
    /* (may be NULL: 0) 1 when the renderer running draws with the
       processor (a software renderer, issue 243): the Graphics API row
       says so beside it (UI_STR_VAL_GRAPHICS_SOFTWARE) */
    int (*software)(void);
    /* (may be NULL: no row) shows the start's notice for that again
       (port/ui/soft_notice.h, the body for the cause found on this
       system): the Graphics page's "Why is the game slow?" row
       (UI_OPT_GRAPHICS_SOFT_WHY), shown while software() is 1 */
    void (*softNotice)(void);
    /* (may be NULL: 0) 1 on a system where a start may miss the graphics
       chip (ChromeOS's Linux) and this one draws with it: the Graphics API
       row's note says so (UI_STR_GRAPHICS_API_CHIP_NOTE) */
    int (*chipDraws)(void);
} UiGraphicsHost;

void ui_settings_set_graphics_host(const UiGraphicsHost *host);
/* An rc build's remote (port/platform/window_remote.c, graphics-api): what
   is a renderer's config name (the Graphics API row's value set to it,
   then Apply, as the player's Right and Cross), "keep" or "revert" (the
   countdown's rows).  0 taken, -1 refused; why gets the words either way.
   ui_settings_graphics_remote_state: UI_GFX_SWITCH_PENDING while the switch
   (or the switch back) runs, DONE while the countdown waits for Keep or
   Revert, FAILED when nothing is under way (after Keep, Revert, or a
   switch that did not start). */
int ui_settings_graphics_remote(const char *what, char *why, unsigned n);
int ui_settings_graphics_remote_state(void);
/* Android's switch by a restart (port/platform/gfx_trial.h).
   ui_settings_graphics_trial_values: while Apply's switch or the countdown
   is under way, the Graphics API row's value on trial and the one the page
   found ([video] backend until Keep) into value and entry (n bytes each):
   1; 0 when nothing is under way.
   ui_settings_graphics_trial_resume: after the restart onto want, the page
   in the countdown as if its own Apply had switched from prev: Keep writes
   value, Revert and the countdown's end ask the host for prev; the
   countdown waits for the first button or tap (secs, the restart's time,
   is past UI_GFX_KEEP_LONG_SWITCH_SECONDS); a line. */
int ui_settings_graphics_trial_values(char *value, char *entry, unsigned n);
void ui_settings_graphics_trial_resume(const char *prev, const char *want, const char *value,
                                       const char *entry, double secs);
/* The trial start at the title: whether the title's menu is up (the title's
   stage, nothing loading, faded in, the card check decided, a title menu
   layout current: lt_switch_layout works only then);
   ui_settings_graphics_open_page opens Options on the Graphics page over
   it (ui_settings_reopen_page, then the switch; the layout or -1; a line);
   ui_settings_graphics_countdown_waiting: 1 while the keep countdown waits
   for the first button or tap, 2 while it counts, 0 without one. */
int ui_settings_graphics_title_menu_up(void);
int ui_settings_graphics_open_page(void);
int ui_settings_graphics_countdown_waiting(void);
/* One vsync passed (ui_host.c ui_host_vsync, at the popups' rate,
   popup.h): the Apply countdown, and a switch the page waits for. */
void ui_settings_vsync(void);
/* Settings > Extras > Add to Steam (desktop only): fn adds the program to
   the player's Steam library and returns one of UI_STEAM_*; the menu
   answers with a popup. NULL (or never called) hides the row; Android never
   sets it. */
#define UI_STEAM_ADDED 0     /* added */
#define UI_STEAM_EXISTS 1    /* it was in the library already */
#define UI_STEAM_RUNNING 2   /* Steam runs: nothing was changed */
#define UI_STEAM_NOT_FOUND 3 /* no Steam on this computer */
#define UI_STEAM_NO_USER 4   /* no Steam account to add it to */
#define UI_STEAM_FAILED 5    /* the shortcut list could not be changed */
void ui_settings_set_steam_handler(int (*fn)(void));
/* Settings > Extras > Add to the applications menu (Linux only): fn writes
   the game's desktop entry and icon into the player's data folder
   (port/platform/desktop_entry.h) and returns UI_DESKTOP_DONE or
   UI_DESKTOP_FAILED; the menu answers with a popup. NULL (or never called)
   hides the row; no other platform sets it. */
#define UI_DESKTOP_DONE 0   /* the entry and the icon are written */
#define UI_DESKTOP_FAILED 1 /* they could not be written */
void ui_settings_set_desktop_handler(int (*fn)(void));
/* Settings > Extras > Export textures (the title only): every picture on the
   disc saved under its PCSX2 name into the dumps folder, a job the host runs
   in the background (window_host.c over port/render/texpack_export.h; the
   UI knows nothing of it).  begin() starts it: 0 started, -1 not (the menu
   shows the failed popup at once); poll() fills *out and returns its state,
   called by the row every frame and by ui_settings_vsync while an export the
   menu started has not ended, so its end popup comes on any screen;
   cancel() asks a running one to stop.  dir is the folder as the player
   reads it ("textures/SCES-50760/dumps"), for the popups.  NULL (or never
   called) hides the row (the headless build, tests); every pointer must be
   set; the struct is copied. */
#define UI_TEXEXPORT_IDLE 0    /* none since the start */
#define UI_TEXEXPORT_RUNNING 1 /* walking the disc */
#define UI_TEXEXPORT_DONE 2    /* went through every picture */
#define UI_TEXEXPORT_STOPPED 3 /* cancel() stopped it */
#define UI_TEXEXPORT_FAILED 4  /* the disc could not be read or nothing could be written */

typedef struct UiTextureExportStatus {
    int state;   /* UI_TEXEXPORT_* */
    int done;    /* pictures handled */
    int total;   /* pictures expected (0 until the disc's index is read) */
    int written; /* files written */
    char dir[96];
} UiTextureExportStatus;

typedef struct UiTextureExportHost {
    int (*begin)(void);
    int (*poll)(UiTextureExportStatus *out);
    void (*cancel)(void);
} UiTextureExportHost;

void ui_settings_set_texture_export_host(const UiTextureExportHost *host);

/* Settings > Extras > Back up your data and Restore from a backup (the
   title only): the player's memory card, save states, settings and
   achievements in one zip the player picks a place for, and such a zip put
   back, a job the host runs (port/platform/backup_host.c over backup.h; the
   UI knows nothing of files).  begin(job) asks for the system's file
   dialog: 0 asked (every end, the dialog closed too, comes through poll),
   -1 not (one is under way).  poll() fills *out and returns its state,
   called by the rows every frame and by ui_settings_vsync, so the end
   popup comes on any screen.  proceed() restores the backup shown (state
   ASK); cancel() drops it.  pump() is called once a vsync by
   ui_settings_vsync, outside the game's threads (the window's per-vsync
   step): the host opens the dialog there, starts its work and ends the
   run.  A restore that is DONE has unpacked the backup
   beside the data: the host ends the run a few seconds later and the next
   start puts it in place (restarts 1: the program starts itself again;
   0: the player starts it again).  NULL (or never set) hides both rows (the
   headless build, iOS, tests); every pointer must be set; the struct is
   copied. */
#define UI_BACKUP_JOB_SAVE 0
#define UI_BACKUP_JOB_RESTORE 1

#define UI_BACKUP_IDLE 0      /* none since the start */
#define UI_BACKUP_CHOOSING 1  /* the file dialog is open */
#define UI_BACKUP_WORKING 2   /* writing the zip, reading it, or unpacking it */
#define UI_BACKUP_ASK 3       /* restore: the backup was read; restore it? (proceed/cancel) */
#define UI_BACKUP_DONE 4      /* written; or restore: unpacked, the run ends */
#define UI_BACKUP_FAILED 5    /* why says why */
#define UI_BACKUP_CANCELLED 6 /* the dialog was closed without a file, or cancel() */

/* why a job FAILED: the popup's reason */
#define UI_BACKUP_WHY_NONE 0
#define UI_BACKUP_WHY_BUSY 1       /* the memory card or a save state is being written */
#define UI_BACKUP_WHY_NOTHING 2    /* nothing to back up yet */
#define UI_BACKUP_WHY_WRITE 3      /* the file or the unpacked data could not be written */
#define UI_BACKUP_WHY_READ 4       /* the file could not be read */
#define UI_BACKUP_WHY_NOT_BACKUP 5 /* not a backup this game made */
#define UI_BACKUP_WHY_NEWER 6      /* made by a newer version in a form this one cannot read */
#define UI_BACKUP_WHY_DAMAGED 7    /* the file is damaged */
#define UI_BACKUP_WHY_UNSAFE 8     /* it holds files outside the game's own folders */
#define UI_BACKUP_WHY_TOO_BIG 9    /* past the size a backup keeps */
#define UI_BACKUP_WHY_NO_DIALOG 10 /* no file dialog could open */
#define UI_BACKUP_WHY_NO_SPACE 11  /* the device has too little free space */

typedef struct UiBackupStatus {
    int job;          /* UI_BACKUP_JOB_* */
    int state;        /* UI_BACKUP_* */
    int done;         /* files handled */
    int total;        /* files to handle (0 until known) */
    int why;          /* UI_BACKUP_WHY_* when FAILED */
    int restarts;     /* a restore DONE: the program starts itself again (else it closes) */
    int otherDisc;    /* ASK: made while another disc was played */
    char name[96];    /* the file's name */
    char version[32]; /* ASK: the version that made it */
    char date[32];    /* ASK: when, in local time */
    char discs[96];   /* ASK: its discs' serials, ", " between */
} UiBackupStatus;

typedef struct UiBackupHost {
    int (*begin)(int job);
    int (*poll)(UiBackupStatus *out);
    void (*proceed)(void);
    void (*cancel)(void);
    void (*pump)(void);
} UiBackupHost;

void ui_settings_set_backup_host(const UiBackupHost *host);

/* The Save states page's host (v0.9.6 contract, ui_states_host.h; the UI
 * knows nothing of files or memory: port/game/state_host.c behind
 * main_host.c).  NULL (or never set) hides the pause row and the Extras
 * link (the headless build, tests).  The struct is copied. */

#define UI_STATES_SLOTS 4

typedef struct UiStateSlotInfo {
    int present;              /* a state exists */
    int loadable;             /* it would load now */
    int refusal_str;          /* UI_STR_* naming why not (when !loadable), or what a load
                                 will do (loadable: it continues from its checkpoint); 0 none */
    unsigned int play_frames; /* for ui__settings_play_time */
    int stage_no;             /* for ui__settings_area_name */
    long long saved_at;       /* time(NULL) */
    char png_path[260];       /* "" when none */
    int replaced;             /* the state the Quick save shortcut replaced here is kept
                                 (slot 1 alone): Bring back is offered */
} UiStateSlotInfo;

#define UI_STATES_ACT_SAVE 0
#define UI_STATES_ACT_LOAD 1
#define UI_STATES_ACT_DELETE 2
#define UI_STATES_ACT_BACK 3 /* the state the shortcut replaced back in the slot */

typedef struct UiStatesHost {
    /* fills out[0..UI_STATES_SLOTS-1] */
    void (*list)(UiStateSlotInfo out[UI_STATES_SLOTS]);
    /* asks for the action on slot 1..4; 0 accepted (the result comes later
       as a popup from the host side), -1 refused at once (the menu shows
       the refusal popup with refusal_str) */
    int (*request)(int action, int slot, int *refusal_str);
    /* 1 when saves are allowed from here (the pause menu; 0 on the title) */
    int (*can_save)(void);
    /* the page closed, however it was left: once for each time it opened
       (NULL: not told) */
    void (*closed)(void);
} UiStatesHost;

void ui_settings_set_states_host(const UiStatesHost *host);

/* The page's slot pictures: load(png path, &w, &h) reads the PNG and makes
   the texture (an RdTex id, 0 on failure; w and h its real size), destroy(id)
   releases it.  The default is the renderer's (texpack_load_png and
   rd_create_texture; none without ICO_RD, so the pictures stay empty);
   tests set fakes, NULL puts the default back. */
typedef struct UiStatesTexFuncs {
    unsigned int (*load)(const char *png_path, int *w, int *h);
    void (*destroy)(unsigned int tex);
} UiStatesTexFuncs;

void ui_settings_set_states_tex_funcs(const UiStatesTexFuncs *funcs);
/* The rows of a slot's card (tests): out = {picture, label, action word,
   arrow left, arrow right, area and play time, date, status line}; the
   status line is shared by the four.  Returns 8, or 0 when the page is not
   built (no host at the build) or slot is outside 0..UI_STATES_SLOTS-1. */
int ui_settings_states_card(int slot, int out[8]);
/* The pause menu's Save states row, -1 when not built (tests) */
int ui_settings_states_row(void);
/* The Continue screen's Save states prompt: its layout (no cursor; rows
   first .. last, the Square glyph and the words), chained after the file
   select by the install, -1 when not built (tests) */
int ui_settings_states_prompt_layout(void);
/* After a load: the menu closes its page and puts the cursor on the pause
   menu's Save states row (the restored game is on the pause layout). */
void ui_settings_sync_after_state_load(void);
/* After a load, before ui_settings_sync_after_state_load (state_host.c
   perform_load, never on the checkpoint's way): the state loads under this
   run's settings, so what the restore put back of the game's own settings
   is set to this run's again, each change logged ("settings: after the
   load ..."): the hold type (optionControlType, as the Hold type row sets
   it), the game's language on a disc that has one (as the Language row
   sets it), and the Debug menu closed (debug.c debug_Menu_off) when
   developer mode is off now and saved_keys (the state header's keys text,
   sim_keys.h) say it was on; then also the run marked as one that used the
   Debug menu and the bound debug switches put back
   (ico_variants_developer_state_loaded).  What changed: UI_REAPPLY_* bits. */
#define UI_REAPPLY_HOLD_TYPE 1
#define UI_REAPPLY_LANGUAGE 2
#define UI_REAPPLY_DEBUG_MENU 4
int ui_settings_reapply_after_state_load(const char *saved_keys);
/* A state continued from its checkpoint instead (the stage is changing): in
   play as after a load, from the title the page closes on the game's empty
   layout. */
void ui_settings_sync_after_state_checkpoint(void);
/* The Save states page's shortcut (Remap controls' Save states page row,
   F6 by default; window_host.c shortcut_dispatch): startOpensPause is
   mouse_look.h ico_start_opens_pause's answer.
   In play the press is latched and 1 returned: the window then taps Start
   (the pause menu opens) and the menu opens the page once its fade-in is
   done; on the pause menu the page opens the same way; on the Save states
   page (from the pause menu or Extras) the page closes into the game, as
   the pause menu's Back does.  A latch not taken within 60 frames is
   dropped.  Ignored (0, a "shortcut: Save states page ignored: <why>"
   line): without the page's host, in photo mode, on the title, where the
   game cannot pause, and anywhere else. */
int ui_settings_states_key(int startOpensPause);
/* The Achievements page's shortcut (the key delivery's call,
   settings_pause_rows.c), as the Save states page's: startOpensPause is
   ico_start_opens_pause's answer.  In play the press is latched and 1
   returned: the caller taps Start and the pause menu opens the page once
   its fade-in is done; on the pause menu the page opens at its next tick;
   on the Achievements page it closes the page into the game.  A latch not
   taken within 60 frames is dropped.  Ignored (0, a "shortcut: Achievements
   page ignored: <why>" line): before the menus are built, in photo mode, on
   the title, where the game cannot pause, and anywhere else (another
   Options page included).  Back on a page opened from the pause menu (its
   row or the shortcut) returns to the pause menu's Achievements row. */
int ui_settings_achievements_key(int startOpensPause);
/* The pause menu's Achievements row, -1 before the build (tests) */
int ui_settings_achievements_row(void);
/* Why no shortcut may act now (the key delivery asks first), NULL when one
   may: Remap controls waiting for a press or in the ticks after one, the
   touch layout editor open, the game's Button configuration screen shown. */
const char *ui_settings_shortcut_blocked(void);
/* Main > Save a picture for a bug report (always shown, directly above
   Developer mode: a player's row, no developer mode needed): fn arms the host's frame dump (window_host.c frame_dump: the
   picture, the frame's rd dump and the log in a zip in the dumps folder,
   as F12 makes) to run 3 seconds later, time to leave the menu; the menu
   answers with a popup that says so.  NULL (or never called) hides the
   row (the headless build, tests). */
void ui_settings_set_frame_dump_handler(void (*fn)(void));
/* Main > Share a bug report, in an rc build alone (ICO_RC_TOOLS above; a
   release has no such row, string or host code), on Android alone, directly
   below Save a picture for a bug report: fn hands the newest report files
   (the log, the run before's, the newest dump zip and presented picture,
   the newest report zip: share_report.h) to the system's share menu
   (window_host.c share_report_arm, host_android.c ico_android_share_files).
   NULL (or never called) hides the row.  With ICO_RC_TOOLS 0 the call keeps
   nothing (the rc_tools_off check in settings_extra_test). */
void ui_settings_set_share_report_handler(void (*fn)(void));
/* Main > Disc: fn answers whether a disc's game data (its archive_name,
   port/core/region.h) is there (port/platform/host_config.c
   ico_host_disc_archive_present); the row shows when every disc's is, and is
   asked once after each call. NULL (or never called) hides the row. */
void ui_settings_set_disc_handler(int (*fn)(const char *archive_name));
/* Settings > Extras > Models opens the layout fn returns
   (port/game/model_viewer.c's model list), or nothing when it returns -1 or
   none is set ("extras: models not available" in the log). */
void ui_settings_set_models_handler(int (*fn)(void));

/* Extras > Characters from the title runs inside the model viewer
   (port/game/model_viewer.c ico_mv_characters_*): the page's rows on the
   left, the character's model on the right, every change shown on the
   model at once.  The viewer hands Settings these calls (NULL removes
   them; then the title opens the page as the pause menu does):
     enter     Cross on Extras' Characters row from the title: the viewer
               loads Ico's model; 0, or -1 when it cannot (the page does
               not open, a log line)
     shown     the character on screen: 0 Ico, 1 Yorda; -1 while a model
               loads or the viewer leaves (the page takes no input); -2
               when the viewer is not running Characters (the page is the
               Options page: the pause menu)
     switchTo  the Switch row and L1 / R1: load the other character
     leave     Triangle or Back: to the title, which then opens Settings
               on Extras (ui_settings_reopen_page) */
typedef struct UiCharactersHost {
    int (*enter)(void);
    int (*shown)(void);
    void (*switchTo)(int character);
    void (*leave)(void);
} UiCharactersHost;

void ui_settings_set_characters_host(const UiCharactersHost *host);

/* Extras > Unused content (port/include/ico_unused.h; the program's host is
   port/game/unused_live.c's, the tests' a fake).  row is the page's row,
   0 .. 3 (ICO_UNUSED_ARENA, _CLIMB, _MOVIE, _ART):
     available  whether the running disc has the row: 1 shows it (from the
                title only); the Extras link shows while any row does
     open       Cross on the row: the row is started; the layout to switch
                to (the menu closes on it, the title's cursor kept on
                Settings), or -1 (the page stays; the host logged why)
   NULL (or never called) hides the page's link. */
typedef struct UiUnusedHost {
    int (*available)(int row);
    int (*open)(int row);
} UiUnusedHost;

void ui_settings_set_unused_host(const UiUnusedHost *host);
/* whether the Characters page is the viewer's panel now (host->shown() is
   not -2) */
int ui_settings_characters_in_viewer(void);
/* The way back from the viewer's Characters: the menu opened again
   as if from the title layout in force (current_layout_id, 12 or 13), its
   pages' cursors on the path Main > ... > page (Main on Extras, Extras on
   its Characters row); returns the page's layout to switch to, -1 when
   the menu is not built or the current layout is not a title's. */
int ui_settings_reopen_page(int page /* UiSettingsPage */);
/* the same with the page's cursor on its opt row (the credits' way back:
   Extras on Credits); a page without the row opens as reopen_page has it */
int ui_settings_reopen_row(int page /* UiSettingsPage */, int opt /* UiSettingsOpt */);
/* the quit confirmation's layout (tests) */
int ui_quit_screen_layout(void);
/* the "Yes" (yes = 1) and "No" (yes = 0) rows (tests) */
int ui_quit_screen_row(int yes);
/* the title's "Quit to desktop" row of layout 12 or 13, -1 otherwise
   (tests) */
int ui_settings_quit_row(int gameLayout);

/* Circle in the menus: every port screen (the Settings pages, the lists,
   the mirror and quit screens) takes Circle as Triangle, always; the game's
   own menus do while [game] circle_back is on (port/ui/layout_ext.h
   lt_ext_back_buttons, Settings > Controls). */

/* --- the pages, the options and the calls on them -------------------------
   Some of these are production calls (model_viewer.c, main_host.c,
   photo_ui.c, layout_action.c, ui_mouse.c use them); the ones marked
   (tests) are the tests' way in. */

typedef enum UiSettingsPage {
    UI_PAGE_MAIN = 0,
    UI_PAGE_DISPLAY,
    UI_PAGE_AUDIO,
    UI_PAGE_CONTROLS,
    UI_PAGE_GAMEPLAY,
    UI_PAGE_ACHIEVEMENTS,
    UI_PAGE_REMAP,
    UI_PAGE_EXTRAS,  /* Music, Models, Credits (from the title only), Characters */
    UI_PAGE_MUSIC,   /* Extras > Music, the music gallery (gallery.h) */
    UI_PAGE_EFFECTS, /* Effects: the game's own picture effects, On/Off */
    /* Extras > Characters, the characters' colours (port/game/
       appearance.h): nine stepped colour rows, Randomize, Reset, Back */
    UI_PAGE_CHARACTERS,
    UI_PAGE_GPU_DRIVER, /* Graphics driver (Android; main page link needs a host) */
    /* Controls > Touch screen (shown with a touch screen): the overlay's
       rows, Edit layout, Snap to grid, Grid size, the two Resets, Back */
    UI_PAGE_TOUCH,
    /* Touch screen > Edit layout: one masked row; the touch layout editor
       (touch_edit_ui.c) takes the page's input and the overlay draws it */
    UI_PAGE_TOUCH_LAYOUT,
    /* Graphics (main page, after Effects): the Graphics API row; the link
       shows only while the build has more than one renderer
       (ui_settings_set_backend_names) */
    UI_PAGE_GRAPHICS,
    /* Gameplay's two pages, their links before Gameplay's Back: Chains
       (Natural chains and the two chain rows of [variants],
       port/game/variants.h) and Cutscenes (Skip the opening and the two
       cutscene [variants] rows), each with Back.  Shadows and Combat are
       Customize's (below): rows of the New Game draft, not of the config */
    UI_PAGE_CHAINS,
    UI_PAGE_SHADOWS,
    UI_PAGE_COMBAT,
    UI_PAGE_CUTSCENES,
    /* Picture (main page, after Display): the picture's own rows
       (Anti-aliasing, Full-height picture, Texture filtering, Full pixel,
       Brightness, CRT, the texture and model packs), Back */
    UI_PAGE_PICTURE,
    /* Developer (main page, before Back): Developer mode, Dump textures,
       Dump models, the Debug menu, Back */
    UI_PAGE_DEVELOPER,
    /* Save states: the pause menu's Save states row and the Continue
       screen's Square prompt open it (both only built while a UiStatesHost
       is set before ui_settings_install): four
       cards, each a picture, "Slot N" with its action, the area and play
       time, and the date */
    UI_PAGE_STATES,
    /* Extras > Unused content (title only, the link hidden when the disc
       has none of its rows): the two test rooms, the attract movie, the
       early show title art, Back (ui_settings_set_unused_host) */
    UI_PAGE_UNUSED,
    /* Customize (the New Game screen's Customize row; its Back returns
       there): the Shadows, Combat and Rules pages' links, Back.  The four
       pages edit the New Game's draft (settings_difficulty.c): Shadows
       (Shadow speed, toughness, aggression, Peaceful shadows, Shadows never
       take Yorda, Shadows attack together, No Shadows), Combat (Automatic
       guard, Turn to face shadows, Shadows wait while Ico is down, One hit
       per swing, Shadows never dodge, Queen barrier), Rules (Time to rescue
       Yorda, Yorda trips, No hints, Knock-down limit, Knock-downs count,
       Permadeath) */
    UI_PAGE_CUSTOMIZE,
    UI_PAGE_RULES,
    /* RetroAchievements' sign-in (from Options > Achievements' account
       row; every platform): the account's page, which runs itself (settings_ra.h: its rows by the
       host's state, the fields, the character grid); no option rows of the
       other pages' kind, so ui_settings_page_rows gives none */
    UI_PAGE_RA,
    UI_PAGE_COUNT
} UiSettingsPage;

/* What a row does. */
typedef enum UiSettingsOpt {
    UI_OPT_NONE = 0,
    /* a section: Cross opens it */
    UI_OPT_LINK,
    /* Display */
    UI_OPT_PRESET,
    UI_OPT_RESOLUTION,
    UI_OPT_ASPECT,
    UI_OPT_ANTI_ALIAS, /* [video] anti_aliasing, stepped through rd_aa_supported_mask */
    UI_OPT_DOWNSAMPLE, /* [video] downsample: Off / To original size, default Off */
    UI_OPT_UPSCALE, /* [video] upscaling: Off / FSR 1.0 / FSR 3.1 (when supported), default Off */
    /* [video] upscaling_quality: Native AA / Quality / Balanced / Performance;
       shown while Upscaling is FSR 3.1 and the device runs it */
    UI_OPT_UPSCALE_QUALITY,
    /* [video] upscaling_sharpness: 0..100 in tens, default 80; shown while Upscaling is on */
    UI_OPT_UPSCALE_SHARPNESS,
    UI_OPT_WINDOW_MODE,
    UI_OPT_VSYNC,
    UI_OPT_FILTER,
    UI_OPT_FULL_HEIGHT,
    UI_OPT_FRAMERATE,    /* [video] framerate, stepped through its values */
    UI_OPT_SHOW_FPS,     /* [video] show_fps: Off/On, default Off (the Frame rate counter) */
    UI_OPT_CRT,          /* [video] crt and crt_mode in one row */
    UI_OPT_CRT_STRENGTH, /* [video] crt_strength, 0..100 % in tens */
    /* [video] gamma, brightness, contrast, saturation: 1..100, 50 the game's own
       picture, 1 a press, Square puts 50 back; outside the preset */
    UI_OPT_TONE_GAMMA,
    UI_OPT_TONE_BRIGHTNESS,
    UI_OPT_TONE_CONTRAST,
    UI_OPT_TONE_SATURATION,
    UI_OPT_TEXTURE_PACK, /* [video] texture_pack: On/Off, "None installed" without a pack */
    UI_OPT_MODEL_PACK, /* [video] model_pack: On/Off, "None installed" without a pack; title only */
    UI_OPT_BRIGHTNESS, /* the game's brightness step, systemStatus[11] 0..14 */
    UI_OPT_VIDEO_MODE,
    /* Effects ([video] effect_*; On/Off, outside the preset) */
    UI_OPT_EFFECT_GLOW,
    /* [video] effect_glow_mode: Original/Smooth, default Original; greyed under Frame
       rate Original and with Glow off; part of the Preset (Enhanced sets Smooth) */
    UI_OPT_EFFECT_GLOW_SMOOTH,
    UI_OPT_EFFECT_DEPTH_OF_FIELD,
    UI_OPT_EFFECT_SOFTENING,
    /* [video] effect_motion_blur and effect_motion_blur_mode: Off/Original/Smooth,
       default Original */
    UI_OPT_EFFECT_MOTION_BLUR,
    /* [video] effect_motion_blur_strength: 10..100 % in tens, default 100 % (the
       PS2's); shown only while Motion blur is not Off */
    UI_OPT_EFFECT_MOTION_BLUR_STRENGTH,
    UI_OPT_EFFECT_FOG,
    UI_OPT_EFFECT_CINEMATIC_BARS,
    UI_OPT_FULL_PIXEL, /* [video] full_pixel; On/Off, last Effects row, outside the preset */
    /* Audio */
    UI_OPT_VOLUME,
    UI_OPT_MUSIC,   /* [audio] music (port/audio/mix_gain.h) */
    UI_OPT_EFFECTS, /* [audio] effects */
    UI_OPT_VOICE,   /* [audio] voice: Ico's and Yorda's voices (settings_audio.h) */
    UI_OPT_OUTPUT,  /* [audio] output: Auto, Stereo, Mono (port/game/options.h) */
    UI_OPT_DEVICE,  /* [audio] device: Default or a device name (audio_host.h) */
    /* Controls */
    UI_OPT_MOUSE_SENS,
    UI_OPT_MOUSE_CAMERA, /* [input] mouse_camera, On/Off; not on Android */
    UI_OPT_MOUSE_SPEED,  /* [input] mouse_camera_speed, 0.5x to Instant; not on Android */
    UI_OPT_MOUSE_RANGE,  /* [input] mouse_full_range, Normal/Full; not on Android */
    UI_OPT_MOUSE_RETURN, /* [input] mouse_return, On/Off; not on Android */
    /* Controls > Invert camera left/right and up/down ([input]
       camera_invert_x, camera_invert_y, Off/On, default Off;
       port/input/pad_host.c): every camera input (controller, touch, mouse,
       keys), after Stick fix; shown on every disc and device (they replaced
       Invert mouse up/down in v0.12.1) */
    UI_OPT_CAMERA_INVERT_X,
    UI_OPT_CAMERA_INVERT_Y,
    /* Controls > Keyboard for player 2 ([input] keyboard_p2, Off/On, default
       Off; port/input/kb2.c): with Players 2 the keys given to Yorda under
       Remap controls (settings_kb2.h) feed her pad and leave Ico's; inside
       the stepped range (it was after it until v0.12.1: no value box, and
       Left and Right did nothing) */
    UI_OPT_KEYBOARD_P2,
    UI_OPT_CIRCLE_BACK,  /* [game] circle_back */
    UI_OPT_VIBRATION,    /* the game's iosPadActRequestEnable */
    UI_OPT_LIGHT_BAR,    /* [input] light_bar, shown with a lit pad (settings_light.h) */
    UI_OPT_HOLD_TYPE,    /* [gameplay] hold_type: A (hold) or B (toggle) */
    UI_OPT_ZOOM_TYPE,    /* [gameplay] zoom_type: Hold or Toggle (port/game/zoom_toggle.h) */
    UI_OPT_CAMERA_RESET, /* [gameplay] camera_reset: Off/On (port/game/camera_reset.h) */
    UI_OPT_YORDA_LOOK,   /* [gameplay] yorda_look: Off/Hold/Toggle (port/game/yorda_look.h) */
    /* [input] button_pictures: Auto, PlayStation, Xbox, Nintendo, Wii Classic
       Controller (settings_pads.h), after Vibration */
    UI_OPT_BUTTON_PICTURES,
    /* Controls > Trigger stages ([input] trigger_stages, Off/On, default
       Off; port/input/trigger_stages.h): each analog trigger a half pull
       and a full pull; after Button pictures, shown while a pad with an
       analog trigger is connected (ui_settings_set_trigger_stages_query,
       settings_stages.h) */
    UI_OPT_TRIGGER_STAGES,
    /* Controls > Touch screen: the touch overlay ([input] touch_*) and
       its layout edits ([touch]), shown with a touch screen */
    UI_OPT_TOUCH_MODE,    /* Off, Auto, Always */
    UI_OPT_TOUCH_SIZE,    /* Small, Medium, Large */
    UI_OPT_TOUCH_OPACITY, /* 25, 50, 75, 100 % */
    UI_OPT_TOUCH_SNAP,    /* [touch] snap: On/Off */
    UI_OPT_TOUCH_GRID,    /* [touch] grid: 2, 4 or 8 mm */
    /* Gameplay */
    UI_OPT_STICK_FIX,
    UI_OPT_YORDA,            /* the draft's Shadows never take Yorda (Customize > Shadows) */
    UI_OPT_PIT_TIME,         /* the draft's rescue time: 4 to 30 s, or Original (the disc's 15 s) */
    UI_OPT_SHADOW_SPEED,     /* the draft's Shadow speed: Slower, Original, Faster, Fastest */
    UI_OPT_SHADOWS_TOGETHER, /* the draft's Shadows attack together: no turns between them */
    UI_OPT_DOOR_FIX,         /* [gameplay] door_fix, the doorway fix */
    UI_OPT_YORDA_TRIPS,      /* the draft's Yorda trips (port/game/yorda_trip.h) */
    UI_OPT_NATURAL_CHAINS,   /* [gameplay] natural_chains (port/render/rd_chain.h) */
    UI_OPT_SKIP_OPENING,     /* [gameplay] skip_opening: the boot starts at the title */
    /* [gameplay] zoom_keep_on_cut: Off/On, Gameplay > Cutscenes; not on the
       North American disc nor the 2001 previews (settings_zoom_keep.h) */
    UI_OPT_ZOOM_KEEP,
    UI_OPT_GAME_SPEED,  /* [gameplay] game_speed: 1x to 4x (port/game/game_speed.h) */
    UI_OPT_SECOND_CARD, /* [gameplay] second_memory_card: a card in port 1 */
    UI_OPT_FILM_EFFECT, /* the game's optionScreenMode 0..4, once cleared */
    UI_OPT_PLAYERS,     /* the game's girlControlMode, 1 or 2, once cleared */
    UI_OPT_ACH_POPUPS,  /* [game] achievements, On/Off: the achievement pop-ups, on the
                              Achievements page before Back */
    /* Main */
    UI_OPT_LANGUAGE,      /* the game's language (the European disc) or the disc's own,
                             then the community translations (settings_language.h) */
    UI_OPT_MENU_LANGUAGE, /* [ui] language: the port's text, Auto or a UiLang */
    UI_OPT_DISC,          /* [game] disc: the disc the next start plays; shown only with both
                             discs' game data (ui_settings_set_disc_handler) */
    UI_OPT_DUMP_TEXTURES, /* [video] dump_textures, for pack authors (developer mode) */
    UI_OPT_DUMP_MODELS,   /* [video] dump_models, for pack makers (developer mode) */
    /* Extras > Characters, one row per IcoAppPart in its order
       (UI_OPT_CHAR_ICO_SKIN + part): Original, a palette colour or a skin
       tone ([characters], appearance.h) */
    UI_OPT_CHAR_ICO_SKIN,
    UI_OPT_CHAR_ICO_PONCHO_NAVY,
    UI_OPT_CHAR_ICO_PONCHO_PINK,
    UI_OPT_CHAR_ICO_PONCHO_LIGHT,
    UI_OPT_CHAR_ICO_PONCHO_DARK,
    UI_OPT_CHAR_ICO_TUNIC,
    UI_OPT_CHAR_ICO_SHORTS,
    UI_OPT_CHAR_YORDA_SKIN,
    UI_OPT_CHAR_YORDA_DRESS,
    /* the game variants, one row per IcoVariantId in its order
       (UI_OPT_VAR_TOUGHNESS + id), port/game/variants.h: the ten the
       journey's difficulty holds are rows of the New Game draft on Customize's
       pages (Shadow toughness, aggression, Peaceful shadows on Shadows; the
       three combat rows, One hit, Never dodge, Queen barrier on Combat; No
       hints on Rules), the others [variants] keys: the two cutscene rows on
       Gameplay > Cutscenes, the two weapon rows on Gameplay, the two chain
       rows on Gameplay > Chains */
    UI_OPT_VAR_TOUGHNESS,
    UI_OPT_VAR_ONE_HIT,
    UI_OPT_VAR_NEVER_DODGE,
    UI_OPT_VAR_AGGRESSION,
    UI_OPT_VAR_NO_HINTS,
    UI_OPT_VAR_BARRIER,
    UI_OPT_VAR_NO_LOOK,
    UI_OPT_VAR_IGNORE_CAMS,
    UI_OPT_VAR_AUTO_GUARD,
    UI_OPT_VAR_ATTACK_TURN,
    UI_OPT_VAR_SHADOWS_WAIT_DOWN,
    UI_OPT_VAR_SWORD_COLOUR,
    UI_OPT_VAR_WEAPON,
    UI_OPT_VAR_PEACEFUL,
    UI_OPT_VAR_CHAIN_SPEED,   /* Gameplay > Chains */
    UI_OPT_VAR_CHAIN_DAMPING, /* Gameplay > Chains */
    UI_OPT_DEVELOPER,
    /* actions */
    UI_OPT_BACK,
    /* list rows (achievements, remap targets) */
    UI_OPT_LIST,
    /* Extras: entries that open a gallery */
    UI_OPT_EXTRAS_MUSIC,
    UI_OPT_EXTRAS_MODELS,
    UI_OPT_EXTRAS_CREDITS, /* locked until the ending has been reached */
    /* Controls > Button configuration opens the game's own screen
       (layout 59, la_key_config), whose OK comes back to Controls */
    UI_OPT_BUTTON_CONFIG,
    /* Extras > Characters' actions: every part a random colour
       (ico_appearance_randomize), every part Original; in the viewer only
       the parts of the character shown (ico_appearance_randomize_character,
       ico_appearance_reset_character) */
    UI_OPT_CHAR_RANDOMIZE,
    UI_OPT_CHAR_RESET,
    /* the viewer's Characters only: load the other character */
    UI_OPT_CHAR_SWITCH,
    /* Graphics driver page: the stepped Driver row, Add a
       driver (file picker), Remove this driver */
    UI_OPT_GPU_DRIVER,
    UI_OPT_GPU_ADD,
    /* the stepped zip in the drivers folder; Cross adds it (shown while
       the folder holds a zip) */
    UI_OPT_GPU_ADD_FILE,
    UI_OPT_GPU_REMOVE,
    /* Graphics page: the stepped Graphics API row (config key video.backend) */
    UI_OPT_GRAPHICS_API,
    /* Graphics page: the stepped Graphics card row (config key
       video.adapter; shown with two or more cards) */
    UI_OPT_GRAPHICS_ADAPTER,
    /* Graphics page: Apply (shown while the row's value is not the renderer
       running and the host is set), then the countdown's Keep and Revert
       (shown only in it) */
    UI_OPT_GRAPHICS_APPLY,
    UI_OPT_GRAPHICS_KEEP,
    UI_OPT_GRAPHICS_REVERT,
    /* Graphics page: "Why is the game slow?" (shown while the renderer
       running draws with the processor and the host can show the start's
       notice again, UiGraphicsHost.softNotice; issue 243): Cross shows
       that notice again */
    UI_OPT_GRAPHICS_SOFT_WHY,
    /* Extras > Add to Steam (desktop; shown from the title while a host
       handler is set) */
    UI_OPT_EXTRAS_STEAM,
    /* Extras > Add to the applications menu (Linux; shown from the title
       while a host handler is set, ui_settings_set_desktop_handler) */
    UI_OPT_EXTRAS_DESKTOP,
    /* Extras > Export textures (shown from the title while a host is set,
       ui_settings_set_texture_export_host); Stop exporting while it runs */
    UI_OPT_EXTRAS_EXPORT_TEXTURES,
    /* Extras > Back up your data and Restore from a backup (shown from the
       title while a host is set, ui_settings_set_backup_host) */
    UI_OPT_EXTRAS_BACKUP,
    UI_OPT_EXTRAS_RESTORE,
    /* Controls > Touch screen's actions: Edit layout (opens
       UI_PAGE_TOUCH_LAYOUT; locked while Touch controls is Off or without
       an editor host), Reset layout (the posture the phone is in now) and
       Reset all layouts (every posture) */
    UI_OPT_TOUCH_EDIT,
    UI_OPT_TOUCH_RESET,
    UI_OPT_TOUCH_RESET_ALL,
    /* Main's row "Save a picture for a bug report", above Developer mode:
       the host's frame dump, 3 s later (ui_settings_set_frame_dump_handler) */
    UI_OPT_REPORT_PICTURE,
    /* Developer's Debug menu: a press row, shown while Developer mode
       is on (ico_variants_debug_menu_pressed) */
    UI_OPT_VAR_DEBUG_MENU,
    /* Save states page: a slot's card (its label row; the action word is
       the value row) */
    UI_OPT_STATE_SLOT,
    /* Extras > Unused content's rows, in ico_unused.h's order (ICO_UNUSED_*):
       press rows, each shown from the title while the host has it */
    UI_OPT_UNUSED_ARENA,
    UI_OPT_UNUSED_CLIMB,
    UI_OPT_UNUSED_MOVIE,
    UI_OPT_UNUSED_ART,
#if ICO_RC_TOOLS
    /* Main's row "Share a bug report" below it, rc builds on Android alone
       (ui_settings_set_share_report_handler) */
    UI_OPT_SHARE_REPORT,
#endif
    /* Developer's Free movement: [developer] free_movement, shown while
       Developer mode is on (port/game/ico_rows.h) */
    UI_OPT_FREE_MOVEMENT,
    /* Developer's Keep stage settings between areas: [developer]
       keep_stage_settings, shown while Developer mode is on
       (port/game/stage_tool_keep.h) */
    UI_OPT_STAGE_KEEP,
    /* Customize's new rows of the New Game draft (port/game/difficulty.h):
       No Shadows (Shadows), Knock-down limit (Off, 1..9), Knock-downs count
       (Each room, Whole journey) and Permadeath (Rules).  The draft's other
       rows are the options above that were config rows before v0.11.3
       (UI_OPT_SHADOW_SPEED, UI_OPT_YORDA, UI_OPT_PIT_TIME, UI_OPT_VAR_TOUGHNESS
       ...: settings_difficulty.c ui__diff_opt) */
    UI_OPT_DIFF_NO_SHADOWS,
    UI_OPT_DIFF_KNOCK_LIMIT,
    UI_OPT_DIFF_KNOCK_SCOPE,
    UI_OPT_DIFF_PERMADEATH,
    /* Customize's Mirror mode and New Game+ (Off, On), for every difficulty:
       the New Game screen's choices (settings_newgame.c ui__newgame_*), not
       rows of the draft, so never in its mode, difficulty.toml or a save
       state; the pause menu's view shows the journey's own, greyed */
    UI_OPT_NEWGAME_MIRROR,
    UI_OPT_NEWGAME_PLUS,
    /* Audio's Music while the game prepares: [audio] start_music, On/Off
       (port/audio/start_music.h; settings_audio.h) */
    UI_OPT_START_MUSIC,
} UiSettingsOpt;

/* The entry rows and the menu's layouts (-1 before ui_settings_install):
   for the pause menu (57) the game's Options row (294) and the port layout
   chained after 57 (the Photo mode row's); the title's (12, 13) port rows
   and their layouts (tests). */
int ui_settings_entry_row(int gameLayout); /* 57, 12 or 13 */
int ui_settings_entry_layout(int gameLayout);
/* The pause menu's "Photo mode" row under Options (masked and stepped over
   unless a stage runs, photo_ui.h ui_photo_available), -1 before the build
   (tests). */
int ui_settings_photo_row(void);
/* photo_ui.c's way back: the pause menu (57) with the cursor on the row. */
int ui_settings_photo_back(void);
/* la_key_config's OK: Settings > Controls with the cursor on Button
   configuration, or the game's Options screen (58) when the pause menu
   still opens it (before the build, or tables not the PAL ones). */
int ui_settings_key_config_back(void);
/* Sets the language of the port's text (ui_set_language) by the Menu
   language row's rule (ui_lang.h ui_settings_resolve_language: [ui]
   language, else the disc's region row's ui_lang_default (Japanese on the
   Japanese disc), the game's own language on the European disc, else
   English) and the sheets' look language (ui_set_sheet_language: the
   region row's menu_sheet, UI_SHEET_JA on the Japanese disc, else the
   game's language on the European one); every screen of the port calls it before
   it draws its words, so a change of either language shows at once. */
void ui_settings_apply_language(void);
/* Whether a row of opt is shown now (its page masks it otherwise): the
   running disc, the platform, the entry and the game's state decide
   (tests). */
int ui_settings_opt_shown(UiSettingsOpt opt);
int ui_settings_page_layout(UiSettingsPage page);
/* A page's navigable rows in order: the label row of each, its option, its
   value row (-1 for none).  Returns the count (tests). */
int ui_settings_page_rows(UiSettingsPage page, int *labels, int *opts, int *values, int max);
/* The row index of an option on a page, -1 if it has none. */
int ui_settings_row_of(UiSettingsPage page, UiSettingsOpt opt);
/* the note row under a page's option, -1 for none (tests) */
int ui_settings_note_row_of(UiSettingsPage page, UiSettingsOpt opt);
/* the note string id of a page's i-th row, -1 for none (tests) */
int ui_settings_page_note_str(UiSettingsPage page, int i);
/* a note wrapped as its row draws it (a 256-byte buffer in setNote); returns
   the text's length before the wrap (tests) */
unsigned ui_settings_wrap_note(int strId, char *out, unsigned size);

/* The Options pages' window (settings.c layoutPage): a page's rows sit
   UI_SETTINGS_WIN_PITCH field lines apart from UI_SETTINGS_WIN_Y0, in at
   most UI_SETTINGS_WIN_SLOTS slots, the last of them Back's; a page with
   more rows than that scrolls the rest through the other slots (Back
   stays in its slot), with a mark above and below the window while rows
   are out of view.  Each row's box is UI_SETTINGS_ROW_H y units.  Back's
   slot stays a pitch or more above the cursor row's note (settings.c
   NOTE_Y 196, asserted there): nine slots put Back at 36 + 17 * 8 = 172,
   as far over the note as a short page's last row (ten put it at 189,
   under the note's line: the Language row's note over Back on the Main
   page, v0.12.6-rc1's phone check).  UI_SETTINGS_WIN_TIGHT 0 is the other
   spacing (18 apart from 40, eight slots: Back at 166); the tests read the
   numbers from here.  The model viewer's Characters panel keeps its own
   spacing and no window. */
#define UI_SETTINGS_WIN_TIGHT 1
#if UI_SETTINGS_WIN_TIGHT
#define UI_SETTINGS_WIN_Y0 36
#define UI_SETTINGS_WIN_PITCH 17
#define UI_SETTINGS_WIN_SLOTS 9
#else
#define UI_SETTINGS_WIN_Y0 40
#define UI_SETTINGS_WIN_PITCH 18
#define UI_SETTINGS_WIN_SLOTS 8
#endif
#define UI_SETTINGS_ROW_H 36
/* A page's window now: *shownByRule the rows the entry and the game's
   state show (optShown; a row out of the window still counts), *offset
   the first scrolling row in the window's first slot (an index into the
   shown rows), *slots the rows in view (Back's included).  Returns 1 while
   the page scrolls, 0 when every shown row fits, -1 for a page with no
   option rows (the lists, the touch layout editor).  Any pointer may be
   NULL (tests). */
int ui_settings_page_scroll(UiSettingsPage page, int *shownByRule, int *offset, int *slots);
/* A page's two marks, the rows above and below the window (*up, *down;
   -1 on a page whose rows always fit; a list page's are its list's,
   ui_list.h).  Returns 1 when the page has them (tests). */
int ui_settings_page_marks(UiSettingsPage page, int *up, int *down);
/* A list page's list (Achievements, Remap controls, Extras > Music), NULL
   for any other page (tests). */
struct UiList;
const struct UiList *ui_settings_page_list(UiSettingsPage page);
/* Whether the row whose label is `label` shows by its page's rule (the
   entry, the game's state: optShown), in the window or scrolled out of it;
   0 for a row of no page (tests). */
int ui_settings_row_shown(int label);
/* The value text an option shows now (tests). */
const char *ui_settings_value_text(UiSettingsOpt opt);
/* Steps an option by dir (-1 left, +1 right) through its setter, as a
   left/right press on its row does (tests). */
void ui_settings_step(UiSettingsOpt opt, int dir);
/* Writes what changed (ico_video_save, ico_input_write_bindings,
   ico_input_write_touch_edits, ico_config_save), as leaving a screen
   does.  0, or -1. */
int ui_settings_save(void);
/* What is still unwritten when the game closes (the window's close
   button, the title's Quit to desktop): ui_settings_save's
   pending pages, then any setting changed outside them (ico_config_dirty),
   so a change made on a page the player never left (Characters inside the
   model viewer, the pause menu's pages) is in the file at the next start.
   Logged when anything was pending.  0, or -1. */
int ui_settings_save_on_quit(void);
/* Forgets the layouts (tests: lt_ext_reset first). */
void ui_settings_reset(void);

/* The remap screen's capture: Cross on a target row starts it, the next
   press of a key, mouse button or gamepad source (ico_input_last_press) is
   bound to the target (ico_bindings_assign), a timeout cancels it. */
typedef struct UiRemapCapture {
    int active;        /* waiting for a press */
    int target;        /* ICO_T_* */
    unsigned int seq0; /* ico_input_last_press when it started */
    int ticks;         /* Main ticks waited */
    int cooldown;      /* ticks the menu ignores input after a capture */
} UiRemapCapture;

#define UI_REMAP_TIMEOUT_TICKS 250 /* 10 s at the PAL game's 25 ticks a second */
#define UI_REMAP_COOLDOWN_TICKS 3

enum { UI_CAPTURE_IDLE = 0, UI_CAPTURE_WAITING, UI_CAPTURE_BOUND, UI_CAPTURE_TIMEOUT };

void ui_remap_capture_start(UiRemapCapture *c, int target);
/* Whether the remap screen is waiting for a press (or in the
   few ticks after one), when the mouse pointer leaves the menu alone so a
   click is bound rather than chosen (port/ui/ui_mouse.c) */
int ui_settings_capturing(void);
/* One Main tick: UI_CAPTURE_WAITING, UI_CAPTURE_BOUND (b changed),
   UI_CAPTURE_TIMEOUT, or UI_CAPTURE_IDLE when not active. */
int ui_remap_capture_step(UiRemapCapture *c, void *bindings /* IcoBindings */);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UI_SETTINGS_H */
