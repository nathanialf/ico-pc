/*
 * port/ui/settings_states_key.c
 *
 * The Save state shortcut in play (settings_states_key.h).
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
   answer */
enum { KEY_IDLE, KEY_PAUSING, KEY_PAUSED, KEY_ASKED };

static UiStateKeyHost s_host;
static int s_hosted;
static int s_step;
static int s_at; /* the flip the step began at */
static unsigned s_lines;

/* the first 8 lines, then every 100th */
static int line(void)
{
    const unsigned n = ++s_lines;
    return n <= 8 || n % 100 == 0;
}

static void step_to(int step)
{
    s_step = step;
    s_at = frame_count;
}

void ui_state_key_set_host(const UiStateKeyHost *host)
{
    s_hosted = host != NULL && host->refused != NULL && host->ready != NULL && host->save != NULL &&
               host->waiting != NULL;
    if (s_hosted) {
        s_host = *host;
    }
    s_step = KEY_IDLE;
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
    step_to(KEY_PAUSING);
    if (line()) {
        fprintf(stderr, "shortcut: Save state in play: Start pressed, the pause menu first\n");
    }
    return 1;
}

void ui_state_key_tick(void)
{
    const int onPause = current_layout_id == ico_region_cur()->layout_pause;
    const int age = frame_count - s_at;

    if (s_step == KEY_IDLE || (onPause && age >= 0)) {
        return;
    }
    if (s_step == KEY_PAUSING && age >= 0 && age <= UI_STATE_KEY_TICKS) {
        return;
    }
    if (line()) {
        fprintf(stderr, "shortcut: Save state given up: %s\n",
                age < 0                 ? "another moment was loaded"
                : s_step == KEY_PAUSING ? "the pause menu did not come up"
                                        : "the pause menu was left");
    }
    if (s_step == KEY_PAUSING && age >= 0) {
        s_host.save(); /* not paused: the refusal's notice */
    }
    s_step = KEY_IDLE;
}

void ui__state_key_pause(void)
{
    if (s_step == KEY_IDLE) {
        return;
    }
    pad[0].flags = 0; /* a button of play is no choice on this menu */
    if (s_step == KEY_PAUSING) {
        step_to(KEY_PAUSED);
    }
    if (s_step == KEY_PAUSED) {
        if (s_host.ready() || frame_count - s_at > UI_STATE_KEY_TICKS) {
            s_host.save();
            step_to(KEY_ASKED);
        }
        return;
    }
    if (s_host.waiting() && frame_count - s_at <= UI_STATE_KEY_TICKS) {
        return;
    }
    /* the copy is made (its file is written while the game goes on), or the
       save was refused with its notice */
    s_step = KEY_IDLE;
    la_host_resume_play();
    lt_switch_layout(ico_region_cur()->layout_play);
    if (line()) {
        fprintf(stderr, "shortcut: Save state done: back to the game\n");
    }
}
