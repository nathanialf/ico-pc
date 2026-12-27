/*
 * port/ui/settings_pause_rows.c
 *
 * The pause menu's port rows' places, the Achievements row's state and its
 * page's shortcut (settings_pause_rows.h, settings.h).
 *
 * The shortcut (ui_settings_achievements_key, the key delivery's call) works
 * as the Save states page's shortcut does (settings_states.c's latch): in play
 * the caller taps Start and the pause menu opens the page once its fade-in
 * is done; on the pause menu the page opens at its next tick; on the page
 * it closes the page into the game.  Its lines: "shortcut: Achievements
 * page ...", the ignored ones and the others each the first 8, then every
 * 100th.
 */
#include "settings_pause_rows.h"

#include <stdio.h>

#include "settings.h"
#include "settings_states.h" /* ui__settings_built */
#include "settings_states_key.h"
#include "photo_mode.h"     /* ico_photo_active */
#include "layout_ext.h"     /* the game's layout calls: current_layout_id, lt_switch_layout */
#include "../core/region.h" /* ico_region_cur: the running disc's layouts and title stage */

extern int frame_count;        /* common/src/main.c: one a flip, a Main tick */
extern int stage_no;           /* common/src/main.c: the stage running, 1 the title */
extern int enable_game_pause;  /* layout_action.c: 0 where Start does not pause */
extern void POSITIVE_SE(void); /* layout_action.c: the menus' sounds */
extern void NEGATIVE_SE(void);
/* layout_action.c: what the pause menu's Back does before la_game_loop */
extern void la_host_resume_play(void);

/* ---------------------------------------------------------------- places */

UiPauseGeom ui__pause_geom(int shown)
{
    UiPauseGeom g = {UI_PAUSE_PITCH, UI_PAUSE_PITCH, 0};
    if (shown >= 2) {
        g.pitch = UI_PAUSE_PITCH_CLOSE;
    }
    if (shown > UI_PAUSE_PORT_ROWS) {
        shown = UI_PAUSE_PORT_ROWS;
    }
    if (shown > 0) {
        g.back = (shown + 1) * g.pitch;
    }
    if (shown == UI_PAUSE_PORT_ROWS) {
        g.endDrop = UI_PAUSE_END_DROP;
    }
    return g;
}

int ui__pause_back_ok(int dy)
{
    if (dy == UI_PAUSE_PITCH || dy == 2 * UI_PAUSE_PITCH) {
        return 1;
    }
    for (int k = 1; k <= UI_PAUSE_PORT_ROWS + 1; k++) {
        if (dy == k * UI_PAUSE_PITCH_CLOSE) {
            return 1;
        }
    }
    return 0;
}

static int s_endDy = -1; /* End Game's data place under Options, -1 not found */

/* End Game's place under Options for the data place dy and the geometry */
static int endAt(int dy, int shown)
{
    const UiPauseGeom g = ui__pause_geom(shown);
    const int at = dy + g.endDrop;
    return shown > 0 && at < g.back + UI_PAUSE_END_GAP ? g.back + UI_PAUSE_END_GAP : at;
}

int ui__pause_end_at(int shown)
{
    return s_endDy < 0 ? -1 : endAt(s_endDy, shown);
}

void ui__pause_end_capture(int optionsY, int backY, int endY)
{
    const int was = s_endDy, dy = endY - optionsY, by = backY - optionsY;
    int shown = 0;
    for (int k = 1; k <= UI_PAUSE_PORT_ROWS; k++) {
        if (by == ui__pause_geom(k).back) {
            shown = k;
        }
    }
    /* tables placePause moved: the drop taken back; End Game on the gap's
       line may have come from any data place above it, so the one found
       before stays when it gives that line (a first look at moved tables,
       a save state's, takes the drop alone back) */
    if (shown > 0 && was >= 0 && endAt(was, shown) == dy) {
        s_endDy = was;
    } else {
        s_endDy = dy - ui__pause_geom(shown).endDrop;
    }
    if (s_endDy != was) {
        fprintf(stderr,
                "settings: the pause menu's End Game is %d lines under Options in the data\n",
                s_endDy);
    }
}

int ui__pause_end_dy(void)
{
    return s_endDy;
}

/* ------------------------------------------------------- the Achievements row */

static int s_achRow = -1;  /* the pause menu's Achievements row, -1 none */
static int s_achFromPause; /* the page was opened from the pause menu */
static int s_achKeyAt;     /* the shortcut's press: the flip + 1, 0 none */
static unsigned s_achKeyLines[2];

int ui__pause_ach_row(void)
{
    return s_achRow;
}

void ui__pause_set_ach_row(int row)
{
    s_achRow = row;
}

int ui_settings_achievements_row(void)
{
    return s_achRow;
}

int ui__ach_from_pause(void)
{
    return s_achFromPause;
}

void ui__ach_set_from_pause(int on)
{
    s_achFromPause = on != 0;
}

void ui__pause_rows_reset(void)
{
    s_achRow = -1;
    s_achFromPause = 0;
    s_endDy = -1;
    __atomic_store_n(&s_achKeyAt, 0, __ATOMIC_RELEASE);
}

/* ------------------------------------------------------------ the shortcut */

/* the lines' limiter: ignored 0 or 1, the first 8 then every 100th, each */
static int keyLine(int ignored)
{
    const unsigned n = ++s_achKeyLines[ignored != 0];
    return n <= 8 || n % 100 == 0;
}

int ui__ach_key_take(void)
{
    const int at = __atomic_exchange_n(&s_achKeyAt, 0, __ATOMIC_ACQ_REL);
    if (at == 0) {
        return 0;
    }
    const int age = frame_count - (at - 1);
    if (age >= 0 && age <= UI_ACH_KEY_TICKS) {
        return 1;
    }
    if (keyLine(1)) {
        fprintf(stderr,
                "shortcut: Achievements page ignored: the pause menu did not come up within %d "
                "frames\n",
                UI_ACH_KEY_TICKS);
    }
    return 0;
}

/* the pause menu's proc, its fade-in done: the Quick save shortcut's step,
   then this page's latch */
void ui__ach_key_pause(int pageLayout)
{
    ui__state_key_pause();
    if (ui_state_key_busy()) {
        return;
    }
    if (s_achRow < 0 || pageLayout < 0 || !ui__ach_key_take()) {
        return;
    }
    POSITIVE_SE();
    lt_switch_layout(pageLayout);
    if (keyLine(0)) {
        fprintf(stderr, "shortcut: Achievements page opened\n");
    }
}

int ui__ach_key_close(void)
{
    s_achFromPause = 0;
    NEGATIVE_SE();
    ui_settings_save();
    la_host_resume_play();
    if (keyLine(0)) {
        fprintf(stderr, "shortcut: Achievements page closed (back to the game)\n");
    }
    return ico_region_cur()->layout_play;
}

int ui_settings_achievements_key(int startOpensPause)
{
    const char *why = NULL;
    const int page = ui_settings_page_layout(UI_PAGE_ACHIEVEMENTS);
    const int onPage = page >= 0 && current_layout_id == page;
    if (!ui__settings_built() || s_achRow < 0 || page < 0) {
        why = "the menus are not built";
    } else if (ico_photo_active()) {
        why = "photo mode is open";
    } else if (stage_no <= ico_region_cur()->stage_title) {
        why = "on the title";
    } else if (startOpensPause && !enable_game_pause) {
        why = "the game cannot be paused here";
    } else if (!startOpensPause && !onPage && current_layout_id != ico_region_cur()->layout_pause) {
        why = "only in play, on the pause menu or on the Achievements page";
    }
    if (why != NULL) {
        if (keyLine(1)) {
            fprintf(stderr, "shortcut: Achievements page ignored: %s\n", why);
        }
        return 0;
    }
    (void)ui__ach_key_take(); /* an earlier press never taken: its line */
    __atomic_store_n(&s_achKeyAt, frame_count + 1, __ATOMIC_RELEASE);
    if (startOpensPause && keyLine(0)) {
        fprintf(stderr,
                "shortcut: Achievements page in play: Start pressed, the pause menu first\n");
    }
    return startOpensPause;
}

/* ------------------------------------------------------ the shortcuts' test */

const char *ui_settings_shortcut_blocked(void)
{
    const int capture = ui__settings_capture_phase();
    const int touch = ui_settings_page_layout(UI_PAGE_TOUCH_LAYOUT);
    if (capture == 1) {
        return "Remap controls is waiting for a press";
    }
    if (capture == 2) {
        return "Remap controls has just taken a press";
    }
    if (touch >= 0 && current_layout_id == touch) {
        return "the touch layout editor is open";
    }
    if (current_layout_id == ico_region_cur()->layout_key_config) {
        return "the game's Button configuration screen is open";
    }
    return NULL;
}
