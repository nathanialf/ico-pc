/*
 * port/ui/settings_states_key.c
 *
 * The Quick save shortcut in play (settings_states_key.h).
 */
#include "settings_states_key.h"

#include <stdio.h>

#include "layout_ext.h"      /* the game's layout calls: current_layout_id, lt_switch_layout */
#include "settings_states.h" /* ui__settings_built */
#include "../core/region.h"  /* ico_region_cur: the disc's play and pause layouts */

extern PadState pad[16];
extern int frame_count;       /* common/src/main.c: one a flip, a Main tick */
extern int enable_game_pause; /* layout_action.c: 0 where Start does not pause */
/* layout_action.c: what the pause menu's Back does before la_game_loop */
extern void la_host_resume_play(void);

/* Start tapped; on the menu, waiting for ready; asked for, waiting for the
   answer; on the way back, until the game runs again */
enum { KEY_IDLE, KEY_PAUSING, KEY_PAUSED, KEY_ASKED, KEY_LEAVING };

/* layout_texture.h lt_set_fade_mode: the game's own switch between its
   layouts, with their fades and without (nothing in the game uses it) */
enum { FADE_GAME = 0, FADE_NONE = 1 };

static UiStateKeyHost s_host;
static int s_hosted;
static int s_step;
static int s_at;     /* the flip the step began at */
static int s_began;  /* the press's flip */
static int s_inPlay; /* play stands again, at flip s_at */
static int s_waited; /* ticks on the menu before the save could be asked for */
static const char *s_waitedFor;
static unsigned s_lines;

/* the first 8 lines, then every 100th */
static int quick_save_line(void)
{
    const unsigned n = ++s_lines;
    return n <= 8 || n % 100 == 0;
}

static void quick_save_step(int step)
{
    s_step = step;
    s_at = frame_count;
}

/* over, however it went: the menus as the game has them */
static void quick_save_over(void)
{
    s_step = KEY_IDLE;
    lt_set_fade_mode(FADE_GAME);
    lt_ext_set_hidden(0);
}

void ui_state_key_set_host(const UiStateKeyHost *host)
{
    s_hosted = host != NULL && host->refused != NULL && host->waits != NULL && host->save != NULL &&
               host->waiting != NULL;
    if (s_hosted) {
        s_host = *host;
    }
    quick_save_over();
}

int ui_state_key_busy(void)
{
    return s_step != KEY_IDLE;
}

int ui_state_key_press(int startOpensPause)
{
    if (!s_hosted || s_step != KEY_IDLE) {
        return 0;
    }
    if (!startOpensPause || !enable_game_pause || !ui__settings_built()) {
        s_host.save();
        return 0;
    }
    if (s_host.refused()) {
        return 0;
    }
    quick_save_step(KEY_PAUSING);
    s_began = frame_count;
    s_waited = 0;
    s_waitedFor = "nothing";
    lt_set_fade_mode(FADE_NONE); /* the menu stands at the next tick */
    if (quick_save_line()) {
        fprintf(stderr, "shortcut: Quick save in play: Start pressed, the pause menu first\n");
    }
    return 1;
}

void ui_state_key_tick(void)
{
    const int onPause = current_layout_id == ico_region_cur()->layout_pause;
    const int age = frame_count - s_at;

    if (s_step == KEY_IDLE) {
        return;
    }
    /* before the tick that would draw the menu and read the pad for it */
    lt_ext_set_hidden(onPause);
    if (onPause) {
        lt_item_select_disable = 1;
    }
    if (s_step == KEY_LEAVING && age >= 0) {
        if (!onPause && lt_fade_status() == 2 && !s_inPlay) {
            s_inPlay = 1; /* its first tick, la_game_loop's, is still to come */
            s_at = frame_count;
        } else if ((s_inPlay && age > 0) || age > UI_STATE_KEY_PAUSE_TICKS) {
            if (quick_save_line()) {
                fprintf(stderr,
                        "shortcut: Quick save done: back in the game %d ticks after the "
                        "press; %d of them waited for %s\n",
                        frame_count - s_began, s_waited, s_waitedFor);
            }
            quick_save_over();
        }
        return;
    }
    if (onPause && age >= 0) {
        return;
    }
    if (s_step == KEY_PAUSING && age >= 0 && age <= UI_STATE_KEY_PAUSE_TICKS) {
        return;
    }
    if (quick_save_line()) {
        fprintf(stderr, "shortcut: Quick save given up: %s\n",
                age < 0                 ? "another moment was loaded"
                : s_step == KEY_PAUSING ? "the pause menu did not come up"
                                        : "the pause menu was left");
    }
    if (s_step == KEY_PAUSING && age >= 0) {
        s_host.save(); /* not paused: the refusal's notice */
    }
    quick_save_over();
}

void ui__state_key_pause(void)
{
    if (s_step == KEY_IDLE) {
        return;
    }
    /* what the player holds is play's: no button and no stick (which
       default_item_select reads after this proc) is a choice here */
    pad[0].flags = 0;
    lt_item_select_disable = 1;
    if (s_step == KEY_PAUSING) {
        quick_save_step(KEY_PAUSED);
        lt_set_fade_mode(FADE_GAME); /* the state holds the menu as any pause has it */
    }
    if (s_step == KEY_PAUSED) {
        const char *what = s_host.waits();

        if (what == NULL || frame_count - s_at > UI_STATE_KEY_WAIT_TICKS) {
            s_host.save();
            quick_save_step(KEY_ASKED);
        } else {
            s_waited++;
            s_waitedFor = what;
        }
        return;
    }
    if (s_step == KEY_ASKED && s_host.waiting() && frame_count - s_at <= UI_STATE_KEY_WAIT_TICKS) {
        return;
    }
    if (s_step == KEY_ASKED) {
        /* the copy is made (its file is written while the game goes on), or
           the save was refused with its notice */
        quick_save_step(KEY_LEAVING);
        s_inPlay = 0;
        lt_set_fade_mode(FADE_NONE);
        la_host_resume_play();
        lt_switch_layout(ico_region_cur()->layout_play);
    }
}
