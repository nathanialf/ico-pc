/*
 * port/input/shortcuts.c
 *
 * The shortcuts' press latch and their log lines (shortcuts.h).
 */
#include "shortcuts.h"

#include <stdio.h>
#include <string.h>

static unsigned s_prev;       /* the last snapshot's held bits */
static unsigned s_latched;    /* presses not taken yet */
static unsigned s_latchedPos; /* their positional bits */
static unsigned long s_presses[ICO_T_SHORTCUTS];
static char s_said[320]; /* the last `input: shortcuts:` text */
static int s_saidOnce;

static const char *const kLogNames[ICO_T_SHORTCUTS] = {"save state",        "quick save",
                                                       "load state",        "save states page",
                                                       "achievements page", "fast forward"};
static const char *const kTitles[ICO_T_SHORTCUTS] = {"Save state",        "Quick save",
                                                     "Load state",        "Save states page",
                                                     "Achievements page", "Fast forward"};

unsigned ico_shortcuts_note(unsigned down, unsigned positional)
{
    const unsigned all = (1u << ICO_T_SHORTCUTS) - 1u;
    const unsigned edge = down & ~s_prev & all;

    s_prev = down & all;
    for (int n = 0; n < ICO_T_SHORTCUTS; n++) {
        if (edge & (1u << n)) {
            s_presses[n]++;
        }
    }
    /* a press latched again before it was taken keeps one press; its
       positional bit is this press's */
    s_latched |= edge;
    s_latchedPos = (s_latchedPos & ~edge) | (positional & edge);
    return edge;
}

unsigned ico_shortcuts_take(unsigned *positional)
{
    const unsigned bits = s_latched;

    if (positional != NULL) {
        *positional = s_latchedPos & bits;
    }
    s_latched = s_latchedPos = 0;
    return bits;
}

unsigned long ico_shortcuts_presses(int n)
{
    return n >= 0 && n < ICO_T_SHORTCUTS ? s_presses[n] : 0;
}

int ico_shortcuts_line_due(unsigned long count)
{
    return count <= ICO_SHORTCUT_LINES_FIRST || count % ICO_SHORTCUT_LINES_EVERY == 0;
}

const char *ico_shortcut_log_name(int n)
{
    return n >= 0 && n < ICO_T_SHORTCUTS ? kLogNames[n] : "?";
}

const char *ico_shortcut_title(int n)
{
    return n >= 0 && n < ICO_T_SHORTCUTS ? kTitles[n] : "?";
}

/* append "%s" at *o, keeping buf terminated when it does not fit */
static void add(char *buf, size_t size, size_t *o, const char *a, const char *b)
{
    const int w = snprintf(buf + *o, size - *o, "%s%s", a, b);

    if (w > 0) {
        *o += (size_t)w < size - *o ? (size_t)w : size - *o - 1;
    }
}

void ico_shortcuts_text(const IcoBindings *b, char *buf, size_t size)
{
    size_t o = 0;

    if (size == 0) {
        return;
    }
    buf[0] = '\0';
    for (int n = 0; n < ICO_T_SHORTCUTS; n++) {
        const int t = ICO_T_SHORTCUT_FIRST + n;
        int any = 0;

        add(buf, size, &o, n > 0 ? ", " : "", kLogNames[n]);
        for (int i = 0; i < ICO_BIND_MAX; i++) {
            if (b->kb[t][i] != 0) {
                add(buf, size, &o, any++ ? " / " : " ", ico_key_name(b->kb[t][i]));
            }
        }
        for (int i = 0; i < ICO_BIND_MAX; i++) {
            if (b->mouse[t][i] != 0) {
                add(buf, size, &o, any++ ? " / mouse " : " mouse ", ico_mouse_name(b->mouse[t][i]));
            }
        }
        for (int i = 0; i < ICO_BIND_MAX; i++) {
            if (b->gp[t][i] != 0) {
                add(buf, size, &o, any++ ? " / pad " : " pad ", ico_gp_name(b->gp[t][i]));
            }
        }
        if (!any) {
            add(buf, size, &o, " ", "none");
        }
    }
}

int ico_shortcuts_log(const IcoBindings *b)
{
    char text[sizeof(s_said)];

    ico_shortcuts_text(b, text, sizeof(text));
    if (s_saidOnce && strcmp(text, s_said) == 0) {
        return 0;
    }
    s_saidOnce = 1;
    memcpy(s_said, text, sizeof(s_said));
    fprintf(stderr, "input: shortcuts: %s\n", text);
    return 1;
}

void ico_shortcuts_reset(void)
{
    s_prev = s_latched = s_latchedPos = 0;
    memset(s_presses, 0, sizeof(s_presses));
    s_said[0] = '\0';
    s_saidOnce = 0;
}

const char *ico_shortcut_menu_reason(int n, int inPlay, int positional)
{
    if (inPlay || !positional) {
        return NULL;
    }
    if (ICO_T_SHORTCUT_FIRST + n == ICO_T_STATE_SAVE) {
        return "a face button or the d-pad keeps its menu meaning outside play, and Save state "
               "saves only from the pause menu: give Save state a key or another button";
    }
    return "a face button or the d-pad keeps its menu meaning outside play";
}
